// test_thermal_stages.cpp
// Q23/Q27 - a maquina de estagios, nos dois sentidos.

#include "TestFramework.h"

#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"

using namespace Longwinter::Engine::Thermal;

LW_TEST(ClassifyStage_FrioBoundaries)
{
    LW_CHECK(ClassifyStage(0.0f) == Stage::Morno); // convencao: zero cai em Morno
    LW_CHECK(ClassifyStage(-1.0f) == Stage::Fresco);
    LW_CHECK(ClassifyStage(-25.0f) == Stage::ComFrio);
    LW_CHECK(ClassifyStage(-49.9f) == Stage::ComFrio);
    LW_CHECK(ClassifyStage(-50.0f) == Stage::Congelando);
    LW_CHECK(ClassifyStage(-69.9f) == Stage::Congelando);
    LW_CHECK(ClassifyStage(-70.0f) == Stage::Hipotermia);
    LW_CHECK(ClassifyStage(-89.9f) == Stage::Hipotermia);
    LW_CHECK(ClassifyStage(-90.0f) == Stage::Morte);
    LW_CHECK(ClassifyStage(-100.0f) == Stage::Morte);
}

LW_TEST(ClassifyStage_CalorBoundaries)
{
    LW_CHECK(ClassifyStage(1.0f) == Stage::Morno);
    LW_CHECK(ClassifyStage(25.0f) == Stage::Quente);
    LW_CHECK(ClassifyStage(49.9f) == Stage::Quente);
    LW_CHECK(ClassifyStage(50.0f) == Stage::Superaquecido);
    LW_CHECK(ClassifyStage(69.9f) == Stage::Superaquecido);
    LW_CHECK(ClassifyStage(70.0f) == Stage::Exaustao);
    LW_CHECK(ClassifyStage(89.9f) == Stage::Exaustao);
    LW_CHECK(ClassifyStage(90.0f) == Stage::Desmaio);
    LW_CHECK(ClassifyStage(100.0f) == Stage::Desmaio);
}

// Q28: "o nucleo devolve o estagio e se ele MUDOU, com a direcao" - lado
// frio, esfriando de Fresco para ComFrio.
LW_TEST(Tick_StageChange_Cooling_ReportsDirection)
{
    ThermalParams params;
    ThermalInput input;
    input.prev_body_temp = -10.0f; // Fresco
    input.ambient_temp = -100.0f;  // puxa forte para o frio
    input.delta_seconds = 3.0f * 200.0f; // avanca o suficiente para cruzar a fronteira

    const ThermalOutput out = Tick(input, params);

    LW_CHECK(out.body_temp < -25.0f);
    LW_CHECK(out.stage_changed);
    LW_CHECK(out.stage_direction == StageDirection::Esfriando);
}

// Mesmo teste, lado quente, aquecendo de Morno para Quente.
LW_TEST(Tick_StageChange_Warming_ReportsDirection)
{
    ThermalParams params;
    ThermalInput input;
    input.prev_body_temp = 10.0f; // Morno
    input.ambient_temp = 100.0f;
    input.delta_seconds = 3.0f * 200.0f;

    const ThermalOutput out = Tick(input, params);

    LW_CHECK(out.body_temp > 25.0f);
    LW_CHECK(out.stage_changed);
    LW_CHECK(out.stage_direction == StageDirection::Aquecendo);
}

// Sem cruzar fronteira nenhuma: nao muda.
LW_TEST(Tick_NoStageChange_WhenWithinSameBand)
{
    ThermalParams params;
    ThermalInput input;
    input.prev_body_temp = 0.0f;
    input.ambient_temp = 0.0f;
    input.delta_seconds = 3.0f;

    const ThermalOutput out = Tick(input, params);

    LW_CHECK(!out.stage_changed);
    LW_CHECK(out.stage_direction == StageDirection::Nenhuma);
}

// Q27: o frio mata nos tres niveis; o calor so mata no Realista.
LW_TEST(IsLethalStage_ColdAlwaysLethal_HeatOnlyRealista)
{
    for (const HeatRegime heat : { HeatRegime::Ignorado, HeatRegime::SoDesmaio, HeatRegime::Letal }) {
        LW_CHECK(IsLethalStage(Stage::Morte, heat));
        LW_CHECK(!IsLethalStage(Stage::Exaustao, heat));
        LW_CHECK(!IsLethalStage(Stage::Hipotermia, heat));
    }
    LW_CHECK(!IsLethalStage(Stage::Desmaio, HeatRegime::Ignorado));
    LW_CHECK(!IsLethalStage(Stage::Desmaio, HeatRegime::SoDesmaio));
    LW_CHECK(IsLethalStage(Stage::Desmaio, HeatRegime::Letal));
}
