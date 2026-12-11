#include "Mapper/IniWriter.h"
#include "Mapper/Ini.h"
#include "Mapper/SettingsCatalog.h"

#include <charconv>
#include <cctype>
#include <cmath>
#include <format>
#include <optional>
#include <vector>

namespace Longwinter::Mapper
{
    namespace
    {
        constexpr std::string_view kSpace = " \t";

        std::string_view Trim(std::string_view s)
        {
            const auto first = s.find_first_not_of(kSpace);
            if (first == std::string_view::npos) {
                return {};
            }
            const auto last = s.find_last_not_of(kSpace);
            return s.substr(first, last - first + 1);
        }

        bool SameName(std::string_view a, std::string_view b)
        {
            if (a.size() != b.size()) {
                return false;
            }
            for (std::size_t i = 0; i < a.size(); ++i) {
                if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
                    return false;
                }
            }
            return true;
        }

        struct Line
        {
            std::string body; // without the line ending
            std::string eol;  // "\r\n", "\n" or "" (last line without ending)
        };

        std::vector<Line> Split(std::string_view text)
        {
            std::vector<Line> lines;
            while (!text.empty()) {
                const auto nl = text.find('\n');
                std::string_view raw = text.substr(0, nl);
                Line line;
                if (nl == std::string_view::npos) {
                    text = {};
                } else {
                    text = text.substr(nl + 1);
                    line.eol = "\n";
                    if (!raw.empty() && raw.back() == '\r') {
                        raw.remove_suffix(1);
                        line.eol = "\r\n";
                    }
                }
                line.body = std::string(raw);
                lines.push_back(std::move(line));
            }
            return lines;
        }

        std::string Join(const std::vector<Line>& lines)
        {
            std::string out;
            for (const auto& line : lines) {
                out += line.body;
                out += line.eol;
            }
            return out;
        }

        // The part of a line the reader sees: before ; or #, trimmed.
        std::string_view Active(std::string_view body)
        {
            const auto comment = body.find_first_of(";#");
            return Trim(comment == std::string_view::npos ? body : body.substr(0, comment));
        }

        // Same rule as Ini::Parse: "[name]" with at least one character.
        std::optional<std::string_view> SectionOf(std::string_view body)
        {
            if (body.starts_with("\xEF\xBB\xBF")) {
                body.remove_prefix(3);
            }
            const auto line = Active(body);
            if (line.size() >= 3 && line.front() == '[' && line.back() == ']') {
                return Trim(line.substr(1, line.size() - 2));
            }
            return std::nullopt;
        }

        // Active "key = value" with this key: rewrites the value in place.
        bool ReplaceActive(std::string& body, std::string_view key, std::string_view value)
        {
            const auto comment = body.find_first_of(";#");
            const std::size_t end = comment == std::string::npos ? body.size() : comment;
            const auto eq = body.find('=');
            if (eq == std::string::npos || eq >= end) {
                return false;
            }
            if (!SameName(Trim(std::string_view(body).substr(0, eq)), key)) {
                return false;
            }
            const std::string_view region = std::string_view(body).substr(eq + 1, end - eq - 1);
            const auto first = region.find_first_not_of(kSpace);
            std::string replacement;
            if (first == std::string_view::npos) {
                // "key =" with no value: one space, and one before a comment.
                replacement = " " + std::string(value) + (comment == std::string::npos ? "" : " ");
            } else {
                const auto last = region.find_last_not_of(kSpace);
                replacement = std::string(region.substr(0, first)) + std::string(value)
                            + std::string(region.substr(last + 1));
            }
            body.replace(eq + 1, end - eq - 1, replacement);
            return true;
        }

        // The documented commented form: ";key = 5" (or "; key = 5"): the rest
        // of the line is one value token. A prose comment that starts with
        // the key name ("; bKey = 1 also shows...") is not a candidate.
        // Returns the rewritten (uncommented) body, and whether the comment
        // mark touched the key (the template's own form).
        std::optional<std::pair<std::string, bool>> Uncomment(const std::string& body, std::string_view key,
            std::string_view value)
        {
            const auto indent = body.find_first_not_of(kSpace);
            if (indent == std::string::npos || (body[indent] != ';' && body[indent] != '#')) {
                return std::nullopt;
            }
            const std::string_view rest_raw = std::string_view(body).substr(indent + 1);
            const auto key_at = rest_raw.find_first_not_of(kSpace);
            if (key_at == std::string_view::npos) {
                return std::nullopt;
            }
            const std::string_view rest = rest_raw.substr(key_at);
            const auto eq = rest.find('=');
            if (eq == std::string_view::npos || !SameName(Trim(rest.substr(0, eq)), key)) {
                return std::nullopt;
            }
            const std::string_view old_value = Trim(rest.substr(eq + 1));
            if (old_value.empty() || old_value.find_first_of(" \t;#") != std::string_view::npos) {
                return std::nullopt;
            }
            std::string line = body.substr(0, indent) + std::string(rest);
            if (!ReplaceActive(line, key, value)) {
                return std::nullopt;
            }
            return std::make_pair(std::move(line), key_at == 0);
        }
    }

    bool IniNameIsWritable(std::string_view name)
    {
        const auto trimmed = Trim(name);
        return !trimmed.empty() && trimmed.find_first_of("[]=;#\r\n") == std::string_view::npos;
    }

    bool RemoveIniValue(std::string& text, std::string_view section, std::string_view key)
    {
        if (!IniNameIsWritable(section) || !IniNameIsWritable(key)) {
            return false;
        }
        auto lines = Split(text);
        std::vector<Line> kept;
        kept.reserve(lines.size());
        bool in_section = false;
        for (auto& line : lines) {
            if (const auto name = SectionOf(line.body)) {
                in_section = SameName(*name, Trim(section));
            } else if (in_section) {
                const auto active = Active(line.body);
                const auto eq = active.find('=');
                if (eq != std::string_view::npos && SameName(Trim(active.substr(0, eq)), Trim(key))) {
                    const auto comment = line.body.find_first_of(";#");
                    if (comment == std::string::npos) {
                        continue;
                    }
                    const auto indent = line.body.find_first_not_of(kSpace);
                    line.body.erase(indent, comment - indent);
                }
            }
            kept.push_back(std::move(line));
        }
        text = Join(kept);
        return true;
    }

    bool IniValueIsWritable(std::string_view value)
    {
        const auto trimmed = Trim(value);
        return !trimmed.empty() && trimmed.find_first_of(";#\r\n") == std::string_view::npos;
    }

    std::optional<std::string> WithSettingDefaults(std::string_view original)
    {
        const Ini ini = Ini::Parse(original);
        std::string text(original);
        for (const auto& entry : SettingsCatalog()) {
            const auto saved = ini.Get(entry.section, entry.key);
            if (!saved || *saved == entry.def) {
                continue;
            }
            if (entry.kind == SettingKind::Bool && ini.GetBool(entry.section, entry.key) == (entry.def == "1")) {
                continue;
            }
            if (entry.kind != SettingKind::Text && entry.kind != SettingKind::Bool) {
                float value = 0.0f;
                const char* end = entry.def.data() + entry.def.size();
                const auto parsed = std::from_chars(entry.def.data(), end, value);
                if (parsed.ec == std::errc{} && parsed.ptr == end && ini.GetFloat(entry.section, entry.key) == value) {
                    continue;
                }
            }
            if (entry.def.empty()) {
                if (!RemoveIniValue(text, entry.section, entry.key)) {
                    return std::nullopt;
                }
            } else if (SetIniValue(text, entry.section, entry.key, entry.def) == IniWrite::Rejected) {
                return std::nullopt;
            }
        }
        return text;
    }

    IniWrite SetIniValue(std::string& text, std::string_view section_in, std::string_view key_in,
        std::string_view value_in)
    {
        if (!IniNameIsWritable(section_in) || !IniNameIsWritable(key_in) || !IniValueIsWritable(value_in)) {
            return IniWrite::Rejected;
        }
        const std::string_view section = Trim(section_in);
        const std::string_view key = Trim(key_in);
        const std::string_view value = Trim(value_in);

        auto lines = Split(text);
        const std::string eol = text.find("\r\n") != std::string::npos || text.empty() ? "\r\n" : "\n";

        // Pass 1: every active line of the key in a matching section.
        std::string current;
        bool in_section = false;
        bool replaced = false;
        std::optional<std::size_t> last_of_section; // last key line (or header) of the last matching section
        std::optional<std::size_t> candidate;       // documented commented line
        bool candidate_tight = false;
        for (std::size_t i = 0; i < lines.size(); ++i) {
            if (const auto name = SectionOf(lines[i].body)) {
                in_section = SameName(*name, section);
                if (in_section) {
                    last_of_section = i;
                }
                continue;
            }
            if (!in_section) {
                continue;
            }
            if (!Active(lines[i].body).empty()) {
                last_of_section = i; // comments after it may describe the next section
            }
            if (ReplaceActive(lines[i].body, key, value)) {
                replaced = true;
                continue;
            }
            if (const auto found = Uncomment(lines[i].body, key, value)) {
                // The template's own form (";key") wins over "; key"; the
                // first of the best form is taken.
                if (!candidate || (found->second && !candidate_tight)) {
                    candidate = i;
                    candidate_tight = found->second;
                }
            }
        }
        if (replaced) {
            text = Join(lines);
            return IniWrite::Replaced;
        }
        if (candidate) {
            lines[*candidate].body = Uncomment(lines[*candidate].body, key, value)->first;
            text = Join(lines);
            return IniWrite::Uncommented;
        }
        const std::string entry = std::string(key) + " = " + std::string(value);
        if (last_of_section) {
            Line added{ entry, eol };
            auto& before = lines[*last_of_section];
            if (before.eol.empty()) {
                before.eol = eol; // the section was the last line of the file
                added.eol.clear();
            }
            lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(*last_of_section) + 1, added);
            text = Join(lines);
            return IniWrite::Inserted;
        }
        if (!text.empty() && text.back() != '\n') {
            text += eol;
        }
        text += "[" + std::string(section) + "]" + eol + entry + eol;
        return IniWrite::AppendedSection;
    }

    std::string FormatIniFloat(float value)
    {
        if (!std::isfinite(value)) {
            return "0";
        }
        // Shortest text that reads back as the same float ("0.1", "5", "-12.5").
        return std::format("{}", value);
    }

    std::string FormatIniInt(int value)
    {
        return std::format("{}", value);
    }

    std::string FormatIniBool(bool value)
    {
        return value ? "1" : "0";
    }
}
