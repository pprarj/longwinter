// test_thermal_degenerate.cpp
// "O nucleo nao pode travar nem produzir NaN; ele degrada para o valor
// neutro" - entrada zerada, entrada absurda nos dois extremos, dado
// ausente/invalido (NaN/Inf).

#include "TestFramework.h"

#include "Engine/Thermal/ThermalModel.h"

#include <cmath>
#include <limits>

using namespace Longwinter::Engine::Thermal;

namespace
{
    bool AllFinite(const ThermalOutput& out)
    {
        return std::isfinite(out.body_temp)
            && std::isfinite(out.exposure_debt)
            && std::isfinite(out.volume_penalty.movimento)
            && std::isfinite(out.volume_penalty.velocidade_ataque_corpo_a_corpo)
            && std::isfinite(out.volume_penalty.tempo_de_puxar_arco);
    }
}

LW_TEST(Degenerate_ZeroedInput_ProducesFiniteNeutralOutput)
{
    ThermalParams params;
    ThermalInput input; // tudo default-construido, zerado

    const ThermalOutput out = Tick(input, params);

    LW_CHECK(AllFinite(out));
    LW_CHECK_NEAR(out.body_temp, 0.0f, 0.0001);
    LW_CHECK_EQ(out.exposure_debt, 0.0f);
    LW_CHECK(!out.frostbite_marker);
}

LW_TEST(Degenerate_ExtremeCold_NeverExceedsScale)
{
    ThermalParams params;
    ThermalInput input;
    input.ambient_temp = -1.0e9f;
    input.wind_raw = -1.0e9f;
    input.prev_body_temp = 0.0f;
    input.delta_seconds = 1.0e6f;

    const ThermalOutput out = Tick(input, params);

    LW_CHECK(AllFinite(out));
    LW_CHECK(out.body_temp >= -100.0f);
    LW_CHECK(out.body_temp <= 100.0f);
    LW_CHECK(out.stage == Stage::Morte);
}

LW_TEST(Degenerate_ExtremeHeat_NeverExceedsScale)
{
    ThermalParams params;
    ThermalInput input;
    input.ambient_temp = 1.0e9f;
    input.clothing_insulation = 1.0e9f;
    input.activity = 1.0e9f;
    input.prev_body_temp = 0.0f;
    input.delta_seconds = 1.0e6f;

    const ThermalOutput out = Tick(input, params);

    LW_CHECK(AllFinite(out));
    LW_CHECK(out.body_temp >= -100.0f);
    LW_CHECK(out.body_temp <= 100.0f);
    LW_CHECK(out.stage == Stage::Desmaio);
}

// Dado ausente/invalido: NaN e Inf em varios campos, de uma vez.
LW_TEST(Degenerate_NaNAndInfInputs_NeverProduceNaNOutput)
{
    ThermalParams params;
    ThermalInput input;

    const float nan_v = std::numeric_limits<float>::quiet_NaN();
    const float inf_v = std::numeric_limits<float>::infinity();

    input.ambient_temp = nan_v;
    input.wind_raw = inf_v;
    input.clothing_insulation = nan_v;
    input.clothing_sealing = nan_v;
    input.wetness = inf_v;
    input.hot_food_bonus = nan_v;
    input.activity = -inf_v;
    input.prev_body_temp = nan_v;
    input.prev_exposure_debt = nan_v;
    input.delta_seconds = nan_v;

    ThermalHeatSource garbage_source;
    garbage_source.output = nan_v;
    garbage_source.distance = -inf_v;
    input.heat_sources.push_back(garbage_source);

    const ThermalOutput out = Tick(input, params);

    LW_CHECK(AllFinite(out));
}

LW_TEST(Degenerate_NegativeDeltaSeconds_DoesNotProduceNaNOrCrash)
{
    ThermalParams params;
    ThermalInput input;
    input.ambient_temp = -80.0f;
    input.prev_body_temp = 0.0f;
    input.delta_seconds = -5.0f; // dado absurdo: tempo negativo

    const ThermalOutput out = Tick(input, params);

    LW_CHECK(AllFinite(out));
}
