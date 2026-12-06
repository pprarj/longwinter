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

// Efeito 2: molhado agrava o ALVO frio, antes da inercia (D013). Isolado
// do efeito 1 zerando o isolamento da roupa, para que a unica diferenca
// entre os dois casos seja o multiplicador sobre o alvo.
LW_TEST(Wetness_AgravatesColdTarget_BeforeInertia)
{
    ThermalParams params;

    ThermalInput dry;
    dry.ambient_temp = -60.0f;
    dry.prev_body_temp = -10.0f;
    dry.clothing_insulation = 0.0f;
    dry.wetness = 0.0f;

    ThermalInput soaked = dry;
    soaked.wetness = 1.0f;

    const ThermalOutput out_dry = Tick(dry, params);
    const ThermalOutput out_soaked = Tick(soaked, params);

    LW_CHECK(out_soaked.body_temp < out_dry.body_temp);

    // Um tique de duracao nominal: fracao = taxa (ou *3 agua_gelida, *6 frigid).
    const float taxa = params.taxa_esfriar;
    const float alvo_seco = dry.prev_body_temp + (out_dry.body_temp - dry.prev_body_temp) / taxa;
    const float alvo_molhado = alvo_seco * (1.0f + 1.0f * params.agravo_molhado);
    const bool esfriando = alvo_molhado < dry.prev_body_temp;
    const bool agua_gelida = soaked.wetness >= 0.50f && alvo_molhado < -35.0f && esfriando;
    const bool frigid_swim = soaked.is_swimming && soaked.wetness >= 0.90f && soaked.ambient_temp < -15.0f && esfriando;
    const bool frigid_margin = !soaked.is_swimming && soaked.wetness >= 0.90f && soaked.ambient_temp < -15.0f && esfriando && alvo_molhado < -35.0f;
    const bool frigid = frigid_swim || frigid_margin;
    const float taxa_soaked = frigid ? taxa * 6.0f : (agua_gelida ? taxa * 3.0f : taxa);
    const float expected_soaked = dry.prev_body_temp + (alvo_molhado - dry.prev_body_temp) * taxa_soaked;
    LW_CHECK_NEAR(out_soaked.body_temp, expected_soaked, 0.01);
}

// Roda n tiques nominais realimentando o estado, como a Fase 2 faz.
static ThermalOutput RunTicks(ThermalInput input, const ThermalParams& params, int n)
{
    ThermalOutput out{};
    for (int i = 0; i < n; ++i) {
        out = Tick(input, params);
        input.prev_body_temp = out.body_temp;
        input.prev_exposure_debt = out.exposure_debt;
        input.prev_frostbite_marker = out.frostbite_marker;
    }
    return out;
}

// MUITOS TIQUES - um tique so nao distingue convergencia de divergencia.
// O defeito da D013: encharcado com alvo em conforto, o agravo aplicado ao
// acumulador empurrava o corpo de -5 a -100 em 12 tiques. O certo e o corpo
// subir para o alvo e ficar la.
LW_TEST(Wetness_ManyTicks_SoakedInComfort_ConvergesToTarget)
{
    ThermalParams params;

    ThermalInput input;
    input.ambient_temp = 0.0f;
    input.prev_body_temp = -5.0f;
    input.clothing_insulation = 0.0f;
    input.wetness = 1.0f;

    ThermalOutput out = RunTicks(input, params, 12);
    LW_CHECK(out.body_temp > -5.0f); // o regresso do defeito: aqui ele estava em -100

    out = RunTicks(input, params, 600);
    LW_CHECK_NEAR(out.body_temp, 0.0f, 0.05);
}

// Encharcado no frio: o corpo ESTABILIZA em alvo * (1 + w * Agravo) - cerca
// de um terco pior que seco, e nao mais que isso.
LW_TEST(Wetness_ManyTicks_SoakedInCold_StabilizesAtAgravatedTarget)
{
    ThermalParams params;

    ThermalInput dry;
    dry.ambient_temp = -40.0f;
    dry.prev_body_temp = 0.0f;
    dry.clothing_insulation = 0.0f;
    dry.wetness = 0.0f;

    ThermalInput soaked = dry;
    soaked.wetness = 1.0f;

    const ThermalOutput settled_dry = RunTicks(dry, params, 3000);
    const ThermalOutput settled_soaked = RunTicks(soaked, params, 3000);

    LW_CHECK(settled_dry.body_temp < -1.0f);
    LW_CHECK_NEAR(settled_soaked.body_temp,
        settled_dry.body_temp * (1.0f + params.agravo_molhado), 0.1);

    // E fica: mais mil tiques nao mudam o valor estabilizado.
    ThermalInput again = soaked;
    again.prev_body_temp = settled_soaked.body_temp;
    const ThermalOutput later = RunTicks(again, params, 1000);
    LW_CHECK_NEAR(later.body_temp, settled_soaked.body_temp, 0.01);
}

// Qualquer w em [0,1], alvo positivo ou negativo: nenhum tique leva o corpo
// para alem do alvo, nem para longe dele. Varredura, nao amostra.
LW_TEST(Wetness_ManyTicks_NeverOvershootsTarget_AnyWetness)
{
    ThermalParams params;

    for (int wi = 0; wi <= 10; ++wi) {
        for (float ambient : { -60.0f, -20.0f, 0.0f, 20.0f }) {
            ThermalInput input;
            input.ambient_temp = ambient;
            input.prev_body_temp = -5.0f;
            input.wetness = static_cast<float>(wi) / 10.0f;

            // alvo efetivo: o valor para onde um delta enorme leva o corpo
            ThermalInput probe = input;
            probe.delta_seconds = 1.0e6f;
            const float alvo = Tick(probe, params).body_temp;

            float prev = input.prev_body_temp;
            for (int i = 0; i < 500; ++i) {
                const ThermalOutput out = Tick(input, params);
                // monotono em direcao ao alvo, sem passar dele
                if (prev <= alvo) {
                    LW_CHECK(out.body_temp >= prev - 1.0e-4f);
                    LW_CHECK(out.body_temp <= alvo + 1.0e-4f);
                } else {
                    LW_CHECK(out.body_temp <= prev + 1.0e-4f);
                    LW_CHECK(out.body_temp >= alvo - 1.0e-4f);
                }
                prev = out.body_temp;
                input.prev_body_temp = out.body_temp;
            }
        }
    }
}

// "Morde so no lado frio": no calor (T_corpo positivo), estar molhado nao
// agrava nada pela formula de agravo - so o efeito 1 (isolamento) pode
// diferenciar, e no calor isolamento so atrapalha ainda mais (N-2), na
// MESMA direcao para os dois casos. Isolando com insulacao zero, os dois
// tem que dar o MESMO resultado.
LW_TEST(Wetness_DoesNotAgravateHeat_WhenNoInsulationInvolved)
{
    ThermalParams params;
    params.molhado_resfria_calor = 0.0f; // D336 cools the warm side on purpose; this checks the aggravation alone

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
