#include "Mapper/ExternalMagic.h"

#include <array>
#include <charconv>
#include <istream>
#include <optional>
#include <string_view>
#include <utility>

namespace Longwinter::Mapper
{
    namespace
    {
        std::string_view Trim(std::string_view text)
        {
            const auto start = text.find_first_not_of(" \t\r");
            if (start == std::string_view::npos) {
                return {};
            }
            return text.substr(start, text.find_last_not_of(" \t\r") - start + 1);
        }

        std::optional<ExternalMagicRow> Parse(std::string_view text)
        {
            std::array<std::string_view, 5> fields{};
            for (std::size_t i = 0; i < fields.size(); ++i) {
                const auto separator = text.find('|');
                if ((separator == std::string_view::npos) != (i + 1 == fields.size())) {
                    return std::nullopt;
                }
                fields[i] = Trim(text.substr(0, separator));
                if (separator != std::string_view::npos) {
                    text.remove_prefix(separator + 1);
                }
            }
            const auto [kind, plugin, local, line, tier] = fields;
            const auto dot = plugin.find_last_of('.');
            if ((kind != "MGEF" && kind != "SPEL") || dot == std::string_view::npos || dot == 0 ||
                plugin.find_first_of("/\\:") != std::string_view::npos || plugin.find('\0') != std::string_view::npos) {
                return std::nullopt;
            }
            std::string ext(plugin.substr(dot));
            for (auto& ch : ext) {
                if (ch >= 'A' && ch <= 'Z') {
                    ch = static_cast<char>(ch - 'A' + 'a');
                }
            }
            if (ext != ".esp" && ext != ".esm" && ext != ".esl") {
                return std::nullopt;
            }

            ExternalMagicRow row{ kind == "MGEF" ? ExternalMagicForm::Effect : ExternalMagicForm::Spell,
                std::string(plugin), 0, MagicLine::Skin, MagicTier::None };
            if (local.empty() || local.size() > 6) {
                return std::nullopt;
            }
            const auto parsed = std::from_chars(local.data(), local.data() + local.size(), row.local, 16);
            if (parsed.ec != std::errc{} || parsed.ptr != local.data() + local.size() || row.local == 0) {
                return std::nullopt;
            }

            constexpr std::pair<std::string_view, MagicLine> lines[] = {
                { "skin", MagicLine::Skin }, { "wind", MagicLine::Wind }, { "soothe", MagicLine::Soothe },
                { "drink", MagicLine::Drink }, { "ward", MagicLine::Ward }, { "dry", MagicLine::Dry },
            };
            for (const auto& [name, value] : lines) {
                if (line == name) {
                    row.line = value;
                    row.tier = tier == "novice" ? MagicTier::Novato :
                        tier == "apprentice" ? MagicTier::Aprendiz : tier == "adept" ? MagicTier::Adepto : MagicTier::None;
                    if (row.tier == MagicTier::None ||
                        ((value == MagicLine::Drink || value == MagicLine::Ward) && row.tier != MagicTier::Aprendiz) ||
                        (value == MagicLine::Dry && row.tier != MagicTier::Novato)) {
                        return std::nullopt;
                    }
                    return row;
                }
            }
            return std::nullopt;
        }
    }

    bool IsInstantExternalLine(MagicLine line)
    {
        return line == MagicLine::Soothe || line == MagicLine::Drink || line == MagicLine::Dry;
    }

    ExternalMagicReport ExternalMagicCatalog::Read(std::istream& file, const Resolve& resolve)
    {
        ExternalMagicReport report;
        std::size_t line_no = 0;
        const auto reject = [&](const char* reason) {
            if (++report.rejected == 1) {
                report.first_rejected_line = line_no;
                report.first_rejection = reason;
            }
        };
        for (std::string text; std::getline(file, text);) {
            ++line_no;
            std::string_view line = text;
            if (line_no == 1 && line.starts_with("\xEF\xBB\xBF")) {
                line.remove_prefix(3);
            }
            line = Trim(line);
            if (line.empty() || line.starts_with('#')) {
                continue;
            }

            ++report.total;
            const auto row = Parse(line);
            if (!row) {
                reject("invalid syntax");
                continue;
            }
            const auto target = resolve(*row);
            switch (target.result) {
            case ExternalMagicResolution::MissingPlugin:
                ++report.missing_plugins;
                continue;
            case ExternalMagicResolution::InvalidForm:
                reject("missing form or wrong record type");
                continue;
            case ExternalMagicResolution::Internal:
                reject("Longwinter record");
                continue;
            case ExternalMagicResolution::AmbiguousEffect:
                reject("instant SPEL needs one unshared effect");
                continue;
            case ExternalMagicResolution::Found:
                break;
            }

            const bool spell = row->kind == ExternalMagicForm::Spell;
            const bool instant_spell = spell && IsInstantExternalLine(row->line);
            auto& index = spell ? _spells : _effects;
            if (!target.form || (instant_spell && !target.carrier)) {
                reject("unresolved form");
            } else if (index.contains(target.form) || (instant_spell && _instant_carriers.contains(target.carrier))) {
                reject("duplicate mapping");
            } else {
                index.emplace(target.form, MagicCatalogEntry{ "external", 0, 0, 0, row->line, row->tier });
                if (instant_spell) {
                    _instant_carriers.emplace(target.carrier, target.form);
                }
                ++report.resolved;
            }
        }
        if (!file.eof()) {
            reject("read error");
        }
        return report;
    }

    const MagicCatalogEntry* ExternalMagicCatalog::FindActive(std::uint32_t effect, std::uint32_t spell) const
    {
        const auto entry = _effects.find(effect);
        return entry == _effects.end() ? FindSpell(spell) : &entry->second;
    }

    const MagicCatalogEntry* ExternalMagicCatalog::FindApplied(std::uint32_t effect) const
    {
        if (const auto entry = _effects.find(effect); entry != _effects.end()) {
            return &entry->second;
        }
        const auto spell = _instant_carriers.find(effect);
        return spell == _instant_carriers.end() ? nullptr : FindSpell(spell->second);
    }

    const MagicCatalogEntry* ExternalMagicCatalog::FindSpell(std::uint32_t spell) const
    {
        const auto entry = _spells.find(spell);
        return entry == _spells.end() ? nullptr : &entry->second;
    }
}
