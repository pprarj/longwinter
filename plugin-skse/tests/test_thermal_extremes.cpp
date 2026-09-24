// test_thermal_extremes.cpp
// Q26/Q27 - os dois extremos: o frio leva a Morte (nos tres niveis); o
// calor leva a Desmaio, e so e letal no Realista.

#include "TestFramework.h"

#include "Engine/Thermal/DifficultyTable.h"
#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"

using namespace Longwinter::Engine::Thermal;

namespace
{
    ThermalOutput RunToExtreme(float ambient_temp, Difficulty difficulty)
    {
        ThermalParams params;
        ThermalInput input;
        input.ambient_temp = ambient_temp;
        input.prev_body_temp = 0.0f;
        input.difficulty = difficulty;
        input.delta_seconds = 3.0f * 500.0f; // tempo de sobra para chegar no extremo
        return Tick(input, params);
    }
}

LW_TEST(Extreme_Cold_ReachesMorte_OnAllThreeDifficulties)
{
    for (const Difficulty difficulty : { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista }) {
        const ThermalOutput out = RunToExtreme(-100.0f, difficulty);
        LW_CHECK(out.stage == Stage::Morte);
    }
}

LW_TEST(Extreme_Heat_ReachesDesmaio_OnAllThreeDifficulties)
{
    for (const Difficulty difficulty : { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista }) {
        const ThermalOutput out = RunToExtreme(100.0f, difficulty);
        LW_CHECK(out.stage == Stage::Desmaio);
    }
}

// Q27: "o frio mata, nos tres niveis" - Morte e sempre letal, qualquer
// dificuldade.
LW_TEST(Extreme_ColdDeath_IsAlwaysLethal)
{
    for (const Difficulty difficulty : { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista }) {
        const bool heat_lethal = GetDifficultyMultipliers(difficulty).calor_letal;
        LW_CHECK(IsLethalStage(Stage::Morte, heat_lethal));
    }
}

// O Desmaio de calor SO e letal no Realista.
LW_TEST(Extreme_HeatFaint_IsLethalOnlyOnRealista)
{
    LW_CHECK(!IsLethalStage(Stage::Desmaio, GetDifficultyMultipliers(Difficulty::Basico).calor_letal));
    LW_CHECK(!IsLethalStage(Stage::Desmaio, GetDifficultyMultipliers(Difficulty::Intermediario).calor_letal));
    LW_CHECK(IsLethalStage(Stage::Desmaio, GetDifficultyMultipliers(Difficulty::Realista).calor_letal));
}
