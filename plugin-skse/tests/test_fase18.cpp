// test_fase18.cpp
// Longwinter - Fase 18: the first run (D317-D323).
//
// Once per save (a flag the save keeps drops the event), the waits (load,
// combat, menu, locked controls, a faint or a blueprint, the spacing; the
// book is exempt from the spacing), each switch off (dropped, not marked),
// the order of the queue, the stages that ask for a hint, the [Inicio] keys
// and the catalog entries.

#include "TestFramework.h"

#include "Apply/Intro.h"
#include "Apply/Visual.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Ini.h"
#include "Mapper/MapperParams.h"
#include "Mapper/SettingsCatalog.h"

#include <array>
#include <string>

namespace
{
    namespace A = Longwinter::Apply;
    namespace E = Longwinter::Engine::Thermal;
    namespace M = Longwinter::Mapper;

    using Shown = std::array<bool, A::kIntroEventCount>;

    // A good moment: well past the load, nothing in the way, no message yet.
    A::IntroMoment Clear()
    {
        A::IntroMoment m;
        m.seconds_since_load = 100.0f;
        m.seconds_since_last = 1.0e9f;
        return m;
    }

    std::size_t I(A::IntroEvent e)
    {
        return static_cast<std::size_t>(e);
    }
}

LW_TEST(Fase18_Once_AShownFlagDropsTheEvent)
{
    const A::IntroParams params;
    Shown shown{};
    shown[I(A::IntroEvent::Cold)] = true;
    const auto d = A::DecideIntro(A::IntroEvent::Cold, true, params, Clear());
    LW_CHECK(d.verdict == A::IntroVerdict::Skip);
    LW_CHECK(d.reason == A::IntroReason::AlreadyShown);
    A::IntroQueue q;
    q.Note(A::IntroEvent::Cold);
    const auto step = A::StepIntro(q, shown, params, Clear());
    LW_CHECK(!step.show);
    LW_CHECK(step.dropped == A::IntroEvent::Cold);
    LW_CHECK(step.dropped_reason == A::IntroReason::AlreadyShown);
    LW_CHECK(q.Empty());
}

LW_TEST(Fase18_Once_ShowTakesItOutOfTheQueue)
{
    const A::IntroParams params;
    const Shown shown{};
    A::IntroQueue q;
    q.Note(A::IntroEvent::Wet);
    const auto step = A::StepIntro(q, shown, params, Clear());
    LW_CHECK(step.show == A::IntroEvent::Wet);
    LW_CHECK(!q.Has(A::IntroEvent::Wet));
    // noted again in the same session: the runtime marks the GLOB on show,
    // so the next pass sees shown = true and drops it
    q.Note(A::IntroEvent::Wet);
    Shown after{};
    after[I(A::IntroEvent::Wet)] = true;
    const auto again = A::StepIntro(q, after, params, Clear());
    LW_CHECK(!again.show);
    LW_CHECK(again.dropped == A::IntroEvent::Wet);
}

LW_TEST(Fase18_Wait_LoadCombatMenuControlsBusy)
{
    const A::IntroParams params;
    auto m = Clear();
    m.seconds_since_load = params.espera_apos_carga_segundos - 0.5f;
    LW_CHECK(A::DecideIntro(A::IntroEvent::Welcome, false, params, m).reason == A::IntroReason::Loading);
    m = Clear();
    m.in_combat = true;
    LW_CHECK(A::DecideIntro(A::IntroEvent::Welcome, false, params, m).reason == A::IntroReason::Combat);
    m = Clear();
    m.menu_open = true;
    LW_CHECK(A::DecideIntro(A::IntroEvent::Cold, false, params, m).reason == A::IntroReason::Menu);
    m = Clear();
    m.controls_locked = true;
    LW_CHECK(A::DecideIntro(A::IntroEvent::Tent, false, params, m).reason == A::IntroReason::Controls);
    m = Clear();
    m.busy = true;
    LW_CHECK(A::DecideIntro(A::IntroEvent::Faint, false, params, m).reason == A::IntroReason::Busy);
    m = Clear();
    m.in_combat = true;
    LW_CHECK(A::DecideIntro(A::IntroEvent::Book, false, params, m).verdict == A::IntroVerdict::Wait);
}

LW_TEST(Fase18_Wait_TheMomentHoldsTheQueueAndKeepsIt)
{
    const A::IntroParams params;
    const Shown shown{};
    A::IntroQueue q;
    q.Note(A::IntroEvent::Book);
    q.Note(A::IntroEvent::Welcome);
    auto m = Clear();
    m.in_combat = true;
    const auto held = A::StepIntro(q, shown, params, m);
    LW_CHECK(!held.show);
    LW_CHECK(!held.dropped);
    LW_CHECK(held.waiting == A::IntroEvent::Book);
    LW_CHECK(held.waiting_reason == A::IntroReason::Combat);
    LW_CHECK(q.Has(A::IntroEvent::Book) && q.Has(A::IntroEvent::Welcome));
    // the fight ends: the book first, then the welcome
    const auto first = A::StepIntro(q, shown, params, Clear());
    LW_CHECK(first.show == A::IntroEvent::Book);
    const auto second = A::StepIntro(q, shown, params, Clear());
    LW_CHECK(second.show == A::IntroEvent::Welcome);
    LW_CHECK(q.Empty());
}

LW_TEST(Fase18_Spacing_HoldsHintsButNotTheBook)
{
    const A::IntroParams params;
    const Shown shown{};
    auto m = Clear();
    m.seconds_since_last = params.intervalo_segundos - 1.0f;
    LW_CHECK(A::DecideIntro(A::IntroEvent::Cold, false, params, m).reason == A::IntroReason::Spacing);
    LW_CHECK(A::DecideIntro(A::IntroEvent::Book, false, params, m).verdict == A::IntroVerdict::Show);
    // a hint held by the spacing keeps its place, and the next hint waits too
    A::IntroQueue q;
    q.Note(A::IntroEvent::Cold);
    q.Note(A::IntroEvent::Wet);
    const auto held = A::StepIntro(q, shown, params, m);
    LW_CHECK(!held.show);
    LW_CHECK(held.waiting == A::IntroEvent::Cold);
    LW_CHECK(held.waiting_reason == A::IntroReason::Spacing);
    LW_CHECK(q.Has(A::IntroEvent::Cold) && q.Has(A::IntroEvent::Wet));
    m.seconds_since_last = params.intervalo_segundos + 1.0f;
    LW_CHECK(A::StepIntro(q, shown, params, m).show == A::IntroEvent::Cold);
}

LW_TEST(Fase18_Spacing_ABookNotedLaterStillGoesThrough)
{
    const A::IntroParams params;
    const Shown shown{};
    auto m = Clear();
    m.seconds_since_last = 1.0f;
    A::IntroQueue q;
    q.Note(A::IntroEvent::Welcome);
    q.Note(A::IntroEvent::Book);
    // the book is first in order and ignores the spacing
    LW_CHECK(A::StepIntro(q, shown, params, m).show == A::IntroEvent::Book);
    const auto next = A::StepIntro(q, shown, params, m);
    LW_CHECK(!next.show);
    LW_CHECK(next.waiting_reason == A::IntroReason::Spacing);
}

LW_TEST(Fase18_Off_EachSwitchDropsWithoutMarking)
{
    const Shown shown{};
    {
        A::IntroParams p;
        p.ligado = false;
        for (std::size_t i = 0; i < A::kIntroEventCount; ++i) {
            const auto d = A::DecideIntro(static_cast<A::IntroEvent>(i), false, p, Clear());
            LW_CHECK(d.verdict == A::IntroVerdict::Skip);
            LW_CHECK(d.reason == A::IntroReason::ModOff);
        }
    }
    {
        A::IntroParams p;
        p.livro = false;
        LW_CHECK(A::DecideIntro(A::IntroEvent::Book, false, p, Clear()).reason == A::IntroReason::PartOff);
        LW_CHECK(A::DecideIntro(A::IntroEvent::Welcome, false, p, Clear()).verdict == A::IntroVerdict::Show);
    }
    {
        A::IntroParams p;
        p.boas_vindas = false;
        LW_CHECK(A::DecideIntro(A::IntroEvent::Welcome, false, p, Clear()).reason == A::IntroReason::PartOff);
        LW_CHECK(A::DecideIntro(A::IntroEvent::Book, false, p, Clear()).verdict == A::IntroVerdict::Show);
    }
    {
        A::IntroParams p;
        p.avisos = false;
        for (std::size_t i = 0; i < A::kIntroEventCount; ++i) {
            const auto e = static_cast<A::IntroEvent>(i);
            const auto d = A::DecideIntro(e, false, p, Clear());
            if (A::IsIntroHint(e)) {
                LW_CHECK(d.reason == A::IntroReason::HintsOff);
            } else {
                LW_CHECK(d.verdict == A::IntroVerdict::Show);
            }
        }
    }
    // one hint off at a time: only that one is dropped
    for (std::size_t off = 0; off < A::kIntroEventCount; ++off) {
        if (!A::IsIntroHint(static_cast<A::IntroEvent>(off))) {
            continue;
        }
        A::IntroParams p;
        p.aviso[off] = false;
        for (std::size_t i = 0; i < A::kIntroEventCount; ++i) {
            const auto d = A::DecideIntro(static_cast<A::IntroEvent>(i), false, p, Clear());
            if (i == off) {
                LW_CHECK(d.reason == A::IntroReason::EventOff);
            } else {
                LW_CHECK(d.verdict == A::IntroVerdict::Show);
            }
        }
    }
    // dropped by a switch: out of the queue, and the runtime marks nothing
    // (the flag is written only on show), so on again it shows next session
    A::IntroParams p;
    p.avisos = false;
    A::IntroQueue q;
    q.Note(A::IntroEvent::Campfire);
    const auto step = A::StepIntro(q, shown, p, Clear());
    LW_CHECK(!step.show);
    LW_CHECK(step.dropped == A::IntroEvent::Campfire);
    LW_CHECK(step.dropped_reason == A::IntroReason::HintsOff);
    p.avisos = true;
    q.Note(A::IntroEvent::Campfire);
    LW_CHECK(A::StepIntro(q, shown, p, Clear()).show == A::IntroEvent::Campfire);
}

LW_TEST(Fase18_Queue_OneDropAndOneShowPerStep)
{
    A::IntroParams p;
    Shown shown{};
    shown[I(A::IntroEvent::Book)] = true;
    shown[I(A::IntroEvent::Welcome)] = true;
    A::IntroQueue q;
    q.Note(A::IntroEvent::Book);
    q.Note(A::IntroEvent::Welcome);
    q.Note(A::IntroEvent::Heat);
    const auto s1 = A::StepIntro(q, shown, p, Clear());
    LW_CHECK(s1.dropped == A::IntroEvent::Book);
    LW_CHECK(s1.show == A::IntroEvent::Heat);
    const auto s2 = A::StepIntro(q, shown, p, Clear());
    LW_CHECK(s2.dropped == A::IntroEvent::Welcome);
    LW_CHECK(!s2.show);
    LW_CHECK(q.Empty());
}

LW_TEST(Fase18_Stage_ColdAndHeat)
{
    for (int s = 0; s <= 3; ++s) {
        LW_CHECK(A::IntroStageEvent(s) == A::IntroEvent::Cold);
    }
    LW_CHECK(!A::IntroStageEvent(4));
    LW_CHECK(!A::IntroStageEvent(5));
    LW_CHECK(!A::IntroStageEvent(6));
    LW_CHECK(A::IntroStageEvent(7) == A::IntroEvent::Heat);
    LW_CHECK(A::IntroStageEvent(8) == A::IntroEvent::Heat);
    LW_CHECK(!A::IntroStageEvent(9));
    LW_CHECK(A::IntroStageEvent(static_cast<int>(E::Stage::ComFrio)) == A::IntroEvent::Cold);
    LW_CHECK(A::IntroStageEvent(static_cast<int>(E::Stage::Morte)) == A::IntroEvent::Cold);
    LW_CHECK(A::IntroStageEvent(static_cast<int>(E::Stage::Superaquecido)) == A::IntroEvent::Heat);
    LW_CHECK(A::IntroStageEvent(static_cast<int>(E::Stage::Exaustao)) == A::IntroEvent::Heat);
    LW_CHECK(!A::IntroStageEvent(static_cast<int>(E::Stage::Fresco)));
    LW_CHECK(!A::IntroStageEvent(static_cast<int>(E::Stage::Desmaio)));
}

LW_TEST(Fase18_Ini_Keys)
{
    const auto ini = M::Ini::Parse("[Inicio]\nbLigado = 0\nbBoasVindas = 0\nbLivro = 0\nbAvisos = 0\n"
                                   "bAvisoKit = 0\niForma = 1\nfEsperaAposCargaSeg = 3\nfIntervaloSeg = 90\n"
                                   "bAvisoFrio = 0\nbAvisoCalor = 0\n"
                                   "sBoasVindas = Hello\\n\\nthere\nsAvisoMolhado = Wet again.\nsLivro = A book.\n");
    M::MapperParams mapper;
    E::ThermalParams thermal;
    A::ConsequenceParams consequences;
    M::DebugFlags debug;
    A::VisualParams visual;
    const auto result = M::ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(result.rejected, 0);
    const auto& p = visual.inicio;
    LW_CHECK(!p.ligado && !p.boas_vindas && !p.livro && !p.avisos && !p.aviso_kit);
    LW_CHECK(p.forma == A::IntroForm::Notification);
    LW_CHECK_NEAR(p.espera_apos_carga_segundos, 3.0f, 1e-6f);
    LW_CHECK_NEAR(p.intervalo_segundos, 90.0f, 1e-6f);
    LW_CHECK(!p.aviso[I(A::IntroEvent::Cold)]);
    LW_CHECK(!p.aviso[I(A::IntroEvent::Heat)]);
    LW_CHECK(p.aviso[I(A::IntroEvent::Wet)]);
    LW_CHECK(p.texto[I(A::IntroEvent::Welcome)] == "Hello\n\nthere");
    LW_CHECK(p.texto[I(A::IntroEvent::Wet)] == "Wet again.");
    LW_CHECK(p.texto[I(A::IntroEvent::Book)] == "A book.");
    LW_CHECK(p.texto[I(A::IntroEvent::Cold)] == std::string(A::DefaultIntroText(A::IntroEvent::Cold)));
}

LW_TEST(Fase18_Ini_OutOfRangeIsRefused)
{
    const auto ini = M::Ini::Parse("[Inicio]\niForma = 2\nfIntervaloSeg = -1\n");
    M::MapperParams mapper;
    E::ThermalParams thermal;
    A::ConsequenceParams consequences;
    M::DebugFlags debug;
    A::VisualParams visual;
    const auto result = M::ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(result.rejected, 2);
    LW_CHECK(visual.inicio.forma == A::IntroForm::Box);
    LW_CHECK_NEAR(visual.inicio.intervalo_segundos, 45.0f, 1e-6f);
}

LW_TEST(Fase18_Texts_PlainAndIniSafe)
{
    for (std::size_t i = 0; i < A::kIntroEventCount; ++i) {
        const auto e = static_cast<A::IntroEvent>(i);
        const auto t = A::DefaultIntroText(e);
        LW_CHECK(!t.empty());
        LW_CHECK(t.find(';') == std::string_view::npos);
        LW_CHECK(t.find('#') == std::string_view::npos);
        LW_CHECK(t.find('D') != 0); // no decision number at the start
        for (const char c : t) {
            LW_CHECK(static_cast<unsigned char>(c) < 128);
        }
        LW_CHECK(!A::IntroIniSuffix(e).empty());
        LW_CHECK(A::ToString(e) != "?");
    }
    LW_CHECK(!A::IsIntroHint(A::IntroEvent::Book));
    LW_CHECK(!A::IsIntroHint(A::IntroEvent::Welcome));
    LW_CHECK(A::IsIntroHint(A::IntroEvent::Heat));
}

// Every [Inicio] key has a catalog entry, and the text defaults the catalog
// writes come back as the struct's defaults once read.
LW_TEST(Fase18_Catalog_EveryKey)
{
    int bools = 0;
    int texts = 0;
    int numbers = 0;
    int choices = 0;
    std::string ini_text = "[Inicio]\n";
    for (const auto& e : M::SettingsCatalog()) {
        if (e.section != "Inicio") {
            continue;
        }
        switch (e.kind) {
        case M::SettingKind::Bool:
            ++bools;
            LW_CHECK(e.page == "Guide Options");
            LW_CHECK(e.tier == M::SettingTier::Player);
            break;
        case M::SettingKind::Text:
            ++texts;
            break;
        case M::SettingKind::Choice:
            ++choices;
            break;
        default:
            ++numbers;
            break;
        }
        ini_text += std::string(e.key) + " = " + std::string(e.def) + "\n";
    }
    LW_CHECK_EQ(bools, 14); // bLigado bBoasVindas bLivro bAvisos, 8 bAviso<X>, bAvisoKit, bAvisoDano (D341)
    LW_CHECK_EQ(texts, 11); // D341: sAvisoDano
    LW_CHECK_EQ(choices, 1);
    LW_CHECK_EQ(numbers, 3); // D341: fAvisoDanoIntervaloSeg
    const auto ini = M::Ini::Parse(ini_text);
    M::MapperParams mapper;
    E::ThermalParams thermal;
    A::ConsequenceParams consequences;
    M::DebugFlags debug;
    A::VisualParams visual;
    const auto result = M::ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(result.rejected, 0);
    LW_CHECK(visual.inicio == A::IntroParams{});
}
