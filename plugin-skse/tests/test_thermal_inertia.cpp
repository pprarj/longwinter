// test_thermal_inertia.cpp
// Q28 - a inercia termica, nos DOIS sentidos e assimetrica entre eles.
// "Sem este teste, a inercia pode nao existir e ninguem nota" (entregavel 2).

#include "TestFramework.h"

#include "Engine/Thermal/ThermalModel.h"

using namespace Longwinter::Engine::Thermal;

// A MESMA entrada, aplicada a dois estados anteriores diferentes, produz
// saidas diferentes - se nao produzisse, nao haveria inercia nenhuma, so
// leitura instantanea do alvo.
LW_TEST(Tick_SameInput_DifferentPrevState_ProducesDifferentOutput)
{
    ThermalParams params;

    ThermalInput a;
    a.ambient_temp = -80.0f;
    a.prev_body_temp = 0.0f;

    ThermalInput b = a;
    b.prev_body_temp = -50.0f;

    const ThermalOutput out_a = Tick(a, params);
    const ThermalOutput out_b = Tick(b, params);

    LW_CHECK(out_a.body_temp != out_b.body_temp);
}

// Duas taxas, porque a inercia nao e simetrica: esquenta-se mais rapido
// do que se congela. Mesma distancia ao alvo (40), um esfriando e outro
// se recuperando do frio - o deslocamento do aquecimento tem que ser maior.
// Both stay below the comfort band: from the band up, warming is heating
// past comfort and runs at taxa_calor (test_thermal_heat_rate.cpp).
LW_TEST(Tick_WarmingIsFasterThanCooling_SameMagnitudeTarget)
{
    ThermalParams params;

    ThermalInput cooling;
    cooling.ambient_temp = -70.0f;
    cooling.prev_body_temp = -30.0f;

    ThermalInput warming;
    warming.ambient_temp = -30.0f;
    warming.prev_body_temp = -70.0f;

    const ThermalOutput out_cooling = Tick(cooling, params);
    const ThermalOutput out_warming = Tick(warming, params);

    const float cooling_delta = std::fabs(out_cooling.body_temp - cooling.prev_body_temp);
    const float warming_delta = std::fabs(out_warming.body_temp - warming.prev_body_temp);

    LW_CHECK(warming_delta > cooling_delta);

    // E a proporcao bate com TaxaAquecer/TaxaEsfriar, exatamente - nao so
    // "maior", mas na proporcao certa (dentro de folga de ponto flutuante).
    const float expected_ratio = params.taxa_aquecer / params.taxa_esfriar;
    const float actual_ratio = warming_delta / cooling_delta;
    LW_CHECK_NEAR(actual_ratio, expected_ratio, 0.001);
}

// O corpo nao salta para o alvo: um unico tique curto nao deve zerar a
// distancia ate T_alvo.
LW_TEST(Tick_DoesNotJumpToTarget_SingleShortTick)
{
    ThermalParams params;

    ThermalInput input;
    input.ambient_temp = -80.0f;
    input.prev_body_temp = 0.0f;
    input.delta_seconds = params.tique_segundos;

    const ThermalOutput out = Tick(input, params);

    LW_CHECK(out.body_temp < 0.0f);   // moveu na direcao certa
    LW_CHECK(out.body_temp > -80.0f); // mas nao chegou no alvo
}

// D014 - a inercia se COMPOE: N tiques nominais e um tique de delta N vezes
// maior chegam ao mesmo lugar. A forma linear antiga falhava isto e, com
// delta grande, fazia o corpo ULTRAPASSAR o alvo.
LW_TEST(Tick_Inertia_ComposesAcrossTickLength)
{
    ThermalParams params;

    ThermalInput input;
    input.ambient_temp = -80.0f;
    input.prev_body_temp = 0.0f;

    ThermalInput stepped = input;
    for (int i = 0; i < 10; ++i) {
        stepped.prev_body_temp = Tick(stepped, params).body_temp;
    }

    ThermalInput single = input;
    single.delta_seconds = params.tique_segundos * 10.0f;
    const float one_long_tick = Tick(single, params).body_temp;

    LW_CHECK_NEAR(one_long_tick, stepped.prev_body_temp, 0.01);
}

// Um delta enorme (engasgo de carga, jogo que volta de alt-tab) leva o corpo
// ATE o alvo, e nao alem dele.
LW_TEST(Tick_Inertia_HugeDelta_LandsOnTarget_NoOvershoot)
{
    ThermalParams params;

    ThermalInput input;
    input.ambient_temp = -30.0f;
    input.prev_body_temp = 0.0f;
    input.delta_seconds = 3.0f * 5000.0f;

    const float at_huge = Tick(input, params).body_temp;
    input.delta_seconds = 3.0f * 50000.0f;
    const float at_huger = Tick(input, params).body_temp;

    LW_CHECK(at_huge < 0.0f);
    LW_CHECK_NEAR(at_huge, at_huger, 0.001); // chegou e parou: e o alvo
    LW_CHECK(at_huge > -100.0f);             // nao foi empurrado ao limite
}
