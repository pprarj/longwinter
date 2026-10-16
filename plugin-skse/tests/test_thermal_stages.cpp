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

// D134: frio e calor tem regimes separados. Morte so letal com ColdRegime::Letal (Realista).
LW_TEST(IsLethalStage_ColdAndHeat_RegimesAreIndependent)
{
    // Cada eixo so mata o seu extremo: frio->Morte, calor->Desmaio.
    for (const ColdRegime cold : { ColdRegime::Ignorado, ColdRegime::Letal }) {
        for (const HeatRegime heat : { HeatRegime::Ignorado, HeatRegime::SoDesmaio, HeatRegime::Letal }) {
            LW_CHECK(!IsLethalStage(Stage::Exaustao, heat, cold));
            LW_CHECK(!IsLethalStage(Stage::Hipotermia, heat, cold));
            LW_CHECK(!IsLethalStage(Stage::Superaquecido, heat, cold));
            LW_CHECK(!IsLethalStage(Stage::Congelando, heat, cold));
        }
    }
    for (const HeatRegime heat : { HeatRegime::Ignorado, HeatRegime::SoDesmaio, HeatRegime::Letal }) {
        LW_CHECK(!IsLethalStage(Stage::Morte, heat, ColdRegime::Ignorado));
        LW_CHECK(IsLethalStage(Stage::Morte, heat, ColdRegime::Letal));
    }
    for (const ColdRegime cold : { ColdRegime::Ignorado, ColdRegime::Letal }) {
        LW_CHECK(!IsLethalStage(Stage::Desmaio, HeatRegime::Ignorado, cold));
        LW_CHECK(!IsLethalStage(Stage::Desmaio, HeatRegime::SoDesmaio, cold));
        LW_CHECK(IsLethalStage(Stage::Desmaio, HeatRegime::Letal, cold));
    }
}

// D126: relief moves the body before the core runs; the caller keeps the
// stage from before it and the change is judged against that.
LW_TEST(ReconcileStageAcrossRelief_RelieveCrossesBorder_ReportsChange)
{
    ThermalOutput out;
    out.stage = Stage::ComFrio;
    out.stage_changed = false; // the core saw ComFrio -> ComFrio
    out.stage_direction = StageDirection::Nenhuma;
    ReconcileStageAcrossRelief(out, Stage::Congelando);
    LW_CHECK(out.stage_changed);
    LW_CHECK(out.stage_direction == StageDirection::Aquecendo);
}

LW_TEST(ReconcileStageAcrossRelief_SameStage_ClearsChange)
{
    // Relief up one stage and the core back down to where it began: nothing
    // to announce.
    ThermalOutput out;
    out.stage = Stage::Congelando;
    out.stage_changed = true;
    out.stage_direction = StageDirection::Esfriando;
    ReconcileStageAcrossRelief(out, Stage::Congelando);
    LW_CHECK(!out.stage_changed);
    LW_CHECK(out.stage_direction == StageDirection::Nenhuma);
}

LW_TEST(ReconcileStageAcrossRelief_NoRelief_KeepsCoreAnswer)
{
    ThermalOutput out;
    out.stage = Stage::Congelando;
    out.stage_changed = true;
    out.stage_direction = StageDirection::Esfriando;
    ReconcileStageAcrossRelief(out, Stage::ComFrio);
    LW_CHECK(out.stage_changed);
    LW_CHECK(out.stage_direction == StageDirection::Esfriando);
}
