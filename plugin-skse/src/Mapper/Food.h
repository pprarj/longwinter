#pragma once

// Food.h
// Longwinter - Mapper (pure)
//
// Fase 15 (D280-D284): hot food and hot drink. Eating a hot food or drinking
// a hot drink starts a clock in game hours; while it runs, the Assemble gives
// the core hot_food_bonus or hot_drink_bonus. Eating again renews the clock
// up to a ceiling and never adds a second bonus (D282). The heat taken in
// only fills the cold the body is missing, after the magic, so it never
// warms the body past neutral - and so never towards Exhaustion (D280). At
// the Basic level, where heat has no influence, it does nothing unless the
// .ini says so (D282). What counts as hot is a list of Plugin|FormID, one
// for food and one for drink, in the .ini (D281).
//
// No engine header: the runtime reads the clocks and the lists and fills
// Harvest::hot_food_active and hot_drink_active.

#include "Apply/Visual.h"
#include "Engine/Thermal/ThermalInput.h"
#include "Engine/Thermal/ThermalParams.h"
#include "Engine/Thermal/ThermalTypes.h"
#include "Mapper/CellClimate.h"
#include "Mapper/MapperParams.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Longwinter::Mapper
{
    enum class HotKind
    {
        None,
        Food,
        Drink,
        Alcohol,
        Refreshing
    };

    const char* ToString(HotKind kind); // for the log

    inline constexpr float kAlcoholWarmth = 2.0f;
    inline constexpr float kAlcoholHours = 0.5f;
    inline constexpr std::string_view kVanillaAlcohol =
        "Skyrim.esm|107A8A, Skyrim.esm|0F693F, Skyrim.esm|0F257E, Skyrim.esm|0D055E, Skyrim.esm|0B91D7, Skyrim.esm|085368, "
        "Skyrim.esm|065C39, Skyrim.esm|065C38, Skyrim.esm|065C37, Skyrim.esm|0555E8, Skyrim.esm|0C5349, Skyrim.esm|0C5348, "
        "Skyrim.esm|09380D, Skyrim.esm|0508CA, Skyrim.esm|03133C, Skyrim.esm|03133B, Skyrim.esm|036D53, Skyrim.esm|034C5E, "
        "Skyrim.esm|034C5D, Skyrim.esm|01895F, Skyrim.esm|02C35A, HearthFires.esm|003536, HearthFires.esm|003535, "
        "Dragonborn.esm|03572F, Dragonborn.esm|0320DF, Dragonborn.esm|024E0B, Dragonborn.esm|0248CE, "
        "Dragonborn.esm|0248CC, Dragonborn.esm|0207E6, Dragonborn.esm|0207E5";

    // A list of "Plugin|HEX" separated by commas. Blank entries are skipped;
    // an entry that does not read is counted in `rejected` and left out.
    struct HotList
    {
        std::vector<Apply::FormRef> forms;
        int rejected = 0;
    };
    HotList ParseHotList(std::string_view text);

    // The hour the clock ends after eating at `now_hours`, with `until` the
    // hour it ended before: what is left plus `hours`, never more than
    // `cap_hours` from now (D282). With the cap equal to the duration,
    // eating again only fills the clock back to full. A cap below the
    // duration reads as the duration; a duration that is not positive keeps
    // the clock as it was.
    float RenewHotUntil(float until, float now_hours, float hours, float cap_hours);

    // Game hours left on a clock; 0 when it ended or never ran.
    float HotHoursLeft(float until, float now_hours);

    // Whether hot food and drink count at this level: the switch on, and not
    // the Basic level unless [Comida] bNoBasico (D282).
    bool HotCounts(Engine::Thermal::Difficulty level, const MapperParams& params);

    struct HotProfile
    {
        float warmth = 0.0f;
        float hours = 0.0f;
        float cap = 0.0f;
    };
    HotProfile ProfileFor(HotKind kind, const MapperParams& params, float warm_sip = 0.0f);

    struct HotClocks
    {
        float now = 0.0f;
        std::optional<float> food;
        std::optional<float> drink;
        std::optional<float> alcohol;
    };

    struct FoodCardContext
    {
        Engine::Thermal::Difficulty difficulty{};
        float body = 0.0f;
        float cold_room = 0.0f;
        float warm_sip = 0.0f;
        float trail_cook = 0.0f;
        HotClocks clocks;
    };
    std::string FoodCardLine(HotKind kind, const FoodCardContext& context, const MapperParams& params);

    // A single consumption changes the carried temperature within its own cap.
    // The caller applies this once before the normal thermal simulation resumes.
    float AfterFoodImpulse(float body, HotKind kind, bool hot_environment,
        Engine::Thermal::Difficulty level, const MapperParams& params, float trail_cook = 0.0f);

    // The heat the core receives this tick (D280): food first, then drink,
    // each never past what the cold leaves missing (`room`, in degrees of
    // the bonus) once the magic already filled is counted. `input` is the
    // tick's input with the magic filled and the shelter offset NOT yet
    // added; `place` the sheltered climate the Assemble uses.
    struct HotTaken
    {
        float food = 0.0f;
        float drink = 0.0f;
        float room = 0.0f;
    };
    HotTaken LimitHotHeat(float food, float drink, float room);
    HotTaken CapHotHeat(float food, float drink, Engine::Thermal::ThermalInput probe, const CellClimate& place,
        const Engine::Thermal::ThermalParams& thermal);

    // The Warm Inside tooltip names the active sources and applied warmth.
    // The native effect owns the countdown. Empty when nothing runs.
    std::string WarmInsideText(float food_hours_left, float drink_hours_left, std::optional<float> warming_now, bool counts,
        float alcohol_hours_left = 0.0f);

    float WarmInsideDisplaySeconds(float hours_left, float timescale);
}
