// test_mapper_settings_catalog.cpp
// D149: the menus' key list against the shipped Longwinter.ini.

#include "TestFramework.h"

#include "Mapper/Ini.h"
#include "Mapper/SettingsCatalog.h"

#include <cctype>
#include <charconv>
#include <cmath>
#include <fstream>
#include <map>
#include <set>
#include <string>

using namespace Longwinter::Mapper;

namespace
{
    std::string Lower(std::string_view text)
    {
        std::string out(text);
        for (auto& c : out) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return out;
    }

    std::string Trim(std::string text)
    {
        const auto first = text.find_first_not_of(" \t\r");
        if (first == std::string::npos) {
            return {};
        }
        const auto last = text.find_last_not_of(" \t\r");
        return text.substr(first, last - first + 1);
    }

    // "section.key" (lower case) -> value text, for every key line of the
    // template: the documented ";fX = v" ones and the active [Debug] ones.
    std::map<std::string, std::string> TemplateKeys()
    {
        std::ifstream file(LW_INI_TEMPLATE);
        std::map<std::string, std::string> keys;
        std::string raw;
        std::string section;
        while (std::getline(file, raw)) {
            std::string line = Trim(raw);
            if (line.size() > 2 && line.front() == '[' && line.back() == ']') {
                section = line.substr(1, line.size() - 2);
                continue;
            }
            if (!line.empty() && line.front() == ';') {
                line.erase(0, 1);
            }
            if (line.size() < 3 || std::string_view("fibs").find(line[0]) == std::string_view::npos
                || !std::isupper(static_cast<unsigned char>(line[1]))) {
                continue;
            }
            const auto eq = line.find('=');
            if (eq == std::string::npos) {
                continue;
            }
            const auto key = Trim(line.substr(0, eq));
            if (key.find(' ') != std::string::npos) {
                continue; // prose
            }
            keys[Lower(section) + "." + Lower(key)] = Trim(line.substr(eq + 1));
        }
        return keys;
    }

    float Number(std::string_view text)
    {
        float value = 0.0f;
        std::from_chars(text.data(), text.data() + text.size(), value);
        return value;
    }
}

LW_TEST(Mapper_SettingsCatalog_EveryTemplateKeyIsInAMenuOrExcluded)
{
    const auto keys = TemplateKeys();
    LW_CHECK(keys.size() > 150);
    std::set<std::string> listed;
    for (const auto& entry : SettingsCatalog()) {
        listed.insert(Lower(entry.section) + "." + Lower(entry.key));
    }
    for (const auto& [name, value] : keys) {
        const auto dot = name.find('.');
        const bool excluded = IsExcludedSetting(name.substr(0, dot), name.substr(dot + 1));
        const bool in_menu = listed.contains(name);
        if (excluded == in_menu) {
            std::cerr << "  " << name << (in_menu ? " is both in a menu and excluded" : " is in no menu and not excluded")
                      << "\n";
            LW_CHECK(false);
        }
    }
}

LW_TEST(Mapper_SettingsCatalog_EveryEntryMatchesTheTemplate)
{
    const auto keys = TemplateKeys();
    std::set<std::string> seen;
    for (const auto& entry : SettingsCatalog()) {
        const auto name = Lower(entry.section) + "." + Lower(entry.key);
        LW_CHECK(seen.insert(name).second); // no key twice, in any page
        if (!SettingAvailable(entry)) {
            LW_CHECK(!keys.contains(name));
            continue;
        }
        const auto found = keys.find(name);
        if (found == keys.end()) {
            std::cerr << "  " << name << " is not in the shipped ini\n";
            LW_CHECK(false);
            continue;
        }
        // The prefix letter is the kind; an int key may be edited as a
        // number, a named choice or a key map (D171).
        const char prefix = entry.key.front();
        const auto expected = prefix == 'b' ? SettingKind::Bool
                            : prefix == 'i' ? SettingKind::Int
                            : prefix == 'f' ? SettingKind::Float
                                            : SettingKind::Text;
        const bool int_like = entry.kind == SettingKind::Choice || entry.kind == SettingKind::Key;
        LW_CHECK(entry.kind == expected || (prefix == 'i' && int_like));
        if (entry.kind == SettingKind::Text) {
            LW_CHECK_EQ(std::string(entry.def), found->second);
        } else {
            if (Number(entry.def) != Number(found->second)) {
                std::cerr << "  " << name << " default " << entry.def << " vs ini " << found->second << "\n";
                LW_CHECK(false);
            }
        }
        LW_CHECK(!entry.label.empty());
    }
}

LW_TEST(Mapper_SettingsCatalog_RangesHoldTheDefault)
{
    for (const auto& entry : SettingsCatalog()) {
        if (entry.kind == SettingKind::Bool || entry.kind == SettingKind::Text) {
            continue;
        }
        const float def = Number(entry.def);
        const bool ok = entry.min < entry.max && entry.step > 0.0f && def >= entry.min && def <= entry.max
                     && entry.decimals >= 0 && entry.decimals <= 3;
        if (!ok) {
            std::cerr << "  bad range: [" << entry.section << "] " << entry.key << "\n";
            LW_CHECK(false);
        }
        if (entry.kind != SettingKind::Float) {
            LW_CHECK(def == std::trunc(def));
        }
    }
}

// The default the menus show is the value the reader applies: an ini made
// only of catalog defaults applies every numeric and switch entry, rejects
// none, and leaves the parameters equal to the code defaults.
LW_TEST(Mapper_SettingsCatalog_DefaultsApplyCleanly)
{
    std::map<std::string, std::string> by_section;
    for (const auto& entry : SettingsCatalog()) {
        by_section[std::string(entry.section)] += std::string(entry.key) + " = " + std::string(entry.def) + "\n";
    }
    std::string text;
    for (const auto& [section, body] : by_section) {
        text += "[" + section + "]\n" + body;
    }
    const auto ini = Ini::Parse(text);
    LW_CHECK_EQ(ini.MalformedLines(), 0);
    MapperParams mapper;
    Longwinter::Engine::Thermal::ThermalParams thermal;
    Longwinter::Apply::ConsequenceParams consequences;
    DebugFlags debug;
    Longwinter::Apply::VisualParams visual;
    const auto result = ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(result.rejected, 0);
    LW_CHECK(consequences == Longwinter::Apply::ConsequenceParams{});
    LW_CHECK(visual == Longwinter::Apply::VisualParams{});
}

LW_TEST(Mapper_SettingsCatalog_PagesAreInOrderAndFitSkyUI)
{
    const auto pages = SettingsPages();
    LW_CHECK(!pages.empty());
    std::size_t page = 0;
    std::map<std::string_view, int> per_page;
    for (const auto& entry : SettingsCatalog()) {
        // Grouped in page order: never goes back to an earlier page.
        while (page < pages.size() && pages[page] != entry.page) {
            ++page;
        }
        LW_CHECK(page < pages.size());
        ++per_page[entry.page];
    }
    for (const auto& name : pages) {
        LW_CHECK(per_page[name] > 0);
        LW_CHECK(per_page[name] <= 120); // SkyUI holds 128 options a page, headers included
    }
}

LW_TEST(Mapper_SettingsCatalog_ExcludedHasReasons)
{
    LW_CHECK(IsExcludedSetting("debug", "bDumpTick"));
    LW_CHECK(IsExcludedSetting("Debug", "sMarca"));
    LW_CHECK(IsExcludedSetting("NPCs", "iSeguidorRefresco"));
    LW_CHECK(!IsExcludedSetting("NPCs", "iTetoAtores"));
    for (const auto& excluded : ExcludedSettings()) {
        LW_CHECK(excluded.reason.size() > 10);
    }
}
