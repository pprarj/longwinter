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
        Choice = 4, // an int picked by name from `choices` (D171)
        Key = 5,    // an int DirectInput key code, edited as a key map (D171)
    };

    // D171: who the entry is for. Player entries are the ones a player
    // changes by taste or difficulty without knowing the model - they sit on
    // the first pages and carry a help line. Advanced entries are the model's
    // numbers, on the pages after them.
    enum class SettingTier : std::int32_t
    {
        Player = 0,
        Advanced = 1,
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
        SettingTier tier = SettingTier::Advanced;
        std::string_view help;    // one line on what changes in the game; Player entries only
        std::string_view choices; // Choice only: the names of 0, 1, 2... split by '|'
    };

    struct ExcludedSetting
    {
        std::string_view section;
        std::string_view key; // "*" = every key of the section
        std::string_view reason;
    };

    // Menu pages, in order: every Player page before every Advanced page.
    std::span<const std::string_view> SettingsPages();

    // The tier of a page (all its entries share it); Advanced for a page
    // the catalog does not know. Matched without case (D168).
    SettingTier PageTier(std::string_view page);

    // D181: the sentence at the top of a page, one per page; empty for a
    // page the catalog does not know. Matched without case (D168).
    std::string_view PageIntro(std::string_view page);

    // The names of a Choice entry, split at '|'; empty for any other kind.
    std::vector<std::string_view> SettingChoices(const SettingEntry& entry);

    // Every entry, grouped by page in page order.
    std::span<const SettingEntry> SettingsCatalog();
    bool SettingAvailable(const SettingEntry& entry);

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
