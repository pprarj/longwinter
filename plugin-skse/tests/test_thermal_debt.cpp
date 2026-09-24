// test_thermal_debt.cpp
// Q20 - a divida de exposicao: acumula proporcional ao tempo e ao excesso
// acima de |T_corpo| > 50; nao se paga aquecendo (so multiplica o tempo de
// recuperacao, que e assunto de outra fase); volta a zero devagar, em
// conforto.

#include "TestFramework.h"

#include "Engine/Thermal/ThermalModel.h"

using namespace Longwinter::Engine::Thermal;

LW_TEST(ExposureDebt_Accumulates_AboveThreshold)
{
    ThermalParams params;
    ThermalInput input;
    input.prev_body_temp = -80.0f; // |T_corpo| > 50
    input.ambient_temp = -80.0f;   // mantem no lugar, so para medir o acumulo
    input.prev_exposure_debt = 0.0f;
    input.delta_seconds = 10.0f;

    const ThermalOutput out = Tick(input, params);

    LW_CHECK(out.exposure_debt > 0.0f);
}

LW_TEST(ExposureDebt_DoesNotAccumulate_BelowThreshold)
{
    ThermalParams params;
    ThermalInput input;
    input.prev_body_temp = -30.0f; // |T_corpo| entre 25 e 50 - nem acumula nem decai
    input.ambient_temp = -30.0f;
    input.prev_exposure_debt = 5.0f;
    input.delta_seconds = 10.0f;

    const ThermalOutput out = Tick(input, params);

    LW_CHECK_NEAR(out.exposure_debt, 5.0f, 0.0001);
}

// "Nao se paga aquecendo" - trazer o corpo de volta pra perto do conforto
// NUM SO TIQUE nao zera a divida (ela decai DEVAGAR, nao instantaneamente).
LW_TEST(ExposureDebt_DoesNotClearInstantly_WhenBodyWarmsUp)
{
    ThermalParams params;
    ThermalInput input;
    input.prev_body_temp = -10.0f; // ja em conforto (Fresco)
    input.ambient_temp = -10.0f;
    input.prev_exposure_debt = 5.0f;
    input.delta_seconds = 3.0f; // um tique so, curto

    const ThermalOutput out = Tick(input, params);

    LW_CHECK(out.exposure_debt > 0.0f);      // nao zerou de uma vez
    LW_CHECK(out.exposure_debt < 5.0f);      // mas comecou a decair
}

// Decaindo o suficiente, a divida chega a zero e para ali - nunca fica
// negativa.
LW_TEST(ExposureDebt_DecaysToZero_AndStops_NeverNegative)
{
    ThermalParams params;
    ThermalInput input;
    input.prev_body_temp = 0.0f;
    input.ambient_temp = 0.0f;
    input.prev_exposure_debt = 0.001f; // divida minuscula
    input.delta_seconds = 3600.0f;     // tempo de sobra para zerar

    const ThermalOutput out = Tick(input, params);

    LW_CHECK_EQ(out.exposure_debt, 0.0f);
}
