#include "Runtime/ExternalMagic.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <system_error>
#include <unordered_map>
#include <vector>

namespace Longwinter::Runtime::Magic
{
    namespace
    {
        using EffectOwners = std::unordered_map<RE::FormID, RE::FormID>;

        template <class T>
        void ReadEffectOwners(RE::TESDataHandler& handler, EffectOwners& owners)
        {
            for (const auto* item : handler.GetFormArray<T>()) {
                if (!item || item->IsDeleted()) {
                    continue;
                }
                for (const auto* effect : item->effects) {
                    if (!effect || !effect->baseEffect) {
                        continue;
                    }
                    const auto owner = item->GetFormID();
                    auto [entry, added] = owners.try_emplace(effect->baseEffect->GetFormID(), owner);
                    if (!added && entry->second != owner) {
                        entry->second = 0; // shared by different magic items
                    }
                }
            }
        }

        EffectOwners ReadEffectOwners(RE::TESDataHandler& handler)
        {
            EffectOwners owners;
            ReadEffectOwners<RE::SpellItem>(handler, owners);
            ReadEffectOwners<RE::ScrollItem>(handler, owners);
            ReadEffectOwners<RE::EnchantmentItem>(handler, owners);
            ReadEffectOwners<RE::AlchemyItem>(handler, owners);
            ReadEffectOwners<RE::IngredientItem>(handler, owners);
            return owners;
        }

        bool IsCatalog(const std::filesystem::path& path)
        {
            auto ext = path.extension().native();
            for (auto& ch : ext) {
                if (ch >= L'A' && ch <= L'Z') {
                    ch = static_cast<wchar_t>(ch - L'A' + L'a');
                }
            }
            return ext == L".txt";
        }
    }

    void ReadExternalCatalogs(RE::TESDataHandler& handler, const NativeMagicIndex& native_effects,
        const NativeMagicIndex& native_spells, Mapper::ExternalMagicCatalog& catalog)
    {
        const std::filesystem::path directory("Data/SKSE/Plugins/Longwinter/Magic");
        std::error_code error;
        std::filesystem::directory_iterator next(directory, error);
        const std::filesystem::directory_iterator end;
        std::vector<std::filesystem::path> files;
        for (; !error && next != end; next.increment(error)) {
            std::error_code type_error;
            if (IsCatalog(next->path()) && next->is_regular_file(type_error)) {
                files.push_back(next->path());
            }
        }
        if (error && error != std::errc::no_such_file_or_directory) {
            spdlog::warn("MAGIC_CATALOG cannot read directory: {}", error.message());
        }
        std::ranges::sort(files);

        std::optional<EffectOwners> owners;
        using Result = Mapper::ExternalMagicResolution;
        const auto resolve = [&](const Mapper::ExternalMagicRow& row) -> Mapper::ExternalMagicTarget {
            const bool regular = handler.LookupLoadedModByName(row.plugin) != nullptr;
            const bool light = !regular && handler.LookupLoadedLightModByName(row.plugin) != nullptr;
            if (!regular && !light) {
                return { Result::MissingPlugin };
            }
            if (light && row.local > 0xFFF) {
                return { Result::InvalidForm };
            }
            const auto* form = handler.LookupForm(row.local, row.plugin);
            if (!form || form->IsDeleted()) {
                return { Result::InvalidForm };
            }

            const auto id = form->GetFormID();
            if (row.kind == Mapper::ExternalMagicForm::Effect) {
                if (!form->As<RE::EffectSetting>()) {
                    return { Result::InvalidForm };
                }
                return native_effects.contains(id) ? Mapper::ExternalMagicTarget{ Result::Internal }
                                                   : Mapper::ExternalMagicTarget{ Result::Found, id };
            }

            const auto* spell = form->GetFormType() == RE::FormType::Spell ? form->As<RE::SpellItem>() : nullptr;
            if (!spell || spell->effects.empty()) {
                return { Result::InvalidForm };
            }
            if (native_spells.contains(id)) {
                return { Result::Internal };
            }
            for (const auto* effect : spell->effects) {
                if (effect && effect->baseEffect && native_effects.contains(effect->baseEffect->GetFormID())) {
                    return { Result::Internal };
                }
            }
            if (!Mapper::IsInstantExternalLine(row.line)) {
                return { Result::Found, id };
            }

            // The apply event has no source spell. A shared effect cannot
            // identify which spell reached the player.
            const auto* carrier = spell->effects.size() == 1 && spell->effects[0] ? spell->effects[0]->baseEffect : nullptr;
            if (!carrier || carrier->IsDeleted()) {
                return { Result::AmbiguousEffect };
            }
            if (!owners) {
                owners.emplace(ReadEffectOwners(handler));
            }
            const auto carrier_id = carrier->GetFormID();
            const auto owner = owners->find(carrier_id);
            if (owner == owners->end() || owner->second != id) {
                return { Result::AmbiguousEffect };
            }
            return { Result::Found, id, carrier_id };
        };

        for (const auto& path : files) {
            std::ifstream file(path);
            const auto utf8 = path.filename().u8string();
            const std::string name(reinterpret_cast<const char*>(utf8.data()), utf8.size());
            if (!file) {
                spdlog::warn("MAGIC_CATALOG {} resolved 0/0 (cannot read file)", name);
                continue;
            }
            const auto report = catalog.Read(file, resolve);
            spdlog::info("MAGIC_CATALOG {} resolved {}/{} missing_plugin={} rejected={} first_rejected_line={} reason={}",
                name, report.resolved, report.total, report.missing_plugins, report.rejected,
                report.first_rejected_line, report.first_rejection);
        }
    }
}
