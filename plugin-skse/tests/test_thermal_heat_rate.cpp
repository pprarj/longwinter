// test_thermal_heat_rate.cpp
// The heat has a rate of its own. Warming splits by where the body IS:
// below the comfort band it recovers from the cold at taxa_aquecer, from the
// band up it heats past comfort at taxa_calor. Four groups: the forge per
// level, the cold side unchanged, the crossing of the band, and the limits.

#include "TestFramework.h"

#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"

#include <cmath>

using namespace Longwinter::Engine::Thermal;

namespace
{
    constexpr int kSixMinutes = 120; // ticks of 3 s
    constexpr int kFiveMinutes = 100;
    constexpr int kNever = 20000;

    // The Heljarchen basement forge, at the distances measured in game after
    // activating it: 60 at 0 m, 40 at 3.3 m. Nord, ambient 0.
    // D212: a fire alone now stops at Quente (teto_fogo), so these cases,
    // which measure the HEAT RATE, carry the forge's heat as a hot place of
    // the same size instead - the environment, scaled by the level, is the
    // one the forge gave before, and every timing below still holds.
    ThermalInput Forge(Difficulty level, float insulation, float sealing, float volume)
    {
        ThermalInput in;
        in.ambient_temp = SumHeatSources({ { 60.0f, 0.0f }, { 40.0f, 3.30f } }, ThermalParams{});
        in.race = PlayableRace::Nord;
        in.difficulty = level;
        in.clothing_insulation = insulation;
        in.clothing_sealing = sealing;
        in.clothing_volume = volume;
        return in;
    }

    // Four pieces of hide, as the clothing mapper reads them.
    ThermalInput ForgeHide(Difficulty level) { return Forge(level, 64.0f, 0.400f, 40.0f); }

    // Ticks, from `start`, until the body first reaches `threshold`; -1 if
    // it never does within kNever ticks.
    int TicksToReach(ThermalInput in, const ThermalParams& params, float start, float threshold)
    {
        in.prev_body_temp = start;
        in.delta_seconds = params.tique_segundos;
        for (int t = 1; t <= kNever; ++t) {
            in.prev_body_temp = Tick(in, params).body_temp;
            if (in.prev_body_temp >= threshold) {
                return t;
            }
        }
        return -1;
    }

    float BodyAfter(ThermalInput in, const ThermalParams& params, float start, int ticks)
    {
        in.prev_body_temp = start;
        in.delta_seconds = params.tique_segundos;
        for (int t = 0; t < ticks; ++t) {
            in.prev_body_temp = Tick(in, params).body_temp;
        }
        return in.prev_body_temp;
    }

    // Fraction of the way to the target one nominal tick covers.
    float OneTickFraction(float start, float ambient, const ThermalParams& params)
    {
        ThermalInput in;
        in.ambient_temp = ambient;
        in.prev_body_temp = start;
        in.delta_seconds = params.tique_segundos;
        const float target = ambient; // no clothing, no heat, no activity: target = ambient
        return (Tick(in, params).body_temp - start) / (target - start);
    }

    // The model before the heat rate existed: every warming at taxa_aquecer.
    ThermalParams OldModel()
    {
        ThermalParams p;
        p.taxa_calor = p.taxa_aquecer;
        return p;
    }
}

// --- 1. The forge, per level ---

// Middle level, hide: safe at 5 real minutes, fainting at about 6 - two game
// hours at timescale 20. A few items at the anvil cost nothing.
LW_TEST(HeatRate_Forge_Intermediario_Hide_FaintsAtAboutSixMinutes)
{
    const ThermalParams params;
    const ThermalInput in = ForgeHide(Difficulty::Intermediario);
    LW_CHECK(BodyAfter(in, params, 0.0f, kFiveMinutes) < 90.0f);
    const int ticks = TicksToReach(in, params, 0.0f, 90.0f);
    LW_CHECK(ticks >= kSixMinutes - 5);
    LW_CHECK(ticks <= kSixMinutes + 5);
    // And the old rate fainted in about half the time - the defect this rate fixes.
    LW_CHECK(TicksToReach(in, OldModel(), 0.0f, 90.0f) < kSixMinutes * 2 / 3);
}

// The hardest level bites before 5 minutes, dressed or not: it is the level
// that asks the player to adapt. Slower than before, still well short of the
// middle level.
LW_TEST(HeatRate_Forge_Realista_BitesBeforeFiveMinutes)
{
    const ThermalParams params;
    for (const ThermalInput in : { ForgeHide(Difficulty::Realista), Forge(Difficulty::Realista, 0.0f, 0.0f, 0.0f) }) {
        const int ticks = TicksToReach(in, params, 0.0f, 90.0f);
        LW_CHECK(ticks > 0);
        LW_CHECK(ticks < kFiveMinutes);
        LW_CHECK(ticks > TicksToReach(in, OldModel(), 0.0f, 90.0f));
    }
}

// The easiest level never gets there: the forge's target is below 90.
LW_TEST(HeatRate_Forge_Basico_NeverFaints)
{
    const ThermalParams params;
    LW_CHECK_EQ(TicksToReach(ForgeHide(Difficulty::Basico), params, 0.0f, 90.0f), -1);
}

// Arriving cold does not buy extra time at the forge beyond the recovery: the
// climb to the band is fast, and the slow part starts from the band.
LW_TEST(HeatRate_Forge_ArrivingCold_RecoversFastThenClimbsSlow)
{
    const ThermalParams params;
    const ThermalInput in = ForgeHide(Difficulty::Intermediario);
    const int from_comfort = TicksToReach(in, params, 0.0f, 90.0f);
    const int from_cold = TicksToReach(in, params, -80.0f, 90.0f);
    LW_CHECK(from_cold > from_comfort);
    // From -80 to the band at taxa_aquecer takes a handful of ticks; had the
    // whole climb been at taxa_calor it would take many more.
    LW_CHECK(from_cold - from_comfort < 30);
}

// --- 2. The cold side did not move ---

// A body in Hypothermia next to a fire leaves it, and reaches the comfort
// band, on exactly the same tick as before the heat rate existed - on the
// three levels, with a fire that barely saves you and one that easily does,
// rested or not. Without this case the split could run on direction and
// nothing would say so.
LW_TEST(HeatRate_ColdRecovery_Unchanged)
{
    struct Fire { float ambient; float output; float distance; };
    const Fire fires[] = { { -20.0f, 60.0f, 1.5f }, { -40.0f, 30.0f, 2.0f } };
    for (const Difficulty level : { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista }) {
        for (const Fire& f : fires) {
            for (const bool rested : { false, true }) {
                ThermalInput in;
                in.ambient_temp = f.ambient;
                in.heat_sources = { { f.output, f.distance } };
                in.race = PlayableRace::Nord;
                in.difficulty = level;

                const auto walk = [&](const ThermalParams& base, float threshold) {
                    ThermalInput step = in;
                    step.prev_body_temp = -85.0f;
                    step.delta_seconds = base.tique_segundos;
                    for (int t = 1; t <= kNever; ++t) {
                        const ThermalParams p = rested ? RestedParams(base, step.prev_body_temp) : base;
                        step.prev_body_temp = Tick(step, p).body_temp;
                        if (step.prev_body_temp >= threshold) {
                            return t;
                        }
                    }
                    return -1;
                };

                const ThermalParams now;
                const int leave_now = walk(now, -70.0f + 1e-4f);
                const int leave_old = walk(OldModel(), -70.0f + 1e-4f);
                const int band_now = walk(now, -25.0f);
                const int band_old = walk(OldModel(), -25.0f);
                LW_CHECK(leave_old > 0);
                LW_CHECK_EQ(leave_now, leave_old);
                LW_CHECK_EQ(band_now, band_old);
            }
        }
    }
}

// Below the band, one tick of warming covers exactly taxa_aquecer of the
// way - the rate the "out of Hypothermia" calibration was made with.
LW_TEST(HeatRate_BelowBand_UsesTaxaAquecer)
{
    const ThermalParams params;
    LW_CHECK_NEAR(OneTickFraction(-80.0f, -30.0f, params), params.taxa_aquecer, 1e-4);
}

// Cooling keeps its one rate, in the band or out of it.
LW_TEST(HeatRate_Cooling_Untouched)
{
    const ThermalParams params;
    LW_CHECK_NEAR(OneTickFraction(10.0f, -80.0f, params), params.taxa_esfriar, 1e-4);
    LW_CHECK_NEAR(OneTickFraction(60.0f, 0.0f, params), params.taxa_esfriar, 1e-4);
}

// --- 3. Crossing the band ---

// A body below the band heading for a hot target switches rate on the way:
// first ticks at taxa_aquecer, later ones at taxa_calor.
LW_TEST(HeatRate_Crossing_SwitchesRateOnTheWay)
{
    const ThermalParams params;
    ThermalInput in;
    in.ambient_temp = 60.0f;
    in.prev_body_temp = -60.0f;
    in.delta_seconds = params.tique_segundos;

    bool saw_recover = false;
    bool saw_heat = false;
    for (int t = 0; t < 200; ++t) {
        const float before = in.prev_body_temp;
        const float after = Tick(in, params).body_temp;
        const float fraction = (after - before) / (60.0f - before);
        if (after < -25.0f) {
            LW_CHECK_NEAR(fraction, params.taxa_aquecer, 1e-4);
            saw_recover = true;
        } else if (before >= -25.0f) {
            LW_CHECK_NEAR(fraction, params.taxa_calor, 1e-4);
            saw_heat = true;
        } else {
            // The tick that crosses the edge sits between the two rates.
            LW_CHECK(fraction < params.taxa_aquecer);
            LW_CHECK(fraction > params.taxa_calor);
        }
        in.prev_body_temp = after;
    }
    LW_CHECK(saw_recover);
    LW_CHECK(saw_heat);
}

// N short ticks and one tick N times longer land on the same body, also when
// the path crosses the edge - a load hitch cannot skip the slow rate.
LW_TEST(HeatRate_Crossing_ComposesAcrossTickLength)
{
    const ThermalParams params;
    ThermalInput in;
    in.ambient_temp = 60.0f;
    in.prev_body_temp = -40.0f;

    ThermalInput stepped = in;
    stepped.delta_seconds = params.tique_segundos;
    for (int i = 0; i < 40; ++i) {
        stepped.prev_body_temp = Tick(stepped, params).body_temp;
    }
    ThermalInput single = in;
    single.delta_seconds = params.tique_segundos * 40.0f;
    const float one_long_tick = Tick(single, params).body_temp;

    LW_CHECK(stepped.prev_body_temp > -25.0f); // the path did cross
    LW_CHECK_NEAR(one_long_tick, stepped.prev_body_temp, 0.01);
}

// --- 4. The limits ---

// Exactly on the edge the body is in the band: the heat rate. Just below it,
// the result is continuous - no step at the edge.
LW_TEST(HeatRate_Edge_IsInTheBand_AndContinuous)
{
    const ThermalParams params;
    LW_CHECK_NEAR(OneTickFraction(-25.0f, 60.0f, params), params.taxa_calor, 1e-4);

    ThermalInput at;
    at.ambient_temp = 60.0f;
    at.prev_body_temp = -25.0f;
    ThermalInput below = at;
    below.prev_body_temp = -25.001f;
    LW_CHECK_NEAR(Tick(at, params).body_temp, Tick(below, params).body_temp, 0.01);
}

// A warm target that stays below the edge is all recovery: taxa_aquecer the
// whole way, and the body never enters the band.
LW_TEST(HeatRate_TargetBelowEdge_AllRecovery)
{
    const ThermalParams params;
    ThermalInput in;
    in.ambient_temp = -30.0f;
    LW_CHECK_NEAR(OneTickFraction(-80.0f, -30.0f, params), params.taxa_aquecer, 1e-4);
    LW_CHECK_EQ(TicksToReach(in, params, -80.0f, -25.0f), -1);
}

// A target below the fainting threshold never faints, however long it runs:
// the rate decides WHEN, never WHETHER. The dressed save outfit and the naked
// body at the middle level's forge are both below 90.
LW_TEST(HeatRate_TargetBelowNinety_NeverFaints)
{
    const ThermalParams params;
    LW_CHECK_EQ(TicksToReach(Forge(Difficulty::Intermediario, 15.30f, 0.170f, 8.50f), params, 0.0f, 90.0f), -1);
    LW_CHECK_EQ(TicksToReach(Forge(Difficulty::Intermediario, 0.0f, 0.0f, 0.0f), params, 0.0f, 90.0f), -1);

    // And where the body settles did not move: same target as the old rate.
    ThermalInput hide = ForgeHide(Difficulty::Intermediario);
    hide.delta_seconds = 3.0f * 100000.0f;
    LW_CHECK_NEAR(Tick(hide, params).body_temp, Tick(hide, OldModel()).body_temp, 0.001);
}

// A zero heat rate holds the body wherever it enters the band - degenerate,
// but finite and without overshoot.
LW_TEST(HeatRate_Degenerate_ZeroRateHoldsAtTheEdge)
{
    ThermalParams params;
    params.taxa_calor = 0.0f;
    ThermalInput in;
    in.ambient_temp = 60.0f;
    in.prev_body_temp = -60.0f;
    in.delta_seconds = params.tique_segundos * 1000.0f;
    const float body = Tick(in, params).body_temp;
    LW_CHECK(std::isfinite(body));
    LW_CHECK_NEAR(body, -25.0f, 0.001);
}
