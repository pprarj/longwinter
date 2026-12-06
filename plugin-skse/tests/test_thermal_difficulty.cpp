// test_thermal_difficulty.cpp
// Q34 - os tres niveis, como multiplicadores da MESMA equacao. Invariante
// exigido pelo documento da Fase 1: "em nenhum ponto da curva o Realista
// pode ser mais brando que o Basico."

#include "TestFramework.h"

#include "Engine/Thermal/DifficultyTable.h"
#include "Engine/Thermal/ThermalModel.h"

#include <cmath>

using namespace Longwinter::Engine::Thermal;

namespace
{
    // Roda N tiques com o mesmo ambiente, realimentando o estado - mais
    // proximo do uso real do que uma unica chamada.
    float SimulateTicks(float ambient_temp, Difficulty difficulty, int ticks)
    {
        ThermalParams params;
        ThermalInput input;
        input.ambient_temp = ambient_temp;
        input.difficulty = difficulty;
        input.prev_body_temp = 0.0f;

        for (int i = 0; i < ticks; ++i) {
            const ThermalOutput out = Tick(input, params);
            input.prev_body_temp = out.body_temp;
        }
        return input.prev_body_temp;
    }
}

LW_TEST(DifficultyMultipliers_TableMatchesDocument)
{
    const DifficultyMultipliers basico = GetDifficultyMultipliers(Difficulty::Basico);
    const DifficultyMultipliers intermediario = GetDifficultyMultipliers(Difficulty::Intermediario);
    const DifficultyMultipliers realista = GetDifficultyMultipliers(Difficulty::Realista);

    LW_CHECK_NEAR(basico.severidade_ambiente, 0.6, 0.0001);
    LW_CHECK_NEAR(basico.inercia, 1.5, 0.0001);
    LW_CHECK_NEAR(basico.dano, 0.5, 0.0001);
    LW_CHECK(basico.calor == HeatRegime::Ignorado);
    LW_CHECK(basico.frio == ColdRegime::Ignorado);

    LW_CHECK_NEAR(intermediario.severidade_ambiente, 1.0, 0.0001);
    LW_CHECK_NEAR(intermediario.inercia, 1.0, 0.0001);
    LW_CHECK_NEAR(intermediario.dano, 1.0, 0.0001);
    LW_CHECK(intermediario.calor == HeatRegime::SoDesmaio);
    LW_CHECK(intermediario.frio == ColdRegime::Ignorado);

    LW_CHECK_NEAR(realista.severidade_ambiente, 1.4, 0.0001);
    LW_CHECK_NEAR(realista.inercia, 0.7, 0.0001);
    LW_CHECK_NEAR(realista.dano, 1.5, 0.0001);
    LW_CHECK(realista.calor == HeatRegime::Letal);
    LW_CHECK(realista.frio == ColdRegime::Letal);
}

// O invariante em si, amostrado num range de temperaturas ambiente (frio
// e calor) e ao longo de varios tiques - nao so um ponto da curva.
LW_TEST(Invariant_RealistaNeverMilderThanBasico_AcrossSampledCurve)
{
    const float ambient_samples[] = { -100.0f, -60.0f, -20.0f, 20.0f, 60.0f, 100.0f };
    const int tick_samples[] = { 1, 5, 20, 50 };

    for (const float ambient : ambient_samples) {
        for (const int ticks : tick_samples) {
            const float basico = SimulateTicks(ambient, Difficulty::Basico, ticks);
            const float intermediario = SimulateTicks(ambient, Difficulty::Intermediario, ticks);
            const float realista = SimulateTicks(ambient, Difficulty::Realista, ticks);

            // "Severidade" e distancia ao conforto (0) - Realista tem que
            // se afastar do conforto pelo menos tanto quanto os outros
            // dois, na mesma direcao do ambiente.
            const float dist_basico = std::fabs(basico);
            const float dist_intermediario = std::fabs(intermediario);
            const float dist_realista = std::fabs(realista);

            LW_CHECK(dist_realista >= dist_intermediario - 0.0001f);
            LW_CHECK(dist_intermediario >= dist_basico - 0.0001f);
        }
    }
}
