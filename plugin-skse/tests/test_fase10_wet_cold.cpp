// test_fase10_wet_cold.cpp
// D156 - wet in the cold, away from heat, the body does not warm.
// D157 - in the cold, wetness dries slowly unless near heat.
// Every rule both ways: with and without heat, wet and dry, cold and mild.

#include "TestFramework.h"

#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/Body.h"
#include "Mapper/HeatSeed.h"

#include <algorithm>
#include <cmath>
#include <limits>

using namespace Longwinter::Engine::Thermal;
using namespace Longwinter::Mapper;

namespace
{
    // Out of the water on the Dawnstar coast on a clear day: about -23 (D156).
    constexpr float kDawnstarClear = -22.8f;

    ThermalInput WetOutOfWater()
    {
        ThermalInput in;
        in.ambient_temp = kDawnstarClear;
        in.clothing_insulation = 40.0f; // a dressed traveller: the dry target sits well above -80
        in.wetness = 1.0f;
        in.prev_body_temp = -80.0f;
        return in;
    }

    ThermalOutput Step(ThermalInput& in, const ThermalParams& params)
    {
        const ThermalOutput out = Tick(in, params);
        in.prev_body_temp = out.body_temp;
        in.prev_exposure_debt = out.exposure_debt;
        in.prev_frostbite_marker = out.frostbite_marker;
        return out;
    }

    float AfterTicks(ThermalInput in, const ThermalParams& params, int n)
    {
        for (int i = 0; i < n; ++i) {
            Step(in, params);
        }
        return in.prev_body_temp;
    }
}

// The author's case: soaked, out of the water, cold, no fire - the body
// never rises, tick after tick. The same body DRY rises, so the hold is the
// rule and not a target that happens to be low.
LW_TEST(WetCold_NoHeat_BodyNeverRises)
{
    const ThermalParams params;
    ThermalInput in = WetOutOfWater();
    LW_CHECK(WetColdHoldsWarming(in, params));
    for (int i = 0; i < 400; ++i) {
        const float before = in.prev_body_temp;
        const ThermalOutput out = Step(in, params);
        LW_CHECK(out.body_temp <= before + 1e-4f);
    }

    ThermalInput dry = WetOutOfWater();
    dry.wetness = 0.0f;
    LW_CHECK(AfterTicks(dry, params, 100) > -60.0f);
}

// Next to a fire it recovers, as before the rule.
LW_TEST(WetCold_NearFire_Recovers)
{
    const ThermalParams params;
    ThermalInput in = WetOutOfWater();
    in.heat_sources = { { 50.0f, 1.5f } };
    LW_CHECK(SumHeatSources(in.heat_sources, params) >= params.molhado_calor_limiar);
    LW_CHECK(!WetColdHoldsWarming(in, params));
    LW_CHECK(AfterTicks(in, params, 100) > -60.0f);
}

// A fire far away (under the heat line) does not count as near.
LW_TEST(WetCold_FarFire_StillHeld)
{
    const ThermalParams params;
    ThermalInput in = WetOutOfWater();
    in.heat_sources = { { 50.0f, 12.0f } };
    LW_CHECK(SumHeatSources(in.heat_sources, params) < params.molhado_calor_limiar);
    LW_CHECK(WetColdHoldsWarming(in, params));
    LW_CHECK(AfterTicks(in, params, 100) <= -80.0f + 1e-4f);
}

// Below the wetness line the body warms again.
LW_TEST(WetCold_BelowWetLine_Recovers)
{
    const ThermalParams params;
    ThermalInput in = WetOutOfWater();
    in.wetness = params.molhado_sem_recuperar - 0.05f;
    LW_CHECK(!WetColdHoldsWarming(in, params));
    LW_CHECK(AfterTicks(in, params, 100) > -80.0f + 1.0f);
}

// Wet in a mild place (above the cold line) the body warms.
LW_TEST(WetMild_Recovers)
{
    const ThermalParams params;
    ThermalInput in = WetOutOfWater();
    in.ambient_temp = 5.0f;
    LW_CHECK(!WetColdHoldsWarming(in, params));
    LW_CHECK(AfterTicks(in, params, 100) > -40.0f);
}

// The rule only holds warming: wet in the cold the body still falls.
LW_TEST(WetCold_StillCools)
{
    const ThermalParams params;
    ThermalInput in = WetOutOfWater();
    in.clothing_insulation = 0.0f;
    in.prev_body_temp = 0.0f;
    LW_CHECK(AfterTicks(in, params, 50) < -10.0f);
}

// Magic, food, drink and race are not heat sources for the rule.
LW_TEST(WetCold_MagicIsNotAHeatSource)
{
    const ThermalParams params;
    ThermalInput in = WetOutOfWater();
    in.magic_bonus = 30.0f;
    in.hot_food_bonus = 10.0f;
    in.hot_drink_bonus = 10.0f;
    in.race = PlayableRace::Nord;
    LW_CHECK(WetColdHoldsWarming(in, params));
}

// A wetness line above 1 turns the rule off; NaN parameters stay finite.
LW_TEST(WetCold_OffSwitch_AndDegenerate)
{
    ThermalParams off;
    off.molhado_sem_recuperar = 1.5f;
    ThermalInput in = WetOutOfWater();
    LW_CHECK(!WetColdHoldsWarming(in, off));
    LW_CHECK(AfterTicks(in, off, 100) > -80.0f + 1.0f);

    ThermalParams nan_params;
    nan_params.molhado_sem_recuperar = std::numeric_limits<float>::quiet_NaN();
    nan_params.molhado_frio_limiar = std::numeric_limits<float>::quiet_NaN();
    nan_params.molhado_calor_limiar = std::numeric_limits<float>::quiet_NaN();
    LW_CHECK(std::isfinite(AfterTicks(in, nan_params, 10)));
}

// --- D157: drying -----------------------------------------------------------

LW_TEST(ColdDrying_Factor_Shape)
{
    const MapperParams p;
    LW_CHECK_NEAR(ColdDryingFactor(10.0f, 0.0f, p), 1.0, 1e-6);
    LW_CHECK_NEAR(ColdDryingFactor(0.0f, 0.0f, p), 1.0, 1e-6);
    LW_CHECK_NEAR(ColdDryingFactor(-12.5f, 0.0f, p), 1.0 - 0.5 * (1.0 - 0.15), 1e-5);
    LW_CHECK_NEAR(ColdDryingFactor(-25.0f, 0.0f, p), 0.15, 1e-6);
    LW_CHECK_NEAR(ColdDryingFactor(-60.0f, 0.0f, p), 0.15, 1e-6);
    // Near heat the cold does not slow it.
    LW_CHECK_NEAR(ColdDryingFactor(-60.0f, 20.0f, p), 1.0, 1e-6);
    // Degenerate: inverted or NaN lines stay inside [minimo, 1].
    MapperParams bad;
    bad.secar_frio_pleno = 5.0f;
    LW_CHECK_NEAR(ColdDryingFactor(-1.0f, 0.0f, bad), 0.15, 1e-6);
    bad.secar_frio_minimo = std::numeric_limits<float>::quiet_NaN();
    const float f = ColdDryingFactor(-1.0f, 0.0f, bad);
    LW_CHECK(std::isfinite(f) && f >= 0.0f && f <= 1.0f);
}

namespace
{
    // Seconds (3 s ticks) for wetness to fall from 1.0 to 0.5.
    float SecondsToHalf(const WetnessEnvironment& env, float sealing, const MapperParams& p)
    {
        float w = 1.0f;
        float t = 0.0f;
        while (w > 0.5f && t < 100000.0f) {
            w = StepWetness(w, sealing, env, 3.0f, p);
            t += 3.0f;
        }
        return t;
    }
}

// The order of magnitude the instruction asked for: wet in the cold without
// a fire takes several minutes to halve, not the ~2 of before.
LW_TEST(ColdDrying_DawnstarClear_SeveralMinutesToHalf)
{
    const MapperParams p;
    WetnessEnvironment cold;
    cold.ambient_temp = kDawnstarClear;
    WetnessEnvironment mild;
    mild.ambient_temp = 5.0f;

    const float cold_half = SecondsToHalf(cold, 0.0f, p);
    const float mild_half = SecondsToHalf(mild, 0.0f, p);
    LW_CHECK(mild_half <= 130.0f); // ~2 min, as before D157
    LW_CHECK(cold_half >= 5.0f * 60.0f);
    LW_CHECK(cold_half <= 15.0f * 60.0f);
}

// Near a fire, the cold does not slow the drying: the same as in the mild.
LW_TEST(ColdDrying_NearHeat_AsFastAsMild)
{
    const MapperParams p;
    WetnessEnvironment cold_fire;
    cold_fire.ambient_temp = -40.0f;
    cold_fire.heat_received = 30.0f;
    WetnessEnvironment mild_fire = cold_fire;
    mild_fire.ambient_temp = 5.0f;
    LW_CHECK_NEAR(StepWetness(1.0f, 0.2f, cold_fire, 3.0f, p), StepWetness(1.0f, 0.2f, mild_fire, 3.0f, p), 1e-6);

    WetnessEnvironment cold_no_fire = cold_fire;
    cold_no_fire.heat_received = 0.0f;
    LW_CHECK(StepWetness(1.0f, 0.2f, cold_fire, 3.0f, p) < StepWetness(1.0f, 0.2f, cold_no_fire, 3.0f, p));
}

// --- Through the Mapper: the shipwreck on the Dawnstar coast ----------------

namespace
{
    Harvest DawnstarShore()
    {
        Harvest h;
        h.cell.cell_id = 0xD0;
        h.cell.interior = false;
        h.cell.has_region_weather = true;
        h.cell.region_snow_share = 0.60f;
        h.cell.weather_pleasant = true;
        h.cell.game_hour = 12.0f;
        return h;
    }

    struct Walk
    {
        float body_max_wet = -1000.0f; // the highest body while wet at or over the line
        float t_line = -1.0f;          // seconds until the wetness fell under the line
        float body_max = -1000.0f;
        float body_end = 0.0f;
        float wetness_end = 0.0f;
        bool always_held = true;
    };

    Walk WalkShore(Harvest harvest, int ticks)
    {
        const MapperParams mapper;
        const ThermalParams thermal;
        ActorThermalState state;
        state.body_temp = -80.0f;
        state.wetness = 1.0f;
        CellTemperatureState cells;
        Walk walk;
        for (int i = 0; i < ticks; ++i) {
            const Assembled a = Assemble(harvest, state, cells, 3.0f, mapper, thermal);
            const ThermalOutput out = Tick(a.input, thermal);
            walk.body_max = std::max(walk.body_max, out.body_temp);
            if (a.input.wetness >= thermal.molhado_sem_recuperar) {
                walk.always_held = walk.always_held && a.wet_cold_hold;
                walk.body_max_wet = std::max(walk.body_max_wet, out.body_temp);
            } else if (walk.t_line < 0.0f) {
                walk.t_line = (i + 1) * 3.0f;
            }
            state = Advance(a.input, out);
        }
        walk.body_end = state.body_temp;
        walk.wetness_end = state.wetness;
        return walk;
    }
}

// Soaked, out of the water, clear day, no fire: while the clothes are wet at
// or over the line the body does not rise. D160: the calm clear noon now
// carries the sun (M5) and dries faster (M1) - naked, the clothes reach the
// line in a little over four real minutes (was more than five); still more
// than three.
LW_TEST(WetCold_Assemble_DawnstarShipwreck_NoFire)
{
    const Walk walk = WalkShore(DawnstarShore(), 100);
    LW_CHECK(walk.body_max_wet <= -80.0f + 1e-3f);
    LW_CHECK(walk.always_held);
    LW_CHECK(walk.t_line > 180.0f);
}

// The same shore with a camp fire at 1.5 m: the body recovers and the
// clothes dry faster.
LW_TEST(WetCold_Assemble_DawnstarShipwreck_WithFire)
{
    Harvest harvest = DawnstarShore();
    harvest.heat = { { HeatTier::Large, 1.5f * kUnitsPerMeter } };
    const Walk walk = WalkShore(harvest, 100);
    const Walk no_fire = WalkShore(DawnstarShore(), 100);
    LW_CHECK(walk.body_end > -60.0f);
    LW_CHECK(walk.t_line > 0.0f && walk.t_line < no_fire.t_line);
}
