// test_conserto_rodada7.cpp
// Longwinter - conserto da rodada 2026-11-23 (10C), 0.2.41.
//
// The interval after waking (D232) and the cold that no regeneration
// refills (D233), on the three levels. Nobody wakes in water (D234), with
// the case of the round: swimming, A drawn, the rescue roll over the
// chance. The widget places read alone for the live push (D235), and
// every one of a run of edits.

#include "TestFramework.h"

#include "Apply/ConsequenceParams.h"
#include "Apply/Consequences.h"
#include "Apply/Faint.h"
#include "Apply/Thermometer.h"
#include "Engine/Thermal/ThermalOutput.h"
#include "Mapper/Ini.h"
#include "Mapper/IniWriter.h"

#include <string>

using namespace Longwinter::Engine::Thermal;

namespace
{
    namespace A = Longwinter::Apply;
    namespace M = Longwinter::Mapper;

    ThermalOutput StageOf(Stage s, float body)
    {
        ThermalOutput o;
        o.stage = s;
        o.body_temp = body;
        return o;
    }

    // The faint of the round (19:26:45): cold, wet, the settlement 169 m off,
    // the rescue roll 0.670 over a chance of about 0.5, death off.
    A::FaintWorld RoundWorld()
    {
        A::FaintWorld w;
        w.side = A::FaintSide::Frio;
        w.settlement_m = 169.3f;
        w.settlement_destination = true;
        w.wetness = 1.0f;
        return w;
    }

    A::FaintRolls RoundRolls()
    {
        A::FaintRolls r;
        r.rescue = 0.670f;
        r.death = 0.034f;
        return r;
    }
}

LW_TEST(Rodada7_WakeInterval_Default)
{
    const A::ConsequenceParams q;
    LW_CHECK_NEAR(q.resgate_intervalo_apos_acordar_segundos, 60.0f, 1e-6);
    LW_CHECK_NEAR(q.resgate_seco_alcance_m, 150.0f, 1e-6);
}

LW_TEST(Rodada7_WakeInterval_SameOnThreeLevels)
{
    const A::ConsequenceParams q;
    for (const Difficulty level : { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista }) {
        A::ConsequenceState st;
        st.faint_cooldown = q.resgate_intervalo_apos_acordar_segundos; // what the waking holds
        A::ConsequenceInput in;
        in.difficulty = level;
        in.health_fraction = 0.9f;
        in.delta_seconds = 3.0f;
        in.rescue_before_death = true;
        int first = -1;
        for (int tick = 1; tick <= 40 && first < 0; ++tick) {
            if (A::Evaluate(StageOf(Stage::Morte, -95.0f), in, q, st).faint) {
                first = tick;
            }
        }
        // 60 s of 3 s ticks: the faint falls on the 20th, at every level.
        LW_CHECK_EQ(first, 20);
    }
}

LW_TEST(Rodada7_ColdDamage_RegenCutAboveTheFloor)
{
    const A::ConsequenceParams q;
    for (const Difficulty level : { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista }) {
        for (const Stage stage : { Stage::Congelando, Stage::Hipotermia, Stage::Morte }) {
            A::ConsequenceState st;
            st.faint_cooldown = 1000.0f;
            A::ConsequenceInput in;
            in.difficulty = level;
            in.health_fraction = 0.976f; // the plateau of the round
            in.delta_seconds = 3.0f;
            in.rescue_before_death = true;
            const A::Consequences c = A::Evaluate(StageOf(stage, -80.0f), in, q, st);
            if (c.health_damage > 0.0f) {
                LW_CHECK_NEAR(c.health_regen_penalty, 1.0f, 1e-6);
            }
        }
        // Out of the damaging stages the full cut never comes. D256: Cold
        // takes its own share (regen_vida_comfrio), never the whole; with it
        // at zero, nothing is cut.
        A::ConsequenceState st;
        A::ConsequenceInput in;
        in.difficulty = level;
        in.health_fraction = 0.976f;
        in.delta_seconds = 3.0f;
        LW_CHECK(A::Evaluate(StageOf(Stage::ComFrio, -40.0f), in, q, st).health_regen_penalty < 0.5f);
        A::ConsequenceParams none = q;
        none.regen_vida_comfrio = 0.0f;
        LW_CHECK_NEAR(A::Evaluate(StageOf(Stage::ComFrio, -40.0f), in, none, st).health_regen_penalty, 0.0f, 1e-6);
    }
}

LW_TEST(Rodada7_ColdDamage_TheBarFallsAgainstTheRoundRegen)
{
    // The round: 85 points, 2.05 of them back between two 3 s ticks.
    const float regen_per_second = 2.05f / 85.0f / 3.0f;
    const A::ConsequenceParams q;
    for (const Difficulty level : { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista }) {
        A::ConsequenceState st;
        st.faint_cooldown = 100000.0f;
        A::ConsequenceInput in;
        in.difficulty = level;
        in.delta_seconds = 3.0f;
        in.rescue_before_death = true;
        float health = 0.976f;
        int ticks = 0;
        for (; ticks < 400 && health > q.dano_frio_piso_vida + 1e-4f; ++ticks) {
            in.health_fraction = health;
            const A::Consequences c = A::Evaluate(StageOf(Stage::Hipotermia, -80.0f), in, q, st);
            health -= c.health_damage;
            health += regen_per_second * (1.0f - c.health_regen_penalty) * 3.0f;
        }
        LW_CHECK(ticks < 400);
        LW_CHECK_NEAR(health, q.dano_frio_piso_vida, 1e-3);
    }
}

LW_TEST(Rodada7_Water_RoundCaseWakesOnDryGround)
{
    const A::ConsequenceParams q;
    A::FaintWorld dry = RoundWorld();
    const A::FaintDecision before = A::DecideFaint(dry, q, RoundRolls());
    LW_CHECK(before.outcome == A::FaintOutcome::NoLugar);
    LW_CHECK(!before.moves);
    LW_CHECK(!before.to_dry);

    A::FaintWorld w = RoundWorld();
    w.in_water = true;
    w.dry_m = 12.0f;
    const A::FaintDecision d = A::DecideFaint(w, q, RoundRolls());
    LW_CHECK(d.outcome == A::FaintOutcome::NoLugar);
    LW_CHECK(d.to_dry);
    LW_CHECK(d.moves);
    LW_CHECK(!d.water_redirected);
    LW_CHECK_NEAR(d.hours, before.hours, 1e-6);
}

LW_TEST(Rodada7_Water_NoDryPointTakesTheSettlement)
{
    const A::ConsequenceParams q;
    A::FaintWorld w = RoundWorld();
    w.in_water = true;
    w.dry_m = -1.0f;
    const A::FaintDecision d = A::DecideFaint(w, q, RoundRolls());
    LW_CHECK(d.outcome == A::FaintOutcome::Aldeia);
    LW_CHECK(d.water_redirected);
    LW_CHECK(d.moves);
    LW_CHECK_NEAR(d.body_temp, q.resgate_corpo_resgatado_frio, 1e-6);
    LW_CHECK_NEAR(d.wetness, 0.0f, 1e-6);
}

LW_TEST(Rodada7_Water_DeathAndMovingOutcomesUntouched)
{
    const A::ConsequenceParams q;
    A::FaintWorld w = RoundWorld();
    w.in_water = true;
    w.dry_m = 12.0f;
    w.death_enabled = true;
    A::FaintRolls r = RoundRolls();
    r.death = 0.0f;
    const A::FaintDecision dead = A::DecideFaint(w, q, r);
    LW_CHECK(dead.outcome == A::FaintOutcome::Morte);
    LW_CHECK(!dead.to_dry);

    const A::FaintDecision carried = A::ForceFaint(A::FaintOutcome::Aldeia, w, q, RoundRolls());
    LW_CHECK(carried.outcome == A::FaintOutcome::Aldeia);
    LW_CHECK(!carried.to_dry);

    const A::FaintDecision forced = A::ForceFaint(A::FaintOutcome::NoLugar, w, q, RoundRolls());
    LW_CHECK(forced.to_dry);
}

LW_TEST(Rodada7_Placement_ReadAlone)
{
    const M::Ini ini = M::Ini::Parse("[Thermometer]\nfThermometerWidgetX = 0.7\nfThermometerWidgetY = 226\n"
                                     "iBodyWidgetPlace = 2\nfBodyWidgetX = 0.26\nfBodyWidgetY = 348\n");
    A::ThermometerParams t;
    const M::IniApplyResult r = M::ApplyWidgetPlacement(ini, t);
    LW_CHECK_EQ(r.applied, 5);
    LW_CHECK_EQ(r.rejected, 0);
    LW_CHECK_NEAR(t.widget_x, 0.7f, 1e-6);
    LW_CHECK_NEAR(t.widget_y, 226.0f, 1e-6);
    LW_CHECK_EQ(t.corpo_widget_lugar, 2);
    LW_CHECK_NEAR(t.corpo_widget_x, 0.26f, 1e-6);
    LW_CHECK_NEAR(t.corpo_widget_y, 348.0f, 1e-6);

    // The same as the whole reload reads.
    M::MapperParams mapper;
    ThermalParams thermal;
    A::ConsequenceParams consequences;
    M::DebugFlags debug;
    A::VisualParams visual;
    M::ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK_NEAR(visual.termometro.widget_x, t.widget_x, 1e-6);
    LW_CHECK_EQ(visual.termometro.corpo_widget_lugar, t.corpo_widget_lugar);
    LW_CHECK_NEAR(visual.termometro.corpo_widget_y, t.corpo_widget_y, 1e-6);
}

LW_TEST(Rodada7_Placement_OutOfRangeRefused)
{
    const M::Ini ini = M::Ini::Parse("[Thermometer]\nfThermometerWidgetX = 1.5\niBodyWidgetPlace = 1.5\n");
    A::ThermometerParams t;
    const A::ThermometerParams defaults;
    const M::IniApplyResult r = M::ApplyWidgetPlacement(ini, t);
    LW_CHECK_EQ(r.rejected, 2);
    LW_CHECK_NEAR(t.widget_x, defaults.widget_x, 1e-6);
    LW_CHECK_EQ(t.corpo_widget_lugar, defaults.corpo_widget_lugar);
}

LW_TEST(Rodada7_Placement_EveryEditOfARun)
{
    // 19:40:37 to 19:41:02: six writes of iBodyWidgetPlace between two
    // closings. Each write is read on its own; none waits for the next.
    std::string text = "[Thermometer]\n;iBodyWidgetPlace = 0\n";
    for (const int place : { 1, 0, 2, 0, 1, 0 }) {
        M::SetIniValue(text, "Thermometer", "iBodyWidgetPlace", std::to_string(place));
        A::ThermometerParams t;
        M::ApplyWidgetPlacement(M::Ini::Parse(text), t);
        LW_CHECK_EQ(t.corpo_widget_lugar, place);
    }
}
