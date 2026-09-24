// test_thermal_wetness.cpp
// Q25/N-3 - a umidade e MULTIPLICADOR, nao parcela, e morde so no lado
// frio; e entra DUAS vezes, de propositos diferentes: comendo o
// isolamento (passo 2) e agravando o frio (depois da inercia). Nao
// unifique as duas - sao efeitos distintos que leem o mesmo numero.

#include "TestFramework.h"

#include "Engine/Thermal/ThermalModel.h"

using namespace Longwinter::Engine::Thermal;

// Efeito 1: molhado come o isolamento da roupa (N-3).
LW_TEST(Wetness_EatsClothingInsulation_InCold)
{
    ThermalParams params;

    ThermalInput dry;
    dry.ambient_temp = -60.0f;
    dry.prev_body_temp = 0.0f;
    dry.clothing_insulation = 40.0f;
    dry.wetness = 0.0f;

    ThermalInput soaked = dry;
    soaked.wetness = 1.0f; // encharcada - perde metade do isolamento (PerdaPorMolhado)

    const ThermalOutput out_dry = Tick(dry, params);
    const ThermalOutput out_soaked = Tick(soaked, params);

    // Roupa molhada isola menos -> o corpo fica mais frio que com a roupa seca.
    LW_CHECK(out_soaked.body_temp < out_dry.body_temp);
}

// Efeito 2: molhado agrava o frio DEPOIS da inercia - so quando T_corpo
// ja esta negativo. Isolado do efeito 1 zerando o isolamento da roupa,
// para que a unica diferenca entre os dois casos seja o multiplicador do
// passo final.
LW_TEST(Wetness_AgravatesCold_OnlyWhenBodyTempIsNegative)
{
    ThermalParams params;

    ThermalInput dry;
    dry.ambient_temp = -60.0f;
    dry.prev_body_temp = -10.0f; // ja negativo
    dry.clothing_insulation = 0.0f;
    dry.wetness = 0.0f;

    ThermalInput soaked = dry;
    soaked.wetness = 1.0f;

    const ThermalOutput out_dry = Tick(dry, params);
    const ThermalOutput out_soaked = Tick(soaked, params);

    LW_CHECK(out_soaked.body_temp < out_dry.body_temp);

    const float expected_soaked = out_dry.body_temp * (1.0f + 1.0f * params.agravo_molhado);
    LW_CHECK_NEAR(out_soaked.body_temp, expected_soaked, 0.01);
}

// "Morde so no lado frio": no calor (T_corpo positivo), estar molhado nao
// agrava nada pela formula de agravo - so o efeito 1 (isolamento) pode
// diferenciar, e no calor isolamento so atrapalha ainda mais (N-2), na
// MESMA direcao para os dois casos. Isolando com insulacao zero, os dois
// tem que dar o MESMO resultado.
LW_TEST(Wetness_DoesNotAgravateHeat_WhenNoInsulationInvolved)
{
    ThermalParams params;

    ThermalInput dry;
    dry.ambient_temp = 60.0f;
    dry.prev_body_temp = 10.0f; // ja positivo (Morno)
    dry.clothing_insulation = 0.0f;
    dry.wetness = 0.0f;

    ThermalInput soaked = dry;
    soaked.wetness = 1.0f;

    const ThermalOutput out_dry = Tick(dry, params);
    const ThermalOutput out_soaked = Tick(soaked, params);

    LW_CHECK_NEAR(out_dry.body_temp, out_soaked.body_temp, 0.0001);
}
