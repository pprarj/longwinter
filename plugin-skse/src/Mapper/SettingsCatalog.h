#pragma once

// SettingsCatalog.h
// Longwinter - Mapper (pure, D149)
//
// The one list of player settings both menus show: the SkyUI MCM (through
// the LW_Settings natives) and the SKSE Menu Framework page. Each entry names
// its ini key, how it is edited and its default, which is the value the
// shipped Longwinter.ini documents (and that, the banco checks, is the code
// default). Keys left out of the menus are listed in ExcludedSettings with
// the reason; the banco fails when a key of the shipped ini is in neither
// list, so a new ini key cannot silently miss the menus.

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace Longwinter::Mapper
{
    enum class SettingKind : std::int32_t
    {
        Bool = 0,
        Int = 1,
        Float = 2,
        Text = 3,
    };

    struct SettingEntry
    {
        std::string_view page;
        std::string_view section;
        std::string_view key;
        std::string_view label;
        SettingKind kind;
        std::string_view def; // as the shipped ini writes it
        float min = 0.0f;     // Int and Float only
        float max = 1.0f;
        float step = 1.0f;
        int decimals = 0;     // shown digits after the point
    };

    struct ExcludedSetting
    {
        std::string_view section;
        std::string_view key; // "*" = every key of the section
        std::string_view reason;
    };

    // Menu pages, in order.
    std::span<const std::string_view> SettingsPages();

    // Every entry, grouped by page in page order.
    std::span<const SettingEntry> SettingsCatalog();

    std::span<const ExcludedSetting> ExcludedSettings();

    // True when [section] key is listed in ExcludedSettings (case-insensitive).
    bool IsExcludedSetting(std::string_view section, std::string_view key);

    // D168: lookups by a name that came from Papyrus. The VM keeps one
    // spelling per string, whatever the case, and hands back the first one
    // it met ("Shelter" can arrive as "shelter"), so a name is a key here
    // only without case.
    std::vector<std::int32_t> PageEntryIndices(std::string_view page);
    const SettingEntry* FindSetting(std::string_view section, std::string_view key);
}
