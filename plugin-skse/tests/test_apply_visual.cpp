// test_apply_visual.cpp
// What the player sees of the thermal state (Apply/Visual): the message on a
// stage change and its lock, the screen tint per stage, the shake cadence,
// the forms named in the .ini, and the [Visual] section of the .ini.

#include "TestFramework.h"

#include "Apply/Visual.h"
#include "Mapper/Clothing.h"
#include "Mapper/Ini.h"

#include <set>
#include <string>

using namespace Longwinter::Apply;
using Longwinter::Engine::Thermal::Stage;
using Longwinter::Engine::Thermal::StageDirection;

namespace
{
    Stage StageAt(std::size_t i)
    {
        return static_cast<Stage>(i);
    }

    // The same depth on the other side: Morte <-> Desmaio, ..., Fresco <-> Morno.
    Stage Mirror(Stage stage)
    {
        return StageAt(kStageCount - 1 - static_cast<std::size_t>(stage));
    }
}

// Core HUD (D116): mensagem/tela/tremor/fade nascem LIGADOS - hipotermia/
// insolacao + umidade precisam aparecer o tempo todo (D142 termometro
// continua opcional em [Thermometer]). So beber e mensagem_cor nascem off.
LW_TEST(Apply_Visual_EverySwitchBornOff)
{
    const VisualParams params;
    LW_CHECK(params.mensagem_ligada);
    LW_CHECK(!params.mensagem_cor);
    LW_CHECK(params.tela_ligada);
    LW_CHECK(params.tremor_ligado);
    LW_CHECK(params.desmaio_fade);
    LW_CHECK(params.beber_ligado); // D291 (Fase 16): on by default
    LW_CHECK(params.beber_caneca);
    LW_CHECK(params.barra_ligada);
}

// D144: the bar is on unless the .ini turns it off.
LW_TEST(Apply_Visual_BarraSwitch)
{
    using namespace Longwinter::Mapper;
    MapperParams mapper;
    Longwinter::Engine::Thermal::ThermalParams thermal;
    ConsequenceParams consequences;
    DebugFlags debug;
    VisualParams visual;
    const auto off = ApplyIni(Ini::Parse("[Visual]\nbBarra = 0\n"), mapper, thermal, consequences, debug, visual);
    LW_CHECK(!visual.barra_ligada);
    LW_CHECK_EQ(off.applied, 1);
    const auto bad = ApplyIni(Ini::Parse("[Visual]\nbBarra = talvez\n"), mapper, thermal, consequences, debug, visual);
    LW_CHECK(!visual.barra_ligada);
    LW_CHECK_EQ(bad.rejected, 1);
}

LW_TEST(Apply_Visual_ParseFormRef_AcceptsPluginAndHex)
{
    const auto a = ParseFormRef("Skyrim.esm|0B79F8");
    LW_CHECK(a.has_value());
    LW_CHECK(a->plugin == "Skyrim.esm");
    LW_CHECK_EQ(a->local_id, 0x0B79F8u);

    const auto b = ParseFormRef("  Update.esm |  0x00D33B0 ");
    LW_CHECK(b.has_value());
    LW_CHECK(b->plugin == "Update.esm");
    LW_CHECK_EQ(b->local_id, 0x0D33B0u);

    const auto c = ParseFormRef("Longwinter_Core.esp|882");
    LW_CHECK(c.has_value());
    LW_CHECK_EQ(c->local_id, 0x882u);
}

LW_TEST(Apply_Visual_ParseFormRef_RejectsWhatIsNotAForm)
{
    for (const char* bad : { "", "Skyrim.esm", "|0B79F8", "Skyrim.esm|", "Skyrim.esm|XYZ", "Skyrim.esm|0",
             "Skyrim.esm|1000000", "Skyrim.esm|0B79F8 junk", "Skyrim.esm|-1" }) {
        LW_CHECK(!ParseFormRef(bad).has_value());
    }
}

// The engine direction is cold-to-hot; worse means away from comfort on
// either side. Crossing zero both ways is "worse": Fresco from Morno and
// Morno from Fresco both leave the middle.
LW_TEST(Apply_Visual_TrendOf_MirrorsBySide)
{
    LW_CHECK(TrendOf(Stage::ComFrio, StageDirection::Esfriando) == MessageTrend::Worse);
    LW_CHECK(TrendOf(Stage::ComFrio, StageDirection::Aquecendo) == MessageTrend::Better);
    LW_CHECK(TrendOf(Stage::Quente, StageDirection::Aquecendo) == MessageTrend::Worse);
    LW_CHECK(TrendOf(Stage::Quente, StageDirection::Esfriando) == MessageTrend::Better);
    LW_CHECK(TrendOf(Stage::Fresco, StageDirection::Esfriando) == MessageTrend::Worse);
    LW_CHECK(TrendOf(Stage::Morno, StageDirection::Aquecendo) == MessageTrend::Worse);
    LW_CHECK(TrendOf(Stage::Morte, StageDirection::Esfriando) == MessageTrend::Worse);
    LW_CHECK(TrendOf(Stage::Desmaio, StageDirection::Aquecendo) == MessageTrend::Worse);
    for (std::size_t i = 0; i < kStageCount; ++i) {
        const Stage stage = StageAt(i);
        const Stage other = Mirror(stage);
        LW_CHECK(SideOf(stage) != SideOf(other));
        LW_CHECK(TrendOf(stage, StageDirection::Esfriando) == TrendOf(other, StageDirection::Aquecendo));
    }
}

// Ten stages, not five: every stage of both sides has a text for both trends,
// and no two stages say the same thing getting worse.
LW_TEST(Apply_Visual_DefaultMessages_AllTenStages_BothTrends)
{
    std::set<std::string> worse;
    for (std::size_t i = 0; i < kStageCount; ++i) {
        const Stage stage = StageAt(i);
        LW_CHECK(!DefaultMessage(stage, MessageTrend::Worse).empty());
        LW_CHECK(!DefaultMessage(stage, MessageTrend::Better).empty());
        worse.insert(std::string(DefaultMessage(stage, MessageTrend::Worse)));
        // ASCII and nothing the .ini parser would cut: ';' and '#' open a
        // comment, so a default the player copies into the .ini must survive.
        for (const auto trend : { MessageTrend::Worse, MessageTrend::Better }) {
            for (const char c : DefaultMessage(stage, trend)) {
                LW_CHECK(static_cast<unsigned char>(c) < 0x80);
                LW_CHECK(c != ';' && c != '#');
            }
        }
    }
    LW_CHECK_EQ(worse.size(), kStageCount);
    const VisualParams params;
    LW_CHECK(params.mensagem_texto == DefaultMessages());
}

LW_TEST(Apply_Visual_MessageKey_TwentyDistinctAsciiKeys)
{
    std::set<std::string> keys;
    for (std::size_t i = 0; i < kStageCount; ++i) {
        keys.insert(MessageKey(StageAt(i), MessageTrend::Worse));
        keys.insert(MessageKey(StageAt(i), MessageTrend::Better));
    }
    LW_CHECK_EQ(keys.size(), 2 * kStageCount);
    LW_CHECK(MessageKey(Stage::ComFrio, MessageTrend::Worse) == "sMensagemComFrioPiora");
    LW_CHECK(MessageKey(Stage::Desmaio, MessageTrend::Better) == "sMensagemDesmaioMelhora");
}

LW_TEST(Apply_Visual_MessageText_OverrideAndColorBySide)
{
    VisualParams params;
    LW_CHECK(MessageText(Stage::ComFrio, MessageTrend::Worse, params) == DefaultMessage(Stage::ComFrio, MessageTrend::Worse));

    params.mensagem_texto[static_cast<std::size_t>(Stage::ComFrio)][0] = "Voce esta com frio.";
    LW_CHECK(MessageText(Stage::ComFrio, MessageTrend::Worse, params) == "Voce esta com frio.");

    params.mensagem_cor = true;
    const std::string cold = MessageText(Stage::ComFrio, MessageTrend::Worse, params);
    const std::string hot = MessageText(Stage::Quente, MessageTrend::Worse, params);
    LW_CHECK(cold.find("Voce esta com frio.") != std::string::npos);
    LW_CHECK(cold.rfind("<font color='", 0) == 0);
    LW_CHECK(hot.rfind("<font color='", 0) == 0);
    LW_CHECK(cold.substr(0, 22) != hot.substr(0, 22)); // a different color per side
    LW_CHECK(cold.ends_with("</font>"));

    // An emptied entry falls back to the built-in text, never to nothing.
    params.mensagem_cor = false;
    params.mensagem_texto[static_cast<std::size_t>(Stage::Quente)][1].clear();
    LW_CHECK(MessageText(Stage::Quente, MessageTrend::Better, params) == DefaultMessage(Stage::Quente, MessageTrend::Better));
}

// The oscillation lock: the same stage inside the interval is held; another
// stage is not; after the interval it shows again.
LW_TEST(Apply_Visual_MessageGate_HoldsTheSameStageInsideTheInterval)
{
    MessageGate gate;
    LW_CHECK(gate.Decide(Stage::Fresco, 0.0, 30.0f) == MessageGate::Verdict::Show);
    LW_CHECK(gate.Decide(Stage::Morno, 3.0, 30.0f) == MessageGate::Verdict::Show);
    LW_CHECK(gate.Decide(Stage::Fresco, 6.0, 30.0f) == MessageGate::Verdict::Held);
    LW_CHECK(gate.Decide(Stage::Morno, 9.0, 30.0f) == MessageGate::Verdict::Held);
    // A held one is not recorded: the window runs from the last SHOWN.
    LW_CHECK(gate.Decide(Stage::Fresco, 29.9, 30.0f) == MessageGate::Verdict::Held);
    LW_CHECK(gate.Decide(Stage::Fresco, 30.0, 30.0f) == MessageGate::Verdict::Show);
    LW_CHECK(gate.Decide(Stage::Fresco, 31.0, 30.0f) == MessageGate::Verdict::Held);

    gate.Clear();
    LW_CHECK(gate.Decide(Stage::Fresco, 31.0, 30.0f) == MessageGate::Verdict::Show);

    MessageGate open;
    LW_CHECK(open.Decide(Stage::ComFrio, 0.0, 0.0f) == MessageGate::Verdict::Show);
    LW_CHECK(open.Decide(Stage::ComFrio, 0.0, 0.0f) == MessageGate::Verdict::Show);
}

// The tint: none in the four middle stages, three levels on each side, the
// hot side the mirror of the cold one.
LW_TEST(Apply_Visual_ScreenFor_ThreeDeepStagesPerSide_Mirrored)
{
    const VisualParams params;
    for (const Stage stage : { Stage::ComFrio, Stage::Fresco, Stage::Morno, Stage::Quente }) {
        LW_CHECK(ScreenFor(stage, params) == ScreenTarget{});
    }
    LW_CHECK_EQ(ScreenFor(Stage::Congelando, params).level, 1);
    LW_CHECK_EQ(ScreenFor(Stage::Hipotermia, params).level, 2);
    LW_CHECK_EQ(ScreenFor(Stage::Morte, params).level, 3);
    LW_CHECK(ScreenFor(Stage::Morte, params).side == VisualSide::Cold);
    LW_CHECK(ScreenFor(Stage::Desmaio, params).side == VisualSide::Hot);
    LW_CHECK_NEAR(ScreenFor(Stage::Congelando, params).strength, params.tela_forca_1, 1e-6);
    LW_CHECK_NEAR(ScreenFor(Stage::Exaustao, params).strength, params.tela_forca_2, 1e-6);
    LW_CHECK_NEAR(ScreenFor(Stage::Desmaio, params).strength, params.tela_forca_3, 1e-6);
    for (std::size_t i = 0; i < kStageCount; ++i) {
        const Stage stage = StageAt(i);
        LW_CHECK_EQ(ScreenFor(stage, params).level, ScreenFor(Mirror(stage), params).level);
    }

    VisualParams custom;
    custom.tela_forca_2 = 0.5f;
    LW_CHECK_NEAR(ScreenFor(Stage::Hipotermia, custom).strength, 0.5, 1e-6);
}

// D218: only the cold's two deepest stages shake; the heat keeps its tint.
LW_TEST(Apply_Visual_ShakesIn_OnlyTheTwoDeepestOfTheCold)
{
    int shaking = 0;
    for (std::size_t i = 0; i < kStageCount; ++i) {
        shaking += ShakesIn(StageAt(i)) ? 1 : 0;
    }
    LW_CHECK_EQ(shaking, 2);
    LW_CHECK(ShakesIn(Stage::Hipotermia) && ShakesIn(Stage::Morte));
    LW_CHECK(!ShakesIn(Stage::Exaustao) && !ShakesIn(Stage::Desmaio));
    LW_CHECK(!ShakesIn(Stage::Congelando) && !ShakesIn(Stage::Superaquecido));
}

// Fires on entering, then once per interval; leaving and coming back fires
// again at once.
LW_TEST(Apply_Visual_ShakeTimer_EntryThenEveryInterval)
{
    ShakeTimer timer;
    LW_CHECK(!timer.Advance(false, 3.0f, 15.0f));
    LW_CHECK(timer.Advance(true, 3.0f, 15.0f));
    LW_CHECK(!timer.Advance(true, 3.0f, 15.0f));
    LW_CHECK(!timer.Advance(true, 3.0f, 15.0f));
    LW_CHECK(!timer.Advance(true, 3.0f, 15.0f));
    LW_CHECK(!timer.Advance(true, 3.0f, 15.0f));
    LW_CHECK(timer.Advance(true, 3.0f, 15.0f)); // 15 s after the first
    LW_CHECK(!timer.Advance(true, 3.0f, 15.0f));
    LW_CHECK(!timer.Advance(false, 3.0f, 15.0f));
    LW_CHECK(timer.Advance(true, 3.0f, 15.0f));
    timer.Clear();
    LW_CHECK(timer.Advance(true, 3.0f, 15.0f));
}

LW_TEST(Apply_Visual_Ini_SectionApplies_AndRejectsBadValues)
{
    using namespace Longwinter::Mapper;
    MapperParams mapper;
    Longwinter::Engine::Thermal::ThermalParams thermal;
    ConsequenceParams consequences;
    DebugFlags debug;
    VisualParams visual;
    const auto ini = Ini::Parse(
        "[Visual]\n"
        "bMensagem = 1\nbTela = 1\nbTremor = on\nbDesmaioFade = 1\nbBeber = 1\nbMensagemCor = 0\n"
        "fMensagemIntervaloSeg = 45\nfTelaForca2 = 0.5\nfTremorIntervaloSeg = -1\n"
        "sTelaFrio = Skyrim.esm|0B7983\nsTelaCalor = nada\n"
        "sMensagemComFrioPiora = Voce esta com frio.\nsMensagemFrescoMelhora =\n");
    const auto result = ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK(visual.mensagem_ligada && visual.tela_ligada && visual.tremor_ligado && visual.desmaio_fade && visual.beber_ligado);
    LW_CHECK(!visual.mensagem_cor);
    LW_CHECK_NEAR(visual.mensagem_intervalo_segundos, 45.0, 1e-6);
    LW_CHECK_NEAR(visual.tela_forca_2, 0.5, 1e-6);
    LW_CHECK_NEAR(visual.tremor_intervalo_segundos, VisualParams{}.tremor_intervalo_segundos, 1e-6); // negative: default
    LW_CHECK_EQ(visual.tela_frio.local_id, 0x0B7983u);
    LW_CHECK(visual.tela_calor == VisualParams{}.tela_calor); // not a form: default
    LW_CHECK(MessageText(Stage::ComFrio, MessageTrend::Worse, visual) == "Voce esta com frio.");
    LW_CHECK(MessageText(Stage::Fresco, MessageTrend::Better, visual) == DefaultMessage(Stage::Fresco, MessageTrend::Better));
    // six switches, two floats, one form, one text; rejected: the negative
    // float, the bad form, the empty text.
    LW_CHECK_EQ(result.applied, 10);
    LW_CHECK_EQ(result.rejected, 3);
    ClearMaterialOverrides();
}
