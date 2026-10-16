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

    // D014: a inercia converge para o ALVO, sem ultrapassar. Para o fim da
    // escala ser alcancavel no Basico (severidade 0.6), o ambiente tem que
    // ser extremo de verdade: alvo = ambiente * 0.6 <= -90 pede ambiente
    // <= -150. Ate a D014 estes testes usavam +-100 e so passavam porque a
    // forma linear ULTRAPASSAVA o alvo - o que se media era o defeito.
    constexpr float kExtremeAmbient = 200.0f;
}

LW_TEST(Extreme_Cold_ReachesMorte_OnAllThreeDifficulties)
{
    for (const Difficulty difficulty : { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista }) {
        const ThermalOutput out = RunToExtreme(-kExtremeAmbient, difficulty);
        LW_CHECK(out.stage == Stage::Morte);
    }
}

LW_TEST(Extreme_Heat_ReachesDesmaio_OnAllThreeDifficulties)
{
    for (const Difficulty difficulty : { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista }) {
        const ThermalOutput out = RunToExtreme(kExtremeAmbient, difficulty);
        LW_CHECK(out.stage == Stage::Desmaio);
    }
}

// D134: Morte SO e letal no Realista (ColdRegime::Letal); nos outros nao.
LW_TEST(Extreme_ColdDeath_IsLethalOnlyOnRealista)
{
    for (const Difficulty d : { Difficulty::Basico, Difficulty::Intermediario }) {
        const auto m = GetDifficultyMultipliers(d);
        LW_CHECK(!IsLethalStage(Stage::Morte, m.calor, m.frio));
    }
    {
        const auto m = GetDifficultyMultipliers(Difficulty::Realista);
        LW_CHECK(IsLethalStage(Stage::Morte, m.calor, m.frio));
    }
}

// O Desmaio de calor SO e letal no Realista.
LW_TEST(Extreme_HeatFaint_IsLethalOnlyOnRealista)
{
    for (const Difficulty d : { Difficulty::Basico, Difficulty::Intermediario }) {
        const auto m = GetDifficultyMultipliers(d);
        LW_CHECK(!IsLethalStage(Stage::Desmaio, m.calor, m.frio));
    }
    {
        const auto m = GetDifficultyMultipliers(Difficulty::Realista);
        LW_CHECK(IsLethalStage(Stage::Desmaio, m.calor, m.frio));
    }
}
