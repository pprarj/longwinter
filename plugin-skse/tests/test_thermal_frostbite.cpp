// test_thermal_frostbite.cpp
// Q29 - o congelamento terminal: entrar em Hipotermia acende o marcador,
// e aquecer cura todos os estagios MENOS esse.

#include "TestFramework.h"

#include "Engine/Thermal/ThermalModel.h"

using namespace Longwinter::Engine::Thermal;

LW_TEST(FrostbiteMarker_NotSet_WhileOnlyComFrio)
{
    ThermalParams params;
    ThermalInput input;
    input.prev_body_temp = -30.0f; // ComFrio
    input.ambient_temp = -30.0f;   // mantem no mesmo lugar, nao piora muito

    const ThermalOutput out = Tick(input, params);

    LW_CHECK(out.stage != Stage::Hipotermia);
    LW_CHECK(out.stage != Stage::Morte);
    LW_CHECK(!out.frostbite_marker);
}

LW_TEST(FrostbiteMarker_Sets_OnEnteringHipotermia)
{
    ThermalParams params;
    ThermalInput input;
    input.prev_body_temp = -69.0f; // Congelando, bem perto da fronteira
    input.ambient_temp = -100.0f;
    input.delta_seconds = 3.0f * 5.0f; // avanca o suficiente para cruzar para Hipotermia

    const ThermalOutput out = Tick(input, params);

    LW_CHECK(out.stage == Stage::Hipotermia);
    LW_CHECK(out.frostbite_marker);
}

// O nucleo do proprio requisito: "aquecer cura todos os estagios menos
// esse" - o estagio volta a Fresco, mas o marcador continua aceso.
LW_TEST(FrostbiteMarker_SurvivesWarmingBackToComfort)
{
    ThermalParams params;

    ThermalInput input;
    input.prev_frostbite_marker = true; // ja tinha acendido antes
    input.prev_body_temp = -10.0f;      // ja esta de volta ao Fresco
    input.ambient_temp = -10.0f;        // fica em conforto

    const ThermalOutput out = Tick(input, params);

    LW_CHECK(out.stage == Stage::Fresco);
    LW_CHECK(out.frostbite_marker); // nao curou - so acao externa apaga
}

// Sem marcador previo e sem cruzar Hipotermia, o marcador continua
// desligado - a persistencia nao inventa um marcador do nada.
LW_TEST(FrostbiteMarker_StaysOff_WithoutEverEnteringHipotermia)
{
    ThermalParams params;
    ThermalInput input;
    input.prev_frostbite_marker = false;
    input.prev_body_temp = 0.0f;
    input.ambient_temp = 0.0f;

    const ThermalOutput out = Tick(input, params);

    LW_CHECK(!out.frostbite_marker);
}
