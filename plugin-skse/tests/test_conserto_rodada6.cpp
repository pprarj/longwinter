// test_conserto_rodada6.cpp
// Longwinter - conserto da rodada 2026-11-21 (10C), 0.2.40.
//
// The cold sign at the door (D227): stillness on real time frame by frame,
// the grace after a cell change, a load or a menu, and the step that breaks
// the gesture. The widgets each at its own place (D228). Feeling cold by
// the place AND the body, never with hot (D226). The death draw of a
// failed rescue in the log (D230). The campfire short of firewood (D231).

#include "TestFramework.h"

#include "Apply/ConsequenceParams.h"
#include "Apply/Faint.h"
#include "Apply/Markers.h"
#include "Apply/Thermometer.h"
#include "Apply/Visual.h"
#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/CampPlan.h"
#include "Mapper/Ini.h"
#include "Mapper/SettingsCatalog.h"

#include <cmath>
#include <string>

using namespace Longwinter::Engine::Thermal;

namespace
{
    namespace A = Longwinter::Apply;
    namespace M = Longwinter::Mapper;

    constexpr float kFrame = 1.0f / 60.0f;

    // `seconds` of frames at 60 a second.
    void Frames(A::ColdSignQuiet& q, float seconds, bool moving, bool interrupted = false)
    {
        const int n = static_cast<int>(std::lround(seconds / kFrame));
        for (int i = 0; i < n; ++i) {
            q.Frame(kFrame, moving, interrupted);
        }
    }

    A::MarkerInput Read(float thermometer, float body, Stage stage)
    {
        A::MarkerInput in;
        in.thermometer = thermometer;
        in.body_temp = body;
        in.stage = stage;
        return in;
    }

    // The .ini read into fresh parameters; the visual ones come back.
    A::VisualParams ReadVisual(const char* text, int* rejected = nullptr)
    {
        const auto ini = M::Ini::Parse(text);
        M::MapperParams mapper;
        ThermalParams thermal;
        A::ConsequenceParams consequences;
        M::DebugFlags debug;
        A::VisualParams visual;
        const auto result = M::ApplyIni(ini, mapper, thermal, consequences, debug, visual);
        if (rejected) {
            *rejected = result.rejected;
        }
        return visual;
    }
}

// --- Item 1 (D227): the cold sign at the door ---

LW_TEST(Rodada6_ColdSign_Defaults)
{
    const A::VisualParams v;
    LW_CHECK_NEAR(v.sinal_frio_parado_segundos, 3.0f, 1e-6f);
    LW_CHECK_NEAR(v.sinal_frio_carencia_segundos, 10.0f, 1e-6f);
    LW_CHECK_NEAR(v.sinal_frio_gesto_segundos, 15.0f, 1e-6f);
    LW_CHECK_NEAR(A::kColdSignFrameGapSeconds, 0.5f, 1e-6f);
}

// The 21:59:16 tick of the round: 3.015 s of model time, the whole of it
// counted as "still" by one sample after the door's load. On frames: 2.2 s
// walking to the door, the load (no frames, then one 0.86 s apart, in a new
// cell), 0.8 s standing in the mine - not settled, and not for the grace.
LW_TEST(Rodada6_ColdSign_DoorTickIsNotStill)
{
    const A::VisualParams v;
    // The old rule, as the round had it: one sample, the whole tick.
    LW_CHECK(3.015f >= v.sinal_frio_parado_segundos);

    A::ColdSignQuiet q;
    Frames(q, 30.0f, false);      // standing outside long before
    LW_CHECK(A::ColdSignSettled(q.Still(), q.Calm(), v));
    Frames(q, 2.2f, true);        // walking to the door
    LW_CHECK_NEAR(q.Still(), 0.0f, 1e-6f);
    q.Frame(0.86f, false, true);  // the load: a gap, and a new cell
    LW_CHECK_NEAR(q.Still(), 0.0f, 1e-6f);
    LW_CHECK_NEAR(q.Calm(), 0.0f, 1e-6f);
    Frames(q, 0.8f, false);       // standing just inside
    LW_CHECK(!A::ColdSignSettled(q.Still(), q.Calm(), v));
    // Still 3 s inside is not enough either: the grace is 10 s.
    Frames(q, 2.5f, false);
    LW_CHECK(q.Still() >= 3.0f);
    LW_CHECK(!A::ColdSignSettled(q.Still(), q.Calm(), v));
    // Past the grace, standing: it may play.
    Frames(q, 7.0f, false);
    LW_CHECK(A::ColdSignSettled(q.Still(), q.Calm(), v));
}

// A gap alone (a hitch, a pause) is an interruption; a frame just under it
// is continuous time.
LW_TEST(Rodada6_ColdSign_GapInterrupts)
{
    A::ColdSignQuiet q;
    Frames(q, 20.0f, false);
    q.Frame(0.49f, false, false);
    LW_CHECK(q.Still() > 20.0f);
    q.Frame(0.51f, false, false);
    LW_CHECK_NEAR(q.Still(), 0.0f, 1e-6f);
    LW_CHECK_NEAR(q.Calm(), 0.0f, 1e-6f);
}

// A menu over the world (dialogue, crafting) holds both counts at zero while
// it is open; the grace counts from its close.
LW_TEST(Rodada6_ColdSign_GraceAfterMenu)
{
    const A::VisualParams v;
    A::ColdSignQuiet q;
    Frames(q, 20.0f, false);
    Frames(q, 5.0f, false, true); // the menu open
    LW_CHECK_NEAR(q.Calm(), 0.0f, 1e-6f);
    Frames(q, 9.0f, false);
    LW_CHECK(!A::ColdSignSettled(q.Still(), q.Calm(), v));
    Frames(q, 1.1f, false);
    LW_CHECK(A::ColdSignSettled(q.Still(), q.Calm(), v));
}

// Walking resets the stillness and not the grace; garbage time adds nothing.
LW_TEST(Rodada6_ColdSign_MovingAndGarbage)
{
    const A::VisualParams v;
    A::ColdSignQuiet q;
    Frames(q, 12.0f, false);
    Frames(q, 1.0f, true);
    LW_CHECK_NEAR(q.Still(), 0.0f, 1e-6f);
    LW_CHECK(q.Calm() >= 12.9f);
    Frames(q, 2.9f, false);
    LW_CHECK(!A::ColdSignSettled(q.Still(), q.Calm(), v));
    Frames(q, 0.2f, false);
    LW_CHECK(A::ColdSignSettled(q.Still(), q.Calm(), v));
    const float before = q.Still();
    q.Frame(std::nanf(""), false, false);
    q.Frame(-1.0f, false, false);
    LW_CHECK_NEAR(q.Still(), before, 1e-6f);
    q.Interrupt();
    LW_CHECK_NEAR(q.Still(), 0.0f, 1e-6f);
    LW_CHECK_NEAR(q.Calm(), 0.0f, 1e-6f);
    // Grace 0 and stillness 0 let it play at once.
    A::VisualParams none;
    none.sinal_frio_parado_segundos = 0.0f;
    none.sinal_frio_carencia_segundos = 0.0f;
    LW_CHECK(A::ColdSignSettled(0.0f, 0.0f, none));
}

LW_TEST(Rodada6_ColdSign_MoveIntent)
{
    LW_CHECK(!A::MoveIntent(0.0f, 0.0f));
    LW_CHECK(!A::MoveIntent(0.1f, 0.1f));
    LW_CHECK(!A::MoveIntent(0.2f, 0.0f)); // the edge is not past the dead zone
    LW_CHECK(A::MoveIntent(0.0f, 1.0f));  // W
    LW_CHECK(A::MoveIntent(-0.15f, 0.15f));
    LW_CHECK(!A::MoveIntent(std::nanf(""), 1.0f));
}

// The gesture: the first try to walk breaks it, once; the window closes on
// its own; a gesture never started never breaks.
LW_TEST(Rodada6_ColdSign_StepBreaksTheGesture)
{
    A::ColdSignGesture g;
    LW_CHECK(!g.Frame(kFrame, true, 15.0f));
    g.Started();
    LW_CHECK(g.Armed());
    for (int i = 0; i < 120; ++i) {
        LW_CHECK(!g.Frame(kFrame, false, 15.0f));
    }
    LW_CHECK(g.Frame(kFrame, true, 15.0f));
    LW_CHECK(!g.Armed());
    LW_CHECK(!g.Frame(kFrame, true, 15.0f));

    g.Started();
    for (int i = 0; i < 60 * 15 + 1; ++i) {
        g.Frame(kFrame, false, 15.0f);
    }
    LW_CHECK(!g.Armed());
    LW_CHECK(!g.Frame(kFrame, true, 15.0f));

    g.Started();
    g.Clear();
    LW_CHECK(!g.Frame(kFrame, true, 15.0f));
}

LW_TEST(Rodada6_ColdSign_IniKeys)
{
    int rejected = -1;
    const A::VisualParams visual = ReadVisual("[Visual]\nfSinalFrioCarenciaSeg = 4\nfSinalFrioGestoSeg = 30\n", &rejected);
    LW_CHECK_EQ(rejected, 0);
    LW_CHECK_NEAR(visual.sinal_frio_carencia_segundos, 4.0f, 1e-6f);
    LW_CHECK_NEAR(visual.sinal_frio_gesto_segundos, 30.0f, 1e-6f);
}

// --- Item 3 (D228): each widget at its own place ---

LW_TEST(Rodada6_Widgets_DefaultIsBelow)
{
    const A::ThermometerParams p;
    LW_CHECK_EQ(p.corpo_widget_lugar, 0);
    const A::WidgetPlacement at = A::PlaceWidgets(p, true, 1920.0f, 1080.0f, { 100.0f, 20.0f }, { 120.0f, 20.0f }, 4.0f);
    LW_CHECK_NEAR(at.thermometer.x, 0.60f * 1920.0f, 1e-3f);
    LW_CHECK_NEAR(at.thermometer.y, 38.0f, 1e-3f);
    // Below the thermometer, the same as BodyWidgetOrigin gave in 0.2.39.
    const A::WidgetOrigin below = A::BodyWidgetOrigin(0, at.thermometer.x, at.thermometer.y, 100.0f, 20.0f, 4.0f);
    LW_CHECK_NEAR(at.body.x, below.x, 1e-3f);
    LW_CHECK_NEAR(at.body.y, below.y, 1e-3f);
    LW_CHECK_NEAR(at.body.y, 62.0f, 1e-3f);
}

// The thermometer moves and the body widget below it follows; in its own
// place the body widget stays put whatever the thermometer does.
LW_TEST(Rodada6_Widgets_OwnPlace)
{
    A::ThermometerParams p;
    p.widget_x = 0.10f;
    p.widget_y = 500.0f;
    A::WidgetPlacement at = A::PlaceWidgets(p, true, 1920.0f, 1080.0f, { 100.0f, 20.0f }, { 120.0f, 20.0f }, 4.0f);
    LW_CHECK_NEAR(at.thermometer.x, 192.0f, 1e-3f);
    LW_CHECK_NEAR(at.thermometer.y, 500.0f, 1e-3f);
    LW_CHECK_NEAR(at.body.x, 192.0f, 1e-3f);
    LW_CHECK_NEAR(at.body.y, 524.0f, 1e-3f);

    p.corpo_widget_lugar = A::kBodyWidgetOwnPlace;
    p.corpo_widget_x = 0.80f;
    p.corpo_widget_y = 900.0f;
    at = A::PlaceWidgets(p, true, 1920.0f, 1080.0f, { 100.0f, 20.0f }, { 120.0f, 20.0f }, 4.0f);
    LW_CHECK_NEAR(at.body.x, 1536.0f, 1e-3f);
    LW_CHECK_NEAR(at.body.y, 900.0f, 1e-3f);
    // The thermometer off does not move it.
    const A::WidgetPlacement off = A::PlaceWidgets(p, false, 1920.0f, 1080.0f, { 100.0f, 20.0f }, { 120.0f, 20.0f }, 4.0f);
    LW_CHECK_NEAR(off.body.x, at.body.x, 1e-3f);
    LW_CHECK_NEAR(off.body.y, at.body.y, 1e-3f);
    // And the thermometer does not move when the body widget does.
    LW_CHECK_NEAR(off.thermometer.x, 192.0f, 1e-3f);
}

// Below or beside, with the thermometer off: it takes the thermometer's
// place (the D224 rule that stays). Everything stays on the screen.
LW_TEST(Rodada6_Widgets_TakesThePlaceAndClamps)
{
    A::ThermometerParams p;
    p.corpo_widget_lugar = 1;
    A::WidgetPlacement at = A::PlaceWidgets(p, false, 1920.0f, 1080.0f, { 100.0f, 20.0f }, { 120.0f, 20.0f }, 4.0f);
    LW_CHECK_NEAR(at.body.x, 0.60f * 1920.0f, 1e-3f);
    LW_CHECK_NEAR(at.body.y, 38.0f, 1e-3f);

    p.corpo_widget_lugar = A::kBodyWidgetOwnPlace;
    p.corpo_widget_x = 1.0f;
    p.corpo_widget_y = 4000.0f;
    p.widget_x = 1.0f;
    p.widget_y = std::nanf("");
    at = A::PlaceWidgets(p, true, 1920.0f, 1080.0f, { 100.0f, 20.0f }, { 120.0f, 20.0f }, 4.0f);
    LW_CHECK_NEAR(at.body.x, 1800.0f, 1e-3f);
    LW_CHECK_NEAR(at.body.y, 1060.0f, 1e-3f);
    LW_CHECK_NEAR(at.thermometer.x, 1820.0f, 1e-3f);
    LW_CHECK_NEAR(at.thermometer.y, 0.0f, 1e-3f);
}

LW_TEST(Rodada6_Widgets_IniAndPlayerPage)
{
    int rejected = -1;
    const A::VisualParams visual = ReadVisual(
        "[Thermometer]\niBodyWidgetPlace = 2\nfBodyWidgetX = 0.25\nfBodyWidgetY = 300\nfThermometerWidgetX = 0.4\n", &rejected);
    LW_CHECK_EQ(rejected, 0);
    LW_CHECK_EQ(visual.termometro.corpo_widget_lugar, 2);
    LW_CHECK_NEAR(visual.termometro.corpo_widget_x, 0.25f, 1e-6f);
    LW_CHECK_NEAR(visual.termometro.corpo_widget_y, 300.0f, 1e-6f);
    LW_CHECK_NEAR(visual.termometro.widget_x, 0.4f, 1e-6f);
    const A::VisualParams visual2 = ReadVisual("[Thermometer]\niBodyWidgetPlace = 3\n");
    LW_CHECK_EQ(visual2.termometro.corpo_widget_lugar, 0);

    // The four places are on the player page (Interface Options), not under Advanced.
    int found = 0;
    for (const auto& entry : M::SettingsCatalog()) {
        if (entry.section == "Thermometer"
            && (entry.key == "fThermometerWidgetX" || entry.key == "fThermometerWidgetY" || entry.key == "fBodyWidgetX"
                || entry.key == "fBodyWidgetY" || entry.key == "iBodyWidgetPlace")) {
            LW_CHECK(entry.tier == M::SettingTier::Player);
            LW_CHECK(entry.page == "Interface Options");
            LW_CHECK(!entry.help.empty());
            ++found;
        }
        if (entry.key == "iBodyWidgetPlace") {
            LW_CHECK_EQ(M::SettingChoices(entry).size(), std::size_t{ 3 });
        }
    }
    LW_CHECK_EQ(found, 5);
}

// --- Item 4 (D226): feeling cold by the place and the body ---

LW_TEST(Rodada6_Markers_ColdNeedsTheBody)
{
    const A::MarkerParams p;
    LW_CHECK_NEAR(p.histerese_corpo, 2.0f, 1e-6f);
    // The LAL prison of the round: -15 on the thermometer, body 0 (Comfortable).
    A::MarkerState s = A::StepMarkers(Read(-15.0f, 0.0f, Stage::Morno), {}, p);
    LW_CHECK(!s.cold);
    // The body goes below zero: Cool, and it feels cold.
    s = A::StepMarkers(Read(-15.0f, -0.1f, Stage::Fresco), s, p);
    LW_CHECK(s.cold);
    // The body warms inside the margin: still cold.
    s = A::StepMarkers(Read(-15.0f, 1.9f, Stage::Morno), s, p);
    LW_CHECK(s.cold);
    // Past it: off.
    s = A::StepMarkers(Read(-15.0f, 2.0f, Stage::Morno), s, p);
    LW_CHECK(!s.cold);
    // From off, a body at 1 is not below zero.
    s = A::StepMarkers(Read(-15.0f, 1.0f, Stage::Morno), s, p);
    LW_CHECK(!s.cold);
    // A cold body in a warm place does not feel cold either.
    s = A::StepMarkers(Read(5.0f, -40.0f, Stage::Congelando), {}, p);
    LW_CHECK(!s.cold);
    // The place warms inside its margin with the body still cold: on.
    s = A::StepMarkers(Read(-10.0f, -5.0f, Stage::Fresco), {}, p);
    LW_CHECK(s.cold);
    s = A::StepMarkers(Read(-7.0f, -5.0f, Stage::Fresco), s, p);
    LW_CHECK(s.cold);
    s = A::StepMarkers(Read(-6.9f, -5.0f, Stage::Fresco), s, p);
    LW_CHECK(!s.cold);
    // A body that is not a number keeps the cold as it was.
    s = A::StepMarkers(Read(-30.0f, std::nanf(""), Stage::Fresco), A::MarkerState{ true, false, false }, p);
    LW_CHECK(s.cold);
}

// 21:57:30 of the round: hot by the stage (body 32, Warm) while the place
// read -55 and the old rule turned cold on - both for 9 s. Now the warm
// body does not feel cold.
LW_TEST(Rodada6_Markers_NeverBoth_TheRoundCase)
{
    const A::MarkerParams p;
    const A::MarkerState before{ false, true, false };
    const A::MarkerState s = A::StepMarkers(Read(-55.0f, 32.381f, Stage::Quente), before, p);
    LW_CHECK(s.hot);
    LW_CHECK(!s.cold);
}

// Thresholds that would let both hold: the body's side keeps its own, the
// other goes in the same tick, and they do not trade places tick by tick.
LW_TEST(Rodada6_Markers_NeverBoth_AnyThresholds)
{
    A::MarkerParams p;
    p.calor_termometro = -100.0f; // every reading is "hot"
    A::MarkerState s{ false, true, false };
    for (int tick = 0; tick < 5; ++tick) {
        s = A::StepMarkers(Read(-15.0f, -10.0f, Stage::ComFrio), s, p);
        LW_CHECK(s.cold);
        LW_CHECK(!s.hot);
    }
    for (int tick = 0; tick < 5; ++tick) {
        s = A::StepMarkers(Read(-15.0f, 1.0f, Stage::Morno), s, p);
        LW_CHECK(!(s.cold && s.hot));
    }
    LW_CHECK(s.hot);
    // A sweep of the whole plane with the shipped thresholds.
    const A::MarkerParams shipped;
    for (float t = -60.0f; t <= 60.0f; t += 2.5f) {
        for (float b = -100.0f; b <= 100.0f; b += 2.5f) {
            const A::MarkerState once = A::StepMarkers(Read(t, b, ClassifyStage(b)), {}, shipped);
            LW_CHECK(!(once.cold && once.hot));
            const A::MarkerState held = A::StepMarkers(Read(t, b, ClassifyStage(b)), A::MarkerState{ true, true, false }, shipped);
            LW_CHECK(!(held.cold && held.hot));
        }
    }
}

LW_TEST(Rodada6_Markers_IniKey)
{
    int rejected = -1;
    const A::VisualParams visual = ReadVisual("[Marcadores]\nfHistereseCorpo = 5\n", &rejected);
    LW_CHECK_EQ(rejected, 0);
    LW_CHECK_NEAR(visual.marcadores.histerese_corpo, 5.0f, 1e-6f);
}

// --- Item 5 (D230): the death draw in the log ---

LW_TEST(Rodada6_Rescue_DeathDraw)
{
    A::ConsequenceParams params;
    A::FaintWorld world;
    world.death_enabled = true;
    A::FaintRolls rolls;
    rolls.death = 0.20f;
    A::RescueDeathDraw d = A::RescueDeath(world, params, rolls);
    LW_CHECK_NEAR(d.roll, 0.20f, 1e-6f);
    LW_CHECK_NEAR(d.chance, 0.35f, 1e-6f);
    LW_CHECK(d.dies);
    rolls.death = 0.35f;
    d = A::RescueDeath(world, params, rolls);
    LW_CHECK(!d.dies);
    rolls.death = 1.0f; // reads as just under 1
    d = A::RescueDeath(world, params, rolls);
    LW_CHECK(d.roll < 1.0f);
    LW_CHECK(!d.dies);
    // The level does not kill: chance 0, never dies, the roll still said.
    world.death_enabled = false;
    rolls.death = 0.0f;
    d = A::RescueDeath(world, params, rolls);
    LW_CHECK_NEAR(d.chance, 0.0f, 1e-6f);
    LW_CHECK(!d.dies);
}

// The decision reads the same draw the log says: a failed rescue with a
// killing roll is death, with a sparing roll it is "where you fell".
LW_TEST(Rodada6_Rescue_DecisionMatchesTheDraw)
{
    A::ConsequenceParams params;
    A::FaintWorld world;
    world.side = A::FaintSide::Frio;
    world.death_enabled = true;
    A::FaintRolls rolls;
    rolls.rescue = 0.99f; // nobody near: the rescue fails
    rolls.robbery = 0.99f;
    rolls.death = 0.10f;
    LW_CHECK(A::RescueDeath(world, params, rolls).dies);
    LW_CHECK(A::DecideFaint(world, params, rolls).outcome == A::FaintOutcome::Morte);
    rolls.death = 0.90f;
    LW_CHECK(!A::RescueDeath(world, params, rolls).dies);
    LW_CHECK(A::DecideFaint(world, params, rolls).outcome == A::FaintOutcome::NoLugar);
}

// --- Item 6 (D231): the campfire short of firewood ---

LW_TEST(Rodada6_Campfire_ShortLine)
{
    const M::MapperParams p;
    M::MountRequest request;
    request.firewood = { { 0, 3 }, { 1, 2 } };
    M::MountPlan plan = M::PlanMount(request, p);
    LW_CHECK(plan.firewood_short);
    LW_CHECK_EQ(plan.firewood_carried, 5);
    LW_CHECK(M::FirewoodShortLine(plan) == "carried=5 needed=6 missing=1");

    request.firewood = {};
    plan = M::PlanMount(request, p);
    LW_CHECK(M::FirewoodShortLine(plan) == "carried=0 needed=6 missing=6");

    request.firewood = { { 0, 6 } };
    plan = M::PlanMount(request, p);
    LW_CHECK(!plan.firewood_short);
    LW_CHECK(M::FirewoodShortLine(plan).empty());
}
