// test_thermal_volume.cpp
// N-2 (a curva vira no calor) e Q31/Q33 (penalidade de volume, tres eixos,
// nunca pericia).

#include "TestFramework.h"

#include "Engine/Thermal/ThermalModel.h"

using namespace Longwinter::Engine::Thermal;

// Q31/Q33: abaixo do limiar, penalidade zero nos tres eixos.
LW_TEST(VolumePenalty_BelowThreshold_IsZero)
{
    ThermalParams params;
    const VolumePenalty penalty = ComputeVolumePenalty(params.volume_limiar - 1.0f, params);

    LW_CHECK_EQ(penalty.movimento, 0.0f);
    LW_CHECK_EQ(penalty.velocidade_ataque_corpo_a_corpo, 0.0f);
    LW_CHECK_EQ(penalty.tempo_de_puxar_arco, 0.0f);
}

// Acima do limiar, a penalidade cresce e e IDENTICA nos tres eixos (o
// documento da Fase 1 nao da peso diferente por eixo - ver o registro de decisoes).
LW_TEST(VolumePenalty_AboveThreshold_IsPositive_AndEqualAcrossAxes)
{
    ThermalParams params;
    const VolumePenalty penalty = ComputeVolumePenalty(params.volume_limiar + 100.0f, params);

    LW_CHECK(penalty.movimento > 0.0f);
    LW_CHECK_EQ(penalty.movimento, penalty.velocidade_ataque_corpo_a_corpo);
    LW_CHECK_EQ(penalty.movimento, penalty.tempo_de_puxar_arco);

    const float expected = 100.0f * params.volume_fator;
    LW_CHECK_NEAR(penalty.movimento, expected, 0.0001);
}

// N-2: "a curva vira sozinha, sem caso especial." No calor, mais
// isolamento PIORA o corpo (empurra mais para longe do conforto) -
// exatamente o oposto do frio.
LW_TEST(Isolation_InHeat_MakesBodyTempWorse_NotBetter)
{
    ThermalParams params;

    ThermalInput light_clothing;
    light_clothing.ambient_temp = 60.0f; // ja quente
    light_clothing.prev_body_temp = 0.0f;
    light_clothing.clothing_insulation = 0.0f;

    ThermalInput heavy_clothing = light_clothing;
    heavy_clothing.clothing_insulation = 50.0f; // roupa grossa, no calor

    const ThermalOutput out_light = Tick(light_clothing, params);
    const ThermalOutput out_heavy = Tick(heavy_clothing, params);

    // Roupa grossa empurra o corpo MAIS para o lado quente, nao menos -
    // se um `if` estivesse subtraindo isolamento no frio e nao fizesse
    // nada no calor, este teste teria out_heavy == out_light.
    LW_CHECK(out_heavy.body_temp > out_light.body_temp);
}

// E no frio, a MESMA soma ajuda, sem nenhum branch extra no codigo -
// e o que prova que e um termo so.
LW_TEST(Isolation_InCold_HelpsBodyTemp)
{
    ThermalParams params;

    ThermalInput no_clothing;
    no_clothing.ambient_temp = -60.0f;
    no_clothing.prev_body_temp = 0.0f;
    no_clothing.clothing_insulation = 0.0f;

    ThermalInput warm_clothing = no_clothing;
    warm_clothing.clothing_insulation = 50.0f;

    const ThermalOutput out_none = Tick(no_clothing, params);
    const ThermalOutput out_warm = Tick(warm_clothing, params);

    LW_CHECK(out_warm.body_temp > out_none.body_temp);
}
