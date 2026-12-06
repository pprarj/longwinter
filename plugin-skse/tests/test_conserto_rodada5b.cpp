// test_conserto_rodada5b.cpp
// Longwinter - conserto da rodada 2026-11-18 (10C), second part, 0.2.39.
//
// The marker effects (D220): when each turns on and off, with hysteresis.
// The cold sign (D221): held back after a fight, near an enemy, and until
// the body has stood still. The campfire of 6 (D223): 2 to build plus 4 to
// light, and the mount says 6. The body widget (D224): its text, its side,
// every character drawable, and where its box goes. The new .ini keys.

#include "TestFramework.h"

#include "Apply/ConsequenceParams.h"
#include "Apply/HudFont.h"
#include "Apply/Markers.h"
#include "Apply/Thermometer.h"
#include "Apply/Visual.h"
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

    // D226: a cold body by default, so the thermometer still decides the
    // cold here as it did in D220; test_conserto_rodada6 covers the body.
    A::MarkerInput Read(float thermometer, Stage stage = Stage::Morno, float wetness = 0.0f, float body = -30.0f)
    {
        A::MarkerInput in;
        in.thermometer = thermometer;
        in.stage = stage;
        in.wetness = wetness;
        in.body_temp = body;
        return in;
    }

    A::ColdSignInput Cold(Stage stage)
    {
        A::ColdSignInput in;
        in.stage = stage;
        in.wet_level = 0.27f;
        return in;
    }

    bool Contains(const std::string& text, const std::string& part)
    {
        return text.find(part) != std::string::npos;
    }
}

// --- Item 9 (D220): the marker effects ---

LW_TEST(Rodada5b_Markers_Defaults)
{
    const A::MarkerParams p;
    LW_CHECK(p.ligado);
    LW_CHECK_NEAR(p.frio_termometro, -10.0f, 1e-6f);
    LW_CHECK_NEAR(p.calor_termometro, 25.0f, 1e-6f);
    LW_CHECK_NEAR(p.histerese_termometro, 3.0f, 1e-6f);
    LW_CHECK_NEAR(p.encharcado, 0.73f, 1e-6f);
    LW_CHECK_NEAR(p.histerese_umidade, 0.05f, 1e-6f);
}

// Cold turns on at the threshold, holds inside the margin, and turns off
// only past it; from off, just short of the threshold stays off.
LW_TEST(Rodada5b_Markers_ColdHysteresis)
{
    const A::MarkerParams p;
    A::MarkerState s;
    s = A::StepMarkers(Read(-9.9f), s, p);
    LW_CHECK(!s.cold);
    s = A::StepMarkers(Read(-10.0f), s, p);
    LW_CHECK(s.cold);
    s = A::StepMarkers(Read(-8.0f), s, p);
    LW_CHECK(s.cold);
    s = A::StepMarkers(Read(-7.0f), s, p);
    LW_CHECK(s.cold);
    s = A::StepMarkers(Read(-6.9f), s, p);
    LW_CHECK(!s.cold);
    s = A::StepMarkers(Read(-8.0f), s, p);
    LW_CHECK(!s.cold);
    s = A::StepMarkers(Read(-40.0f), s, p);
    LW_CHECK(s.cold);
    LW_CHECK(!s.hot);
    LW_CHECK(!s.soaked);
}

// Hot by the warm stage whatever the reading, or by the reading with its
// own hysteresis.
LW_TEST(Rodada5b_Markers_HotByStageOrReading)
{
    const A::MarkerParams p;
    A::MarkerState s;
    s = A::StepMarkers(Read(0.0f, Stage::Quente, 0.0f, 30.0f), s, p);
    LW_CHECK(s.hot);
    s = A::StepMarkers(Read(-30.0f, Stage::Superaquecido, 0.0f, 60.0f), s, p);
    LW_CHECK(s.hot);
    s = A::StepMarkers(Read(0.0f, Stage::Morno), s, p);
    LW_CHECK(!s.hot);
    s = A::StepMarkers(Read(24.9f), s, p);
    LW_CHECK(!s.hot);
    s = A::StepMarkers(Read(25.0f), s, p);
    LW_CHECK(s.hot);
    s = A::StepMarkers(Read(22.0f), s, p);
    LW_CHECK(s.hot);
    s = A::StepMarkers(Read(21.9f), s, p);
    LW_CHECK(!s.hot);
    // Hot and cold never both on with the default margins.
    for (float t = -60.0f; t <= 60.0f; t += 0.5f) {
        const A::MarkerState once = A::StepMarkers(Read(t), {}, p);
        LW_CHECK(!(once.cold && once.hot));
    }
}

LW_TEST(Rodada5b_Markers_SoakedHysteresis)
{
    const A::MarkerParams p;
    A::MarkerState s;
    s = A::StepMarkers(Read(0.0f, Stage::Morno, 0.72f), s, p);
    LW_CHECK(!s.soaked);
    s = A::StepMarkers(Read(0.0f, Stage::Morno, 0.73f), s, p);
    LW_CHECK(s.soaked);
    s = A::StepMarkers(Read(0.0f, Stage::Morno, 0.68f), s, p);
    LW_CHECK(s.soaked);
    s = A::StepMarkers(Read(0.0f, Stage::Morno, 0.67f), s, p);
    LW_CHECK(!s.soaked);
}

// A reading that is not a number keeps what was there; the switch turns
// every marker off.
LW_TEST(Rodada5b_Markers_GarbageAndSwitch)
{
    A::MarkerParams p;
    A::MarkerState s{ true, false, true };
    s = A::StepMarkers(Read(std::nanf(""), Stage::Morno, std::nanf("")), s, p);
    LW_CHECK(s.cold);
    LW_CHECK(!s.hot);
    LW_CHECK(s.soaked);
    // D226: a warm stage comes with a warm body; the cold goes off for it.
    s = A::StepMarkers(Read(std::nanf(""), Stage::Quente, 0.0f, 30.0f), s, p);
    LW_CHECK(s.hot);
    p.ligado = false;
    s = A::StepMarkers(Read(-50.0f, Stage::Quente, 1.0f), s, p);
    LW_CHECK(!s.cold && !s.hot && !s.soaked);
}

// --- Item 10 (D221): the cold sign waits for quiet ---

LW_TEST(Rodada5b_ColdSign_Defaults)
{
    const A::VisualParams v;
    LW_CHECK_NEAR(v.sinal_frio_intervalo_segundos, 120.0f, 1e-6f);
    LW_CHECK_NEAR(v.sinal_frio_depois_luta_segundos, 30.0f, 1e-6f);
    LW_CHECK_NEAR(v.sinal_frio_perigo_metros, 30.0f, 1e-6f);
    LW_CHECK_NEAR(v.sinal_frio_parado_segundos, 3.0f, 1e-6f);
}

// Within 30 s after a fight it is still "combat"; an enemy near is
// "danger"; neither fires; with quiet it is the stage again.
LW_TEST(Rodada5b_ColdSign_AfterFightAndDanger)
{
    const A::VisualParams v;
    A::ColdSignInput in = Cold(Stage::Hipotermia);
    LW_CHECK(A::ColdSignWanted(in, v) == A::ColdSignReason::Stage);
    in.since_combat_seconds = 3.0f; // the 06:41:02 play, 3 s after the fight
    LW_CHECK(A::ColdSignWanted(in, v) == A::ColdSignReason::Combat);
    in.since_combat_seconds = 29.9f;
    LW_CHECK(A::ColdSignWanted(in, v) == A::ColdSignReason::Combat);
    in.since_combat_seconds = 30.0f;
    LW_CHECK(A::ColdSignWanted(in, v) == A::ColdSignReason::Stage);
    in.since_combat_seconds = std::nanf("");
    LW_CHECK(A::ColdSignWanted(in, v) == A::ColdSignReason::Combat);
    in.since_combat_seconds = 1.0e9f;
    in.enemy_near = true;
    LW_CHECK(A::ColdSignWanted(in, v) == A::ColdSignReason::Danger);
    LW_CHECK(!A::ColdSignFires(A::ColdSignReason::Danger));
    LW_CHECK(std::string(A::ToString(A::ColdSignReason::Danger)) == "danger");
    // Not cold: nothing to hold back.
    A::ColdSignInput mild = Cold(Stage::Morno);
    mild.enemy_near = true;
    mild.since_combat_seconds = 0.0f;
    LW_CHECK(A::ColdSignWanted(mild, v) == A::ColdSignReason::None);
}

LW_TEST(Rodada5b_ColdSign_Settled)
{
    A::VisualParams v;
    LW_CHECK(!A::ColdSignSettled(0.0f, 1.0e9f, v));
    LW_CHECK(!A::ColdSignSettled(2.9f, 1.0e9f, v));
    LW_CHECK(A::ColdSignSettled(3.0f, 1.0e9f, v));
    v.sinal_frio_parado_segundos = 0.0f;
    LW_CHECK(A::ColdSignSettled(0.0f, 1.0e9f, v));
}

// --- Item 12 (D223): the campfire of 6 ---

LW_TEST(Rodada5b_Campfire_SixPieces)
{
    M::MapperParams p;
    LW_CHECK_NEAR(p.fogueira_lenha, 2.0f, 1e-6f);
    LW_CHECK_NEAR(p.fogueira_lenha_acender, 4.0f, 1e-6f);
    LW_CHECK_EQ(M::CampfireFirewood(p), 6);
    p.fogueira_lenha_acender = 0.0f;
    LW_CHECK_EQ(M::CampfireFirewood(p), 2);
    p.fogueira_lenha_acender = 1.5f;
    LW_CHECK_EQ(M::CampfireFirewood(p), 4);
    p.fogueira_lenha = 0.0f; // zero to build turns the campfire off, lighting or not
    LW_CHECK_EQ(M::CampfireFirewood(p), 0);
}

LW_TEST(Rodada5b_Campfire_MountTakesSix)
{
    const M::MapperParams p;
    M::MountRequest request;
    request.firewood = { { 0, 5 } };
    M::MountPlan plan = M::PlanMount(request, p);
    LW_CHECK(!plan.campfire);
    LW_CHECK(plan.firewood_takes.empty());
    LW_CHECK(Contains(M::MountMessage(plan), "A campfire needs 6 pieces of firewood."));

    request.firewood = { { 0, 4 }, { 1, 9 } };
    plan = M::PlanMount(request, p);
    LW_CHECK(plan.campfire);
    LW_CHECK_EQ(plan.firewood_needed, 6);
    int taken = 0;
    for (const auto& take : plan.firewood_takes) {
        taken += take.count;
    }
    LW_CHECK_EQ(taken, 6);
    LW_CHECK_EQ(plan.firewood_takes[0].holder, 0);
    LW_CHECK_EQ(plan.firewood_takes[0].count, 4);
}

// --- Item 14 (D224): the body widget ---

LW_TEST(Rodada5b_BodyWidget_Text)
{
    LW_CHECK(A::BodyWidget(0.0f, Stage::Morno).text == "0 COMFORTABLE");
    LW_CHECK_EQ(A::BodyWidget(0.0f, Stage::Morno).side, 0);
    LW_CHECK(A::BodyWidget(-35.6f, Stage::ComFrio).text == "-36 COLD");
    LW_CHECK_EQ(A::BodyWidget(-35.6f, Stage::ComFrio).side, -1);
    LW_CHECK(A::BodyWidget(-12.0f, Stage::Fresco).text == "-12 CHILLY");
    LW_CHECK_EQ(A::BodyWidget(-12.0f, Stage::Fresco).side, -1);
    LW_CHECK(A::BodyWidget(-110.0f, Stage::Morte).text == "-110 DYING OF COLD");
    LW_CHECK(A::BodyWidget(40.0f, Stage::Quente).text == "40 WARM");
    LW_CHECK_EQ(A::BodyWidget(40.0f, Stage::Quente).side, 1);
    LW_CHECK(A::BodyWidget(90.0f, Stage::Exaustao).text == "90 HEAT EXHAUSTION");
    LW_CHECK(A::BodyWidget(std::nanf(""), Stage::Morno).text == "0 COMFORTABLE");
    LW_CHECK(A::BodyWidget(-1e9f, Stage::Morte).text == "-999 DYING OF COLD");
}

LW_TEST(Rodada5b_BodyWidget_EveryCharHasGlyph)
{
    const Stage stages[] = { Stage::Morte, Stage::Hipotermia, Stage::Congelando, Stage::ComFrio, Stage::Fresco,
        Stage::Morno, Stage::Quente, Stage::Superaquecido, Stage::Exaustao, Stage::Desmaio };
    int missing = 0;
    for (const Stage stage : stages) {
        for (float t = -1000.0f; t <= 1000.0f; t += 7.5f) {
            for (const char ch : A::BodyWidget(t, stage).text) {
                if (!A::HudGlyph(ch)) {
                    ++missing;
                }
            }
        }
    }
    LW_CHECK_EQ(missing, 0);
}

LW_TEST(Rodada5b_BodyWidget_Origin)
{
    const A::WidgetOrigin below = A::BodyWidgetOrigin(0, 100.0f, 40.0f, 80.0f, 18.0f, 4.0f);
    LW_CHECK_NEAR(below.x, 100.0f, 1e-6f);
    LW_CHECK_NEAR(below.y, 62.0f, 1e-6f);
    const A::WidgetOrigin beside = A::BodyWidgetOrigin(1, 100.0f, 40.0f, 80.0f, 18.0f, 4.0f);
    LW_CHECK_NEAR(beside.x, 184.0f, 1e-6f);
    LW_CHECK_NEAR(beside.y, 40.0f, 1e-6f);
    const A::WidgetOrigin other = A::BodyWidgetOrigin(7, 100.0f, 40.0f, 80.0f, 18.0f, 4.0f);
    LW_CHECK_NEAR(other.y, 62.0f, 1e-6f); // anything else reads as below
    const A::ThermometerParams t;
    LW_CHECK(t.corpo_widget_ligado);
    LW_CHECK_EQ(t.corpo_widget_lugar, 0);
}

// --- The new keys: read from the .ini, and in the menu with the defaults ---

LW_TEST(Rodada5b_Ini_NewKeys)
{
    const auto ini = M::Ini::Parse(
        "[Marcadores]\n"
        "bMarcadores = 0\n"
        "fFrioTermometro = -20\n"
        "fCalorTermometro = 30\n"
        "fHistereseTermometro = 2\n"
        "fEncharcado = 0.8\n"
        "fHistereseUmidade = 0.1\n"
        "[Thermometer]\n"
        "bBodyWidget = 0\n"
        "iBodyWidgetPlace = 1\n"
        "[Visual]\n"
        "fSinalFrioIntervaloSeg = 90\n"
        "fSinalFrioDepoisLutaSeg = 45\n"
        "fSinalFrioPerigoMetros = 20\n"
        "fSinalFrioParadoSeg = 5\n"
        "[Acampamento]\n"
        "fLenhaAcender = 3\n");
    M::MapperParams mapper;
    ThermalParams thermal;
    A::ConsequenceParams consequences;
    M::DebugFlags debug;
    A::VisualParams visual;
    const auto result = M::ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(result.rejected, 0);
    LW_CHECK(!visual.marcadores.ligado);
    LW_CHECK_NEAR(visual.marcadores.frio_termometro, -20.0f, 1e-6f);
    LW_CHECK_NEAR(visual.marcadores.calor_termometro, 30.0f, 1e-6f);
    LW_CHECK_NEAR(visual.marcadores.histerese_termometro, 2.0f, 1e-6f);
    LW_CHECK_NEAR(visual.marcadores.encharcado, 0.8f, 1e-6f);
    LW_CHECK_NEAR(visual.marcadores.histerese_umidade, 0.1f, 1e-6f);
    LW_CHECK(!visual.termometro.corpo_widget_ligado);
    LW_CHECK_EQ(visual.termometro.corpo_widget_lugar, 1);
    LW_CHECK_NEAR(visual.sinal_frio_intervalo_segundos, 90.0f, 1e-6f);
    LW_CHECK_NEAR(visual.sinal_frio_depois_luta_segundos, 45.0f, 1e-6f);
    LW_CHECK_NEAR(visual.sinal_frio_perigo_metros, 20.0f, 1e-6f);
    LW_CHECK_NEAR(visual.sinal_frio_parado_segundos, 5.0f, 1e-6f);
    LW_CHECK_NEAR(mapper.fogueira_lenha_acender, 3.0f, 1e-6f);
    LW_CHECK_EQ(M::CampfireFirewood(mapper), 5);

    // Out of range: the default stays.
    const auto bad = M::Ini::Parse("[Thermometer]\niBodyWidgetPlace = 5\n[Marcadores]\nfEncharcado = 3\n");
    A::VisualParams visual2;
    M::ApplyIni(bad, mapper, thermal, consequences, debug, visual2);
    LW_CHECK_EQ(visual2.termometro.corpo_widget_lugar, 0);
    LW_CHECK_NEAR(visual2.marcadores.encharcado, 0.73f, 1e-6f);
}

LW_TEST(Rodada5b_Catalog_NewKeysAndDefaults)
{
    struct Want
    {
        const char* section;
        const char* key;
        const char* def;
    };
    const Want wants[] = {
        { "Marcadores", "bMarcadores", "1" },
        { "Marcadores", "fFrioTermometro", "-10" },
        { "Marcadores", "fCalorTermometro", "25" },
        { "Marcadores", "fHistereseTermometro", "3" },
        { "Marcadores", "fEncharcado", "0.73" },
        { "Marcadores", "fHistereseUmidade", "0.05" },
        { "Thermometer", "bBodyWidget", "1" },
        { "Thermometer", "iBodyWidgetPlace", "0" },
        { "Visual", "fSinalFrioIntervaloSeg", "120" },
        { "Visual", "fSinalFrioDepoisLutaSeg", "30" },
        { "Visual", "fSinalFrioPerigoMetros", "30" },
        { "Visual", "fSinalFrioParadoSeg", "3" },
        { "Acampamento", "fLenhaAcender", "4" },
    };
    for (const auto& w : wants) {
        const auto* entry = M::FindSetting(w.section, w.key);
        LW_CHECK(entry != nullptr);
        if (entry) {
            LW_CHECK(entry->def == w.def);
        }
    }
}
