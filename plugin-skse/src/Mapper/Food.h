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

#include <string>
#include <string_view>
#include <vector>

namespace Longwinter::Mapper
{
    inline constexpr bool kWarmMealsInRelease = false;

    enum class HotKind
    {
        None,
        Food,
        Drink
    };

    const char* ToString(HotKind kind); // for the log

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
    HotTaken CapHotHeat(float food, float drink, const Engine::Thermal::ThermalInput& input, const CellClimate& place,
        const Engine::Thermal::ThermalParams& thermal);

    // "1.5 h" from one hour up, "20 min" below it (game time).
    std::string HotHoursText(float hours);

    // The text of the Warm Inside effect (D283): what is running, how long it
    // has left, and what it does now. Empty when nothing runs.
    std::string WarmInsideText(float food_hours_left, float drink_hours_left, float warming_now, bool counts);
}