// test_conserto_rodada4b.cpp
// Longwinter - conserto da rodada 2026-11-17 (10C), second part, 0.2.37.
//
// The cold sign on the body (D209): when it is wanted, why not, and its
// cadence. The rescue that varies (D210): which settlements enter the draw,
// how they weigh, and that the draw follows the weights. The thermometer
// widget (D211): the text it shows and that every character has a glyph.

#include "TestFramework.h"

#include "Apply/ConsequenceParams.h"
#include "Apply/Faint.h"
#include "Apply/HudFont.h"
#include "Apply/Thermometer.h"
#include "Apply/Visual.h"
#include "Engine/Thermal/StageTable.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace Longwinter::Engine::Thermal;

namespace
{
    namespace A = Longwinter::Apply;

    A::ColdSignInput Cold(Stage stage, float wetness = 0.0f, float place = 0.0f, bool combat = false)
    {
        A::ColdSignInput in;
        in.stage = stage;
        in.wetness = wetness;
        in.wet_level = 0.27f;
        in.place_ambient = place;
        in.in_combat = combat;
        return in;
    }
}

// --- Item 7 (D209): the cold sign ---

// ComFrio and every colder stage want it; Fresco and the warm side do not.
LW_TEST(Rodada4b_ColdSign_StageEdge)
{
    const A::VisualParams v;
    LW_CHECK(v.sinal_frio_ligado);
    LW_CHECK(A::ColdSignWanted(Cold(Stage::ComFrio), v) == A::ColdSignReason::Stage);
    LW_CHECK(A::ColdSignWanted(Cold(Stage::Congelando), v) == A::ColdSignReason::Stage);
    LW_CHECK(A::ColdSignWanted(Cold(Stage::Hipotermia), v) == A::ColdSignReason::Stage);
    LW_CHECK(A::ColdSignWanted(Cold(Stage::Morte), v) == A::ColdSignReason::Stage);
    LW_CHECK(A::ColdSignWanted(Cold(Stage::Fresco), v) == A::ColdSignReason::None);
    LW_CHECK(A::ColdSignWanted(Cold(Stage::Morno), v) == A::ColdSignReason::None);
    LW_CHECK(A::ColdSignWanted(Cold(Stage::Superaquecido), v) == A::ColdSignReason::None);
}

// Wet below zero wants it in a mild stage too; wet above zero, or damp
// below zero, does not.
LW_TEST(Rodada4b_ColdSign_WetBelowZero)
{
    const A::VisualParams v;
    LW_CHECK(A::ColdSignWanted(Cold(Stage::Fresco, 0.27f, -0.5f), v) == A::ColdSignReason::Wet);
    LW_CHECK(A::ColdSignWanted(Cold(Stage::Morno, 0.9f, -10.0f), v) == A::ColdSignReason::Wet);
    LW_CHECK(A::ColdSignWanted(Cold(Stage::Morno, 0.9f, 0.0f), v) == A::ColdSignReason::None);
    LW_CHECK(A::ColdSignWanted(Cold(Stage::Morno, 0.9f, 15.0f), v) == A::ColdSignReason::None);
    LW_CHECK(A::ColdSignWanted(Cold(Stage::Morno, 0.26f, -10.0f), v) == A::ColdSignReason::None);
    // The stage wins the reason when both hold.
    LW_CHECK(A::ColdSignWanted(Cold(Stage::ComFrio, 0.9f, -10.0f), v) == A::ColdSignReason::Stage);
}

// A fight holds it back; the switch turns it off before anything else.
LW_TEST(Rodada4b_ColdSign_CombatAndSwitch)
{
    A::VisualParams v;
    LW_CHECK(A::ColdSignWanted(Cold(Stage::Hipotermia, 0.0f, 0.0f, true), v) == A::ColdSignReason::Combat);
    LW_CHECK(A::ColdSignWanted(Cold(Stage::Morno, 0.9f, -10.0f, true), v) == A::ColdSignReason::Combat);
    LW_CHECK(A::ColdSignWanted(Cold(Stage::Morno, 0.0f, 0.0f, true), v) == A::ColdSignReason::None);
    LW_CHECK(!A::ColdSignFires(A::ColdSignReason::Combat));
    LW_CHECK(A::ColdSignFires(A::ColdSignReason::Stage));
    LW_CHECK(A::ColdSignFires(A::ColdSignReason::Wet));
    v.sinal_frio_ligado = false;
    LW_CHECK(A::ColdSignWanted(Cold(Stage::Morte), v) == A::ColdSignReason::Off);
    LW_CHECK(!A::ColdSignFires(A::ColdSignReason::Off));
}

// Due on entering the cold; a due sign that could not play stays due; once
// played, the next one waits a whole interval; leaving forgets.
LW_TEST(Rodada4b_ColdSign_Timer)
{
    A::ColdSignTimer t;
    const float interval = 45.0f;
    LW_CHECK(!t.Advance(false, 3.0f, interval));
    LW_CHECK(t.Advance(true, 3.0f, interval));  // entering: due
    LW_CHECK(t.Advance(true, 3.0f, interval));  // not played (walking): still due
    t.Played();
    float clock = 0.0f;
    int due_at = -1;
    for (int i = 1; i <= 20; ++i) {
        clock += 3.0f;
        if (t.Advance(true, 3.0f, interval)) {
            due_at = i;
            break;
        }
    }
    LW_CHECK_EQ(due_at, 15); // 15 ticks of 3 s = 45 s
    LW_CHECK_NEAR(clock, 45.0f, 1e-4f);
    LW_CHECK(t.Advance(true, 3.0f, interval)); // still due until played
    // Leaving the cold forgets; coming back is due again at once.
    LW_CHECK(!t.Advance(false, 3.0f, interval));
    LW_CHECK(t.Advance(true, 3.0f, interval));
    t.Played();
    t.Clear();
    LW_CHECK(t.Advance(true, 0.0f, interval));
}

// --- Item 8 (D210): the rescue that varies ---

// The nearest always, then its neighbours within the radius and count.
LW_TEST(Rodada4b_Rescue_Candidates)
{
    A::ConsequenceParams q;
    // D216 lowered the default to 1500 (test_conserto_rodada5); this case
    // keeps the radius it was written for.
    q.resgate_sorteio_raio_m = 3000.0f;
    LW_CHECK_EQ(q.resgate_sorteio_quantos, 3);
    const std::vector<float> d{ 5200.0f, 900.0f, 1025.0f, 1150.0f, 1151.0f };
    const auto c = A::RescueCandidates(d, q);
    LW_CHECK_EQ(c.size(), static_cast<std::size_t>(3));
    LW_CHECK_EQ(c[0], static_cast<std::size_t>(1));
    LW_CHECK_EQ(c[1], static_cast<std::size_t>(2));
    LW_CHECK_EQ(c[2], static_cast<std::size_t>(3));

    // Far from everything: the nearest alone, however far.
    const auto far = A::RescueCandidates({ 9000.0f, 12000.0f }, q);
    LW_CHECK_EQ(far.size(), static_cast<std::size_t>(1));
    LW_CHECK_EQ(far[0], static_cast<std::size_t>(0));

    // One allowed: the old rule, the nearest.
    q.resgate_sorteio_quantos = 1;
    const auto one = A::RescueCandidates(d, q);
    LW_CHECK_EQ(one.size(), static_cast<std::size_t>(1));
    LW_CHECK_EQ(one[0], static_cast<std::size_t>(1));

    // Zero or less still keeps the nearest; empty gives nothing.
    q.resgate_sorteio_quantos = 0;
    LW_CHECK_EQ(A::RescueCandidates(d, q).size(), static_cast<std::size_t>(1));
    LW_CHECK(A::RescueCandidates({}, q).empty());
}

LW_TEST(Rodada16_RescueReplayDrawsOnlyWithinTheNearestNeighbourhood)
{
    const A::ConsequenceParams params;
    const auto pick_at = [&](const std::vector<float>& distances, float roll) {
        const auto retained = A::RescueCandidates(distances, params);
        std::vector<float> weights;
        for (const auto index : retained) {
            weights.push_back(A::RescueSettlementWeight(distances[index], params.resgate_sorteio_escala_m));
        }
        return retained.at(A::PickWeighted(weights, roll));
    };
    LW_CHECK_EQ(pick_at({ 308.4f, 326.1f, 1197.0f }, 0.527f), 1U);
    const std::vector<float> coast{ 183.4f, 375.0f, 1048.0f };
    LW_CHECK_EQ(pick_at(coast, 0.776f), 1U);
    LW_CHECK_EQ(pick_at(coast, 0.0f), 0U);
    LW_CHECK_EQ(pick_at(coast, 1.0f), 1U);
    LW_CHECK_EQ(pick_at({ 63.9f, 928.0f, 1301.0f }, 0.167f), 0U);
    LW_CHECK_EQ(pick_at({ 172.7f, 987.0f, 1335.0f }, 0.145f), 0U);
    LW_CHECK_EQ(pick_at({ 175.8f, 989.0f, 1335.4f }, 0.809f), 0U);
    LW_CHECK_EQ(pick_at({ 148.9f, 1258.7f }, 0.898f), 0U);
    LW_CHECK_EQ(pick_at({ 2200.0f }, 0.9f), 0U); // remote sole open destination
    LW_CHECK_EQ(pick_at({ 0.0f }, 0.9f), 0U); // already in own settlement
    LW_CHECK_EQ(A::RescueCandidates({ 1490.0f, 1501.0f }, params).size(), 1U);
    // Closed settlements are absent from the eligible index, even when closer.
    LW_CHECK_EQ(pick_at({ 375.0f, 1048.0f }, 0.95f), 0U);
}

// Nearer weighs more: 1 / (1 + d / scale).
LW_TEST(Rodada4b_Rescue_Weights)
{
    LW_CHECK_NEAR(A::RescueSettlementWeight(0.0f, 1000.0f), 1.0f, 1e-6f);
    LW_CHECK_NEAR(A::RescueSettlementWeight(1000.0f, 1000.0f), 0.5f, 1e-6f);
    LW_CHECK_NEAR(A::RescueSettlementWeight(3000.0f, 1000.0f), 0.25f, 1e-6f);
    LW_CHECK(A::RescueSettlementWeight(900.0f, 1000.0f) > A::RescueSettlementWeight(2900.0f, 1000.0f));
    // Scale off: every candidate weighs the same.
    LW_CHECK_NEAR(A::RescueSettlementWeight(2500.0f, 0.0f), 1.0f, 1e-6f);
    LW_CHECK_NEAR(A::RescueSettlementWeight(std::nanf(""), 1000.0f), 1.0f, 1e-6f);
}

// The draw follows the weights: a sweep of the roll over [0, 1) lands on
// each candidate in proportion to its weight. Printed for the MEDIDO.
LW_TEST(Rodada4b_Rescue_PickFollowsWeights)
{
    LW_CHECK_EQ(A::PickWeighted({}, 0.5f), static_cast<std::size_t>(-1));
    LW_CHECK_EQ(A::PickWeighted({ 0.0f, 0.0f }, 0.5f), static_cast<std::size_t>(0));
    LW_CHECK_EQ(A::PickWeighted({ 1.0f, 1.0f }, 0.0f), static_cast<std::size_t>(0));
    LW_CHECK_EQ(A::PickWeighted({ 1.0f, 1.0f }, 0.99f), static_cast<std::size_t>(1));
    LW_CHECK_EQ(A::PickWeighted({ 1.0f, 1.0f }, 1.5f), static_cast<std::size_t>(1));
    LW_CHECK_EQ(A::PickWeighted({ 1.0f, 1.0f }, -1.0f), static_cast<std::size_t>(0));

    const A::ConsequenceParams q;
    const std::vector<float> d{ 900.0f, 2500.0f, 2900.0f };
    std::vector<float> w;
    float total = 0.0f;
    for (float m : d) {
        w.push_back(A::RescueSettlementWeight(m, q.resgate_sorteio_escala_m));
        total += w.back();
    }
    const int n = 100000;
    std::vector<int> hits(d.size(), 0);
    for (int i = 0; i < n; ++i) {
        const float roll = (static_cast<float>(i) + 0.5f) / static_cast<float>(n);
        ++hits[A::PickWeighted(w, roll)];
    }
    for (std::size_t i = 0; i < d.size(); ++i) {
        const float share = static_cast<float>(hits[i]) / static_cast<float>(n);
        std::printf("    [4b draw] d=%.0f m weight=%.4f expected=%.4f swept=%.4f\n", d[i], w[i], w[i] / total, share);
        LW_CHECK_NEAR(share, w[i] / total, 1e-3f);
    }

    // Inside a settlement: an inn at weight 2 among three houses at 1.
    const std::vector<float> rooms{ q.resgate_peso_estalagem, 1.0f, 1.0f, 1.0f };
    std::vector<int> room_hits(rooms.size(), 0);
    for (int i = 0; i < n; ++i) {
        ++room_hits[A::PickWeighted(rooms, (static_cast<float>(i) + 0.5f) / static_cast<float>(n))];
    }
    std::printf("    [4b interior] inn=%.4f houses=%.4f %.4f %.4f\n", room_hits[0] / static_cast<float>(n),
        room_hits[1] / static_cast<float>(n), room_hits[2] / static_cast<float>(n), room_hits[3] / static_cast<float>(n));
    LW_CHECK_NEAR(room_hits[0] / static_cast<float>(n), 0.4f, 1e-3f);
}

// The keyword lists: comma separated, spaces trimmed, blanks dropped.
LW_TEST(Rodada4b_Rescue_KeywordLists)
{
    const A::ConsequenceParams q;
    const auto in = A::SplitKeywordList(q.resgate_interiores);
    LW_CHECK_EQ(in.size(), static_cast<std::size_t>(3));
    LW_CHECK(in[0] == "LocTypeInn");
    LW_CHECK(in[1] == "LocTypeHouse");
    LW_CHECK(in[2] == "LocTypeTemple");
    const auto out = A::SplitKeywordList(q.resgate_interiores_fora);
    // Conserto rodada 10 C (D347): the castle joins the places left out.
    LW_CHECK_EQ(out.size(), static_cast<std::size_t>(5));
    LW_CHECK(out[0] == "LocTypePlayerHouse");
    LW_CHECK(out[3] == "LocTypeDungeon");
    LW_CHECK(out[4] == "LocTypeCastle");
    LW_CHECK(A::SplitKeywordList("").empty());
    LW_CHECK(A::SplitKeywordList(" , ,").empty());
    const auto odd = A::SplitKeywordList("  A,B ,, C ,");
    LW_CHECK_EQ(odd.size(), static_cast<std::size_t>(3));
}

// --- Item 9 (D211): the thermometer widget ---

LW_TEST(Rodada4b_Widget_Text)
{
    LW_CHECK(A::ThermometerWidget(0.0f).text == "0 MILD");
    LW_CHECK_EQ(A::ThermometerWidget(0.0f).side, 0);
    LW_CHECK(A::ThermometerWidget(-10.0f).text == "-10 CHILLY");
    LW_CHECK_EQ(A::ThermometerWidget(-10.0f).side, -1);
    LW_CHECK(A::ThermometerWidget(-30.4f).text == "-30 COLD");
    LW_CHECK(A::ThermometerWidget(-60.0f).text == "-60 FREEZING");
    LW_CHECK(A::ThermometerWidget(-80.0f).text == "-80 BITTER COLD");
    LW_CHECK(A::ThermometerWidget(-120.0f).text == "-120 DEADLY COLD");
    LW_CHECK(A::ThermometerWidget(30.0f).text == "30 WARM");
    LW_CHECK_EQ(A::ThermometerWidget(30.0f).side, 1);
    LW_CHECK(A::ThermometerWidget(60.0f).text == "60 HOT");
    LW_CHECK(A::ThermometerWidget(80.0f).text == "80 SCORCHING");
    LW_CHECK(A::ThermometerWidget(95.0f).text == "95 DEADLY HEAT");
    // The band is the stage table's, one table, no copy of the numbers.
    for (float t = -130.0f; t <= 130.0f; t += 0.5f) {
        LW_CHECK(A::ThermometerWidget(t).band == ClassifyStage(t));
    }
    // Garbage in: neutral, and the clamp holds the text short.
    LW_CHECK(A::ThermometerWidget(std::nanf("")).text == "0 MILD");
    LW_CHECK(A::ThermometerWidget(-1e9f).text == "-999 DEADLY COLD");
}

// Every character any widget text can carry has a glyph in the font.
LW_TEST(Rodada4b_Widget_EveryCharHasGlyph)
{
    LW_CHECK(A::HudGlyph('?') == nullptr);
    LW_CHECK(A::HudGlyph('a') == nullptr);
    int missing = 0;
    for (float t = -1000.0f; t <= 1000.0f; t += 0.5f) {
        for (const char ch : A::ThermometerWidget(t).text) {
            if (!A::HudGlyph(ch)) {
                ++missing;
            }
        }
    }
    LW_CHECK_EQ(missing, 0);
    // No two glyphs for the same character, and only five columns used.
    for (std::size_t i = 0; i < A::kHudFont.size(); ++i) {
        for (std::size_t j = i + 1; j < A::kHudFont.size(); ++j) {
            LW_CHECK(A::kHudFont[i].ch != A::kHudFont[j].ch);
        }
        for (const auto row : A::kHudFont[i].rows) {
            LW_CHECK((row & ~0x1F) == 0);
        }
    }
    std::printf("    [4b widget] samples: '%s' '%s' '%s'\n", A::ThermometerWidget(-62.0f).text.c_str(),
        A::ThermometerWidget(4.0f).text.c_str(), A::ThermometerWidget(55.0f).text.c_str());
}
