#pragma once

// Fase 17 (D294-D299): the Survival and Camping skills rise by playing.
//
// Pure: no engine header. The runtime reads the Custom Skills Framework
// globals (level, ratio, perk points) and the lock globals, asks this file
// what one source is worth, and writes the answer back. The globals live in
// Longwinter_CSF.esp, so the save keeps them and no co-save record changes.
//
// The level runs from iNivelInicial (15) to iNivelMaximo (100), like a
// vanilla skill on the CSF menu; one perk point every iNiveisPorPonto (25)
// levels, never more points than perks left to buy.

#include "Engine/Thermal/ThermalTypes.h"
#include "Mapper/CampPluginIds.inc"
#include "Mapper/MapperParams.h"

#include <array>

namespace Longwinter::Mapper
{
    enum class SkillTree : int
    {
        Survival = 0,
        Camping = 1,
    };

    // Where the experience comes from (D294).
    enum class SkillSource : int
    {
        Cold = 0,  // Survival: cold outdoors, no shelter, no fire
        Mount = 1, // Camping: a camp pitched
        Fire = 2,  // Camping: a campfire lit
        Sleep = 3, // Camping: a night slept in our tent
    };

    const char* ToString(SkillTree tree);
    const char* ToString(SkillSource source);
    SkillTree TreeOf(SkillSource source);

    inline constexpr int kPerksPerTree = 5;
    struct PerkRequirement
    {
        int level;
        unsigned int global;
    };
    inline constexpr auto kStandardPerkRequirements =
        std::to_array<PerkRequirement>({ LW_CSF_STANDARD_REQUIREMENTS });
    int PerkRequiredLevel(int standard_level, const MapperParams& params);

    struct SkillLevel
    {
        int level = 15;
        float ratio = 0.0f; // progress to the next level, [0, 1)
        int points = 0;     // perk points not spent
    };

    // The globals as the save holds them, made sane: a level under the start
    // (a fresh save holds 0) is the start; a ratio outside [0, 1) or not
    // finite is 0; negative points are 0; a level over the top is the top.
    SkillLevel ReadSkill(float level, float ratio, float points, const MapperParams& params);

    // The experience one level asks for: fXpPorNivel + fXpPorNivelPasso *
    // (level - start), never under 0.01.
    float XpToNextLevel(int level, const MapperParams& params);

    struct SkillAdvance
    {
        SkillLevel before;
        SkillLevel after;
        float xp = 0.0f;
        int levels = 0;          // levels gained
        int points_granted = 0;  // perk points gained
        int points_held = 0;     // thresholds crossed with no perk left to buy
        bool at_max = false;     // the level is at the top (xp kept out)
    };

    // `owned` = the perks of the tree the player has. A point is granted at
    // each level that is a multiple of iNiveisPorPonto, while points + owned
    // stay under kPerksPerTree.
    SkillAdvance AdvanceSkill(const SkillLevel& skill, float xp, int owned, const MapperParams& params);
    bool RecoverLevel100Point(SkillLevel& skill, int owned, const MapperParams& params);

    // The repetition locks (D295), kept in globals of the CSF plugin. Hours
    // are GAME hours since the start of the game; a day is hours / 24.
    struct SkillLocks
    {
        float mount_hours = -1.0e9f; // the last mount that paid
        float fire_hours = -1.0e9f;  // the last fire lit that paid
        int sleep_day = -1;          // the game day of the last sleep that paid
        int cold_day = -1;           // the game day the cold counter belongs to
        float cold_today = 0.0f;     // cold experience paid on that day
    };

    struct SkillGrant
    {
        float xp = 0.0f;
        const char* refused = nullptr; // why nothing was paid; nullptr = paid
    };

    int GameDayOf(float game_hours);

    SkillGrant GrantMount(SkillLocks& locks, float now_hours, const MapperParams& params);
    SkillGrant GrantFire(SkillLocks& locks, float now_hours, const MapperParams& params);
    // `in_tent`: the sleep ended with one of our tents in the camp radius
    // (a conjured shelter does not count, as in the Campfire).
    SkillGrant GrantSleep(SkillLocks& locks, float now_hours, bool in_tent, const MapperParams& params);

    // One tick of the player's place, for the Survival source.
    struct ColdExposure
    {
        bool interior = false;
        bool sheltered = false;  // a tent or a shelter applied this tick
        bool near_heat = false;  // a fire or heat source in reach
        float environment = 0.0f; // the air before magic (< 0 = the cold side)
        Engine::Thermal::Stage stage = Engine::Thermal::Stage::Fresco;
        float real_seconds = 0.0f;
        // D316: the camp blueprint is on - placing is not surviving.
        bool blueprint = false;
    };

    // Why this tick does not count (nullptr = it counts): blueprint, interior,
    // sheltered, near_heat, not_cold (environment >= 0), stage (warmer than
    // Com frio, or Morte: surviving is the point).
    const char* ColdRefusal(const ColdExposure& exposure);

    // fXpFrioPorMinuto per real minute of counted cold, up to fXpFrioTetoDia
    // per game day.
    SkillGrant GrantCold(SkillLocks& locks, const ColdExposure& exposure, float now_hours, const MapperParams& params);
}
