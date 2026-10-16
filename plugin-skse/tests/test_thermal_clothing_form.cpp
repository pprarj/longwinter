// test_thermal_clothing_form.cpp
// What clothing does to the target. In the cold it wins back at most what
// the cold took; in the heat it traps the heat; with nothing to fight it
// does nothing - whatever its insulation. The last one is the property that
// keeps a warm coat from cooking the player in a comfortable room, and it
// has to hold by arithmetic, not by the size of some number.

#include "TestFramework.h"

#include "Engine/Thermal/DifficultyTable.h"
#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"

#include <cmath>
#include <limits>

using namespace Longwinter::Engine::Thermal;

namespace
{
    constexpr Difficulty kLevels[] = { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista };

    ThermalOutput Settle(ThermalInput input)
    {
        input.delta_seconds = 3.0f * 100000.0f; // the target, without waiting
        return Tick(input, ThermalParams{});
    }

    // An inhabited interior far from any fire: the place is 0 and there is
    // no wind. The three hearths of a tavern hall, when asked for, are the
    // ones measured in game at 4-8 m (one large, two medium).
    ThermalInput InhabitedInterior(float insulation, Difficulty level, bool near_hearth)
    {
        ThermalInput input;
        input.ambient_temp = 0.0f;
        input.clothing_insulation = insulation;
        input.difficulty = level;
        if (near_hearth) {
            input.heat_sources = { { 60.0f, 4.0f }, { 40.0f, 8.1f }, { 40.0f, 6.9f } };
        }
        return input;
    }
}

// The closed case. env = 0, and no insulation value - none, a fur set, or
// an absurd modded one - moves the target a hundredth, on any level.
LW_TEST(ClothingForm_ZeroEnv_AnyInsulationDoesNothing)
{
    const ThermalParams params;
    for (const float insulation : { 0.0f, 22.1f, 64.0f, 1000.0f, 1.0e6f }) {
        LW_CHECK_EQ(ClothedTarget(0.0f, insulation, params), 0.0f);
        for (const auto level : kLevels) {
            const auto out = Settle(InhabitedInterior(insulation, level, false));
            LW_CHECK_NEAR(out.body_temp, 0.0, 1e-4);
            LW_CHECK(out.stage == Stage::Morno);
        }
    }
    // Activity still counts: it is the body's own heat, not the clothing's.
    ThermalInput walking = InhabitedInterior(1.0e6f, Difficulty::Intermediario, false);
    walking.activity = 5.0f;
    LW_CHECK_NEAR(Settle(walking).body_temp, 5.0, 1e-4);
}

// The measured case that opened this: dressed in the fur set (64) in an
// inhabited interior far from the fire, a Nord ended at 67 `Superaquecido`
// on all three levels. Now dressed and naked both sit in `Morno`, and the
// only warmth left is the race's own.
LW_TEST(ClothingForm_InhabitedInterior_DressedStaysComfortable)
{
    for (const auto level : kLevels) {
        ThermalInput naked = InhabitedInterior(0.0f, level, false);
        naked.race = PlayableRace::Nord;
        ThermalInput dressed = naked;
        dressed.clothing_insulation = 64.0f;
        const auto a = Settle(naked);
        const auto b = Settle(dressed);
        LW_CHECK(a.stage == Stage::Morno);
        LW_CHECK(b.stage == Stage::Morno);
        LW_CHECK(b.body_temp < 10.0f);
        LW_CHECK(b.body_temp >= a.body_temp);
    }
}

// Cold branch: the clothing never lifts the target above zero, never below
// what the world alone gives, and below the cap it is the plain sum;
// above the cap the D129 ceiling keeps 12% of the cold (teto 0.88).
LW_TEST(ClothingForm_Cold_WinsBackAtMostTheDeficit)
{
    ThermalParams params; params.isolamento_teto = 0.88f;
    for (const float env : { -200.0f, -143.55f, -64.0f, -30.0f, -0.5f }) {
        for (const float insulation : { 0.0f, 10.0f, 64.0f, 500.0f }) {
            const float target = ClothedTarget(env, insulation, params);
            const float cap = -env * params.isolamento_teto;
            const float blocked = std::min(insulation, cap);
            LW_CHECK(target <= 0.0f);
            LW_CHECK(target >= env);
            LW_CHECK_NEAR(target, env + blocked, 1e-4);
            if (insulation <= cap) {
                LW_CHECK_NEAR(target, env + insulation, 1e-4);
            } else {
                LW_CHECK_NEAR(target, env + cap, 1e-4);
                LW_CHECK(target < 0.0f);
            }
        }
    }
}

// No step between the branches: approaching 0 from the cold side the target
// goes to 0, which is what the heat branch gives at 0 - dressed or naked.
LW_TEST(ClothingForm_ContinuousAtZero)
{
    const ThermalParams params;
    for (const float insulation : { 0.0f, 64.0f, 1.0e6f }) {
        const float at_zero = ClothedTarget(0.0f, insulation, params);
        LW_CHECK_EQ(at_zero, 0.0f);
        for (const float eps : { 1.0f, 1.0e-2f, 1.0e-4f }) {
            LW_CHECK(std::abs(ClothedTarget(-eps, insulation, params) - at_zero) <= eps);
            LW_CHECK(std::abs(ClothedTarget(eps, insulation, params) - at_zero) <= eps * (1.0f + params.calor_retido_maximo));
        }
    }
}

// Heat branch: the dressed player feels the heat MORE than the naked one,
// more with more insulation, and never without bound.
LW_TEST(ClothingForm_Heat_DressedFeelsMoreAndSaturates)
{
    const ThermalParams params;
    LW_CHECK_EQ(HeatRetention(0.0f, params), 0.0f);
    float last = 0.0f;
    for (const float insulation : { 1.0f, 10.0f, 22.1f, 64.0f, 200.0f, 1.0e6f }) {
        const float retention = HeatRetention(insulation, params);
        LW_CHECK(retention > last);
        LW_CHECK(retention < params.calor_retido_maximo);
        last = retention;
    }
    LW_CHECK_NEAR(HeatRetention(params.calor_retido_meia, params), params.calor_retido_maximo * 0.5, 1e-6);

    const float env = 30.0f;
    LW_CHECK_EQ(ClothedTarget(env, 0.0f, params), env);
    LW_CHECK(ClothedTarget(env, 64.0f, params) > ClothedTarget(env, 22.1f, params));
    LW_CHECK(ClothedTarget(env, 22.1f, params) > env);
    LW_CHECK(ClothedTarget(env, 1.0e6f, params) <= env * (1.0f + params.calor_retido_maximo));
}

// Garbage in the retention parameters or the insulation degrades to "the
// clothing traps nothing", never to NaN or to a sign flip.
LW_TEST(ClothingForm_Heat_Degenerate)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    ThermalParams params;
    LW_CHECK_EQ(HeatRetention(nan, params), 0.0f);
    LW_CHECK_EQ(HeatRetention(-5.0f, params), 0.0f);
    LW_CHECK(std::isfinite(ClothedTarget(30.0f, inf, params)));
    LW_CHECK(std::isfinite(ClothedTarget(nan, 64.0f, params)));

    params.calor_retido_maximo = -1.0f;
    LW_CHECK_EQ(HeatRetention(64.0f, params), 0.0f);
    params.calor_retido_maximo = nan;
    LW_CHECK_EQ(HeatRetention(64.0f, params), 0.0f);

    params.calor_retido_maximo = 0.5f;
    params.calor_retido_meia = 0.0f;
    LW_CHECK_EQ(HeatRetention(64.0f, params), 0.5f);
    LW_CHECK_EQ(HeatRetention(0.0f, params), 0.0f);
}

// The difficulty reaches the heat received, not only the place. Before,
// the place was all it scaled, and an inhabited interior (place = 0) came
// out identical on the three levels, fire or no fire. Near the hearths the
// three levels now differ, naked and dressed, in the order of severity.
LW_TEST(ClothingForm_Interior_NearHearth_ThreeLevelsDiffer)
{
    const ThermalParams params;
    for (const float insulation : { 0.0f, 64.0f }) {
        float previous = -1.0f;
        for (const auto level : kLevels) {
            const auto input = InhabitedInterior(insulation, level, true);
            const float env = SumHeatSources(input.heat_sources, params)
                * GetDifficultyMultipliers(level).severidade_ambiente;
            const auto out = Settle(input);
            LW_CHECK_NEAR(out.body_temp, std::fmin(100.0f, ClothedTarget(env, insulation, params)), 1e-3);
            LW_CHECK(out.body_temp > previous + 1.0f);
            previous = out.body_temp;
        }
    }
    // The race is part of what the body receives, and the difficulty scales
    // it too: a Nord near nothing is warmer on Realista than on Basico.
    ThermalInput nord = InhabitedInterior(0.0f, Difficulty::Basico, false);
    nord.race = PlayableRace::Nord;
    const float basico = Settle(nord).body_temp;
    nord.difficulty = Difficulty::Realista;
    LW_CHECK_NEAR(basico, 3.0 * 0.6, 1e-3);
    LW_CHECK_NEAR(Settle(nord).body_temp, 3.0 * 1.4, 1e-3);
}
