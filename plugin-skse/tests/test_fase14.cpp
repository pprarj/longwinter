// test_fase14.cpp
// Longwinter - Fase 14 (frio no corpo).
//
// The stage skills (D256): the table per stage, the level's multiplier, the
// text, the floor at zero and the fight that does not hold them back.
// Frostbite by body part (D257): the draw with fixed rolls and a fixed seed,
// the interval, accumulation and the ceiling, healing, the cures, the faint,
// the vampire, the transformation, the penalties and how the axes compose
// them, and the save (global values there and back). Beside the freeze of
// D064 (D258). The blackout in first person (D260).

#include "TestFramework.h"

#include "Apply/ActorAxes.h"
#include "Apply/Consequences.h"
#include "Apply/Faint.h"
#include "Apply/Frostbite.h"
#include "Apply/StageEffect.h"
#include "Engine/Thermal/ThermalOutput.h"
#include "Mapper/Clothing.h"

#include <cmath>
#include <limits>
#include <random>
#include <string>
#include <vector>

namespace
{
    namespace A = Longwinter::Apply;
    namespace E = Longwinter::Engine::Thermal;
    namespace M = Longwinter::Mapper;

    A::Consequences At(E::Stage stage, float body, E::Difficulty difficulty = E::Difficulty::Intermediario, bool combat = false)
    {
        E::ThermalOutput out;
        out.stage = stage;
        out.body_temp = body;
        A::ConsequenceInput in;
        in.difficulty = difficulty;
        in.in_combat = combat;
        A::ConsequenceParams params;
        A::ConsequenceState state;
        state.faint_cooldown = 1000.0f;
        return A::Evaluate(out, in, params, state);
    }

    bool Has(const std::string& text, const char* piece)
    {
        return text.find(piece) != std::string::npos;
    }

    A::FrostbiteInput Deep(float dt = 60.0f)
    {
        A::FrostbiteInput in;
        in.body_temp = -80.0f;
        in.delta_seconds = dt;
        return in;
    }

    constexpr std::size_t kHead = static_cast<std::size_t>(A::BodyPart::Cabeca);
    constexpr std::size_t kBody = static_cast<std::size_t>(A::BodyPart::Corpo);
    constexpr std::size_t kHands = static_cast<std::size_t>(A::BodyPart::Maos);
    constexpr std::size_t kFeet = static_cast<std::size_t>(A::BodyPart::Pes);
}

// D256: the table, from the defaults (Frostfall's levels read as ours).
LW_TEST(Fase14_StageTable_Defaults)
{
    const A::Consequences fresco = At(E::Stage::Fresco, -10.0f);
    LW_CHECK_EQ(fresco.stage_skills.combat, 0.0f);
    LW_CHECK_EQ(fresco.health_regen_penalty, 0.0f);

    const A::Consequences cold = At(E::Stage::ComFrio, -30.0f);
    LW_CHECK_NEAR(cold.health_regen_penalty, 0.10f, 1e-6f);
    LW_CHECK_EQ(cold.stage_skills.combat, 0.0f);

    const A::Consequences freezing = At(E::Stage::Congelando, -60.0f);
    LW_CHECK_EQ(freezing.health_regen_penalty, 1.0f); // D233 unchanged
    LW_CHECK_EQ(freezing.stage_skills.combat, 10.0f);
    LW_CHECK_EQ(freezing.stage_skills.magic, 10.0f);
    LW_CHECK_EQ(freezing.stage_skills.thievery, 30.0f);
    LW_CHECK_EQ(freezing.stage_skills.sneak, 0.0f);
    LW_CHECK_EQ(freezing.stage_skills.speech, 0.0f);

    const A::Consequences hypo = At(E::Stage::Hipotermia, -80.0f);
    LW_CHECK_EQ(hypo.stage_skills.combat, 30.0f);
    LW_CHECK_EQ(hypo.stage_skills.thievery, 60.0f);
    LW_CHECK_EQ(hypo.stage_skills.sneak, 30.0f);
    LW_CHECK_EQ(hypo.stage_skills.speech, 30.0f);

    const A::Consequences dying = At(E::Stage::Morte, -95.0f);
    LW_CHECK_EQ(dying.stage_skills.combat, 60.0f);
    LW_CHECK_EQ(dying.stage_skills.thievery, 100.0f);
    LW_CHECK_EQ(dying.stage_skills.sneak, 60.0f);

    // The heat side takes no skill.
    LW_CHECK_EQ(At(E::Stage::Desmaio, 95.0f).stage_skills.combat, 0.0f);
}

// D256: the level's multiplier (Basico 0.5, Realista 1.5).
LW_TEST(Fase14_StageTable_LevelScales)
{
    LW_CHECK_NEAR(At(E::Stage::Congelando, -60.0f, E::Difficulty::Basico).stage_skills.combat, 5.0f, 1e-5f);
    LW_CHECK_NEAR(At(E::Stage::Congelando, -60.0f, E::Difficulty::Realista).stage_skills.thievery, 45.0f, 1e-4f);
}

// D256: a fight holds back the slowness and the regeneration (D205), never
// the skills.
LW_TEST(Fase14_StageSkills_KeptInAFight)
{
    const A::Consequences fight = At(E::Stage::Hipotermia, -80.0f, E::Difficulty::Intermediario, true);
    LW_CHECK(fight.combat_suspended);
    LW_CHECK_EQ(fight.thermal_slowness, 0.0f);
    LW_CHECK_EQ(fight.stage_skills.combat, 30.0f);
}

// D256: the skill axes take points, never below zero.
LW_TEST(Fase14_SkillAxes_PointsAndFloor)
{
    LW_CHECK_EQ(A::SkillTarget(30.0f, 100.0f), -30.0f);
    LW_CHECK_EQ(A::SkillTarget(30.0f, 5.0f), -5.0f);
    LW_CHECK_EQ(A::SkillTarget(30.0f, -4.0f), 0.0f);
    LW_CHECK_EQ(A::SkillTarget(std::numeric_limits<float>::quiet_NaN(), 50.0f), 0.0f);

    A::Consequences c = At(E::Stage::Hipotermia, -80.0f);
    const A::ConsequenceParams params;
    // Lockpicking 15 with our -5 already on: worth 15 without us, loses 15.
    const A::AxisReading lock{ 15.0f, 10.0f, -5.0f };
    LW_CHECK_EQ(A::AxisTarget(A::Axis::Lockpicking, c, lock, params), -15.0f);
    const A::AxisReading strong{ 80.0f, 80.0f, 0.0f };
    LW_CHECK_EQ(A::AxisTarget(A::Axis::OneHanded, c, strong, params), -30.0f);
    LW_CHECK_EQ(A::AxisTarget(A::Axis::Restoration, c, strong, params), -30.0f);
    LW_CHECK_EQ(A::AxisTarget(A::Axis::Speech, c, strong, params), -30.0f);
    for (std::size_t i = 0; i < A::kAxisCount; ++i) {
        const auto axis = static_cast<A::Axis>(i);
        LW_CHECK(A::IsSkillAxis(axis) == (axis >= A::Axis::OneHanded));
    }
}

// D256: the stage text tells each new loss.
LW_TEST(Fase14_StageText_TellsTheSkills)
{
    const A::ConsequenceParams params;
    const auto hypo = A::StageEffectText(E::Stage::Hipotermia, At(E::Stage::Hipotermia, -80.0f), params, E::Difficulty::Intermediario);
    LW_CHECK(Has(hypo, "Your combat and magic skills are 30 lower."));
    LW_CHECK(Has(hypo, "Lockpicking and Pickpocket are 60 lower."));
    LW_CHECK(Has(hypo, "Sneak and Speech are 30 lower."));
    const auto cold = A::StageEffectText(E::Stage::ComFrio, At(E::Stage::ComFrio, -30.0f), params, E::Difficulty::Intermediario);
    LW_CHECK(Has(cold, "Health recovers 10% slower."));
    LW_CHECK(!Has(cold, "skills"));
}

// D257: one draw with fixed rolls - a bare part under the chance is hit, a
// bare part over it is not, a covered part never.
LW_TEST(Fase14_Frost_DrawFixedRolls)
{
    const A::ConsequenceParams params;
    A::FrostbiteState state;
    A::FrostbiteInput in = Deep();
    in.covered = { true, false, true, false };
    in.rolls = { 0.0f, 0.05f, 0.0f, 0.5f };
    const auto events = A::StepFrostbite(state, in, params);
    LW_CHECK_EQ(events.size(), static_cast<std::size_t>(1));
    LW_CHECK(events[0].kind == A::FrostEventKind::Hit);
    LW_CHECK(events[0].part == A::BodyPart::Corpo);
    LW_CHECK_EQ(events[0].before, 0);
    LW_CHECK_EQ(events[0].after, 1);
    LW_CHECK_NEAR(events[0].chance, 0.10f, 1e-6f);
    LW_CHECK_EQ(state.grade[kBody], 1);
    LW_CHECK_EQ(state.grade[kHead] + state.grade[kHands] + state.grade[kFeet], 0);
    LW_CHECK_EQ(state.heal_left[kBody], params.ulceracao_cura_segundos);
}

// D257: a fixed seed gives the same story twice; covered parts never, the
// ceiling always holds.
LW_TEST(Fase14_Frost_FixedSeed)
{
    const A::ConsequenceParams params;
    const auto run = [&params]() {
        std::mt19937 rng(14);
        std::uniform_real_distribution<float> u(0.0f, 1.0f);
        A::FrostbiteState state;
        int hits = 0;
        for (int draw = 0; draw < 40; ++draw) {
            A::FrostbiteInput in = Deep();
            in.covered = { false, false, true, false };
            for (auto& r : in.rolls) {
                r = u(rng);
            }
            hits += static_cast<int>(A::StepFrostbite(state, in, params).size());
            for (const int g : state.grade) {
                LW_CHECK(g >= 0 && g <= A::FrostbiteCap(params));
            }
            LW_CHECK_EQ(state.grade[kHands], 0);
        }
        return std::pair{ state.grade, hits };
    };
    const auto first = run();
    const auto second = run();
    LW_CHECK(first.first == second.first);
    LW_CHECK_EQ(first.second, second.second);
    LW_CHECK(first.second > 0); // 40 draws at 0.10 on three bare parts
}

// D257: a draw every interval of deep cold; out of it the clock starts over.
LW_TEST(Fase14_Frost_Interval)
{
    const A::ConsequenceParams params;
    A::FrostbiteState state;
    A::FrostbiteInput in = Deep(3.0f);
    in.rolls = { 0.0f, 0.0f, 0.0f, 0.0f };
    for (int tick = 0; tick < 19; ++tick) {
        LW_CHECK(A::StepFrostbite(state, in, params).empty()); // 57 s
    }
    LW_CHECK_EQ(A::StepFrostbite(state, in, params).size(), static_cast<std::size_t>(4)); // 60 s
    // Shallower than the threshold: no draw, and the clock starts over.
    A::FrostbiteState fresh;
    A::FrostbiteInput shallow = in;
    shallow.body_temp = -60.0f;
    for (int tick = 0; tick < 40; ++tick) {
        LW_CHECK(A::StepFrostbite(fresh, shallow, params).empty());
    }
    LW_CHECK_EQ(fresh.roll_clock, 0.0f);
}

// D257: cumulative, one grade per hit, up to the ceiling.
LW_TEST(Fase14_Frost_AccumulatesToTheCeiling)
{
    A::ConsequenceParams params;
    A::FrostbiteState state;
    A::FrostbiteInput in = Deep();
    in.covered = { true, true, false, true };
    in.rolls = { 0.0f, 0.0f, 0.0f, 0.0f };
    for (int draw = 1; draw <= 3; ++draw) {
        const auto e = A::StepFrostbite(state, in, params);
        LW_CHECK_EQ(e.size(), static_cast<std::size_t>(1));
        LW_CHECK_EQ(state.grade[kHands], draw);
    }
    LW_CHECK(A::StepFrostbite(state, in, params).empty());
    LW_CHECK_EQ(state.grade[kHands], 3);
    params.ulceracao_teto = 0; // a ceiling under 1 is 1
    LW_CHECK_EQ(A::FrostbiteCap(params), 1);
}

// D257: warmth heals a grade per period; in the cold the clock waits.
LW_TEST(Fase14_Frost_HealsInWarmth)
{
    const A::ConsequenceParams params;
    A::FrostbiteState state;
    state.grade[kFeet] = 2;
    state.heal_left[kFeet] = 300.0f;
    A::FrostbiteInput cold;
    cold.body_temp = -40.0f; // Cold: no draw, no healing
    cold.delta_seconds = 200.0f;
    LW_CHECK(A::StepFrostbite(state, cold, params).empty());
    LW_CHECK_EQ(state.heal_left[kFeet], 300.0f);
    A::FrostbiteInput warm;
    warm.body_temp = -10.0f;
    warm.delta_seconds = 200.0f;
    LW_CHECK(A::StepFrostbite(state, warm, params).empty());
    const auto e = A::StepFrostbite(state, warm, params);
    LW_CHECK_EQ(e.size(), static_cast<std::size_t>(1));
    LW_CHECK(e[0].kind == A::FrostEventKind::Heal);
    LW_CHECK_EQ(state.grade[kFeet], 1);
    LW_CHECK_EQ(state.heal_left[kFeet], 300.0f);
    warm.delta_seconds = 300.0f;
    A::StepFrostbite(state, warm, params);
    LW_CHECK_EQ(state.grade[kFeet], 0);
    LW_CHECK_EQ(state.heal_left[kFeet], 0.0f);
}

// D257, D258: the three cures of D083 heal every part, and the freeze of
// D064 with them - the same cures, two conditions.
LW_TEST(Fase14_Frost_CuresAndTheFreeze)
{
    A::FrostbiteState state;
    state.grade = { 1, 2, 3, 1 };
    LW_CHECK(A::CureFrostbite(state, A::FrostbiteCure::Nenhuma).empty());
    LW_CHECK_EQ(state.grade[kHands], 3);
    for (const auto cure : { A::FrostbiteCure::Cama, A::FrostbiteCure::Templo, A::FrostbiteCure::Pocao }) {
        A::FrostbiteState s = state;
        LW_CHECK_EQ(A::CureFrostbite(s, cure).size(), static_cast<std::size_t>(4));
        for (const int g : s.grade) {
            LW_CHECK_EQ(g, 0);
        }
        LW_CHECK(!A::NextFrostbiteMarker(true, cure));
    }
    // Side by side: the freeze takes maximum health, the parts take theirs.
    E::ThermalOutput out;
    out.stage = E::Stage::Fresco;
    out.body_temp = -10.0f;
    out.frostbite_marker = true;
    A::ConsequenceInput in;
    in.frostbite_grades = { 0, 1, 0, 1 };
    A::ConsequenceState cs;
    const A::ConsequenceParams params;
    const A::Consequences c = A::Evaluate(out, in, params, cs);
    LW_CHECK_NEAR(c.frostbite_health_penalty, 0.15f, 1e-6f);
    LW_CHECK_NEAR(c.frostbite.regen, 0.15f, 1e-6f);
    LW_CHECK_NEAR(c.frostbite.speed, 0.10f, 1e-6f);
    LW_CHECK_EQ(c.frostbite.skills.sneak, 10.0f);
    // A part healed by warmth leaves the freeze where it was.
    in.frostbite_grades = {};
    LW_CHECK_NEAR(A::Evaluate(out, in, params, cs).frostbite_health_penalty, 0.15f, 1e-6f);
}

// D257: the faint draws once, among the bare parts - all four when none is.
LW_TEST(Fase14_Frost_Rescue)
{
    const A::ConsequenceParams params;
    const std::array<bool, 4> bare_feet{ true, true, true, false };
    A::FrostbiteState state;
    LW_CHECK(A::RescueFrostbite(state, bare_feet, false, 0.6f, 0.0f, params).empty()); // over 0.5
    LW_CHECK(A::RescueFrostbite(state, bare_feet, true, 0.0f, 0.0f, params).empty());  // vampire
    auto e = A::RescueFrostbite(state, bare_feet, false, 0.4f, 0.9f, params);
    LW_CHECK_EQ(e.size(), static_cast<std::size_t>(1));
    LW_CHECK(e[0].kind == A::FrostEventKind::Rescue);
    LW_CHECK(e[0].part == A::BodyPart::Pes);
    const std::array<bool, 4> all_covered{ true, true, true, true };
    A::FrostbiteState other;
    e = A::RescueFrostbite(other, all_covered, false, 0.0f, 0.99f, params);
    LW_CHECK_EQ(e.size(), static_cast<std::size_t>(1));
    LW_CHECK(e[0].part == A::BodyPart::Pes); // the last of four
    e = A::RescueFrostbite(other, all_covered, false, 0.0f, 0.0f, params);
    LW_CHECK(e[0].part == A::BodyPart::Cabeca);
}

// D257: a vampire is never drawn; a transformation freezes draw and healing.
LW_TEST(Fase14_Frost_VampireAndTransformed)
{
    const A::ConsequenceParams params;
    A::FrostbiteState state;
    A::FrostbiteInput in = Deep();
    in.immune = true;
    LW_CHECK(A::StepFrostbite(state, in, params).empty());
    in.immune = false;
    in.frozen = true;
    state.grade[kBody] = 1;
    state.heal_left[kBody] = 10.0f;
    LW_CHECK(A::StepFrostbite(state, in, params).empty());
    in.body_temp = 0.0f;
    LW_CHECK(A::StepFrostbite(state, in, params).empty());
    LW_CHECK_EQ(state.grade[kBody], 1);
    LW_CHECK_EQ(state.heal_left[kBody], 10.0f);
}

// D257: the penalties per grade, and the axes composing them with the stage.
LW_TEST(Fase14_Frost_PenaltiesAndAxes)
{
    const A::ConsequenceParams params;
    const A::FrostbitePenalty p = A::FrostbitePenaltyOf({ 1, 2, 2, 3 }, params, 1.0f);
    LW_CHECK_EQ(p.skills.speech, 10.0f);
    LW_CHECK_EQ(p.skills.magic, 10.0f);
    LW_CHECK_NEAR(p.regen, 0.30f, 1e-6f);
    LW_CHECK_EQ(p.skills.combat, 20.0f);
    LW_CHECK_EQ(p.skills.thievery, 40.0f);
    LW_CHECK_NEAR(p.bow, 0.10f, 1e-6f);
    LW_CHECK_NEAR(p.cast_seconds, 0.30f, 1e-6f);
    LW_CHECK_NEAR(p.speed, 0.30f, 1e-6f);
    LW_CHECK_EQ(p.skills.sneak, 30.0f);
    LW_CHECK_NEAR(A::FrostbitePenaltyOf({ 0, 1, 0, 0 }, params, 0.5f).regen, 0.075f, 1e-6f);

    A::Consequences c;
    c.thermal_slowness = 0.5f;
    c.frostbite.speed = 0.1f;
    c.magicka_regen_penalty = 0.5f;
    c.frostbite.regen = 0.5f;
    c.frostbite.skills.combat = 20.0f;
    c.stage_skills.combat = 30.0f;
    const A::AxisReading hundred{ 100.0f, 100.0f, 0.0f };
    LW_CHECK_NEAR(A::AxisTarget(A::Axis::Speed, c, hundred, params), -55.0f, 1e-3f);
    LW_CHECK_NEAR(A::AxisTarget(A::Axis::Magicka, c, hundred, params), -75.0f, 1e-3f);
    LW_CHECK_NEAR(A::AxisTarget(A::Axis::Stamina, c, hundred, params), -50.0f, 1e-3f);
    LW_CHECK_NEAR(A::AxisTarget(A::Axis::Archery, c, hundred, params), -50.0f, 1e-3f);
}

// D257: the save carries grades and heal clocks in globals - there and back,
// and a global out of range comes back inside it.
LW_TEST(Fase14_Frost_SaveRoundTrip)
{
    const A::ConsequenceParams params;
    A::FrostbiteState before;
    before.grade = { 1, 0, 3, 2 };
    before.heal_left = { 120.0f, 0.0f, 300.0f, 50.0f };
    std::array<float, 4> grade_glob{};
    std::array<float, 4> heal_glob{};
    for (std::size_t i = 0; i < 4; ++i) {
        grade_glob[i] = static_cast<float>(before.grade[i]);
        heal_glob[i] = before.heal_left[i];
    }
    const A::FrostbiteState after = A::RestoreFrostbite(grade_glob, heal_glob, params);
    LW_CHECK(after.grade == before.grade);
    LW_CHECK(after.heal_left == before.heal_left);
    LW_CHECK_EQ(after.roll_clock, 0.0f);

    const float nan = std::numeric_limits<float>::quiet_NaN();
    const A::FrostbiteState odd = A::RestoreFrostbite({ 7.0f, -1.0f, nan, 1.4f }, { 10.0f, 10.0f, 10.0f, 9999.0f }, params);
    LW_CHECK_EQ(odd.grade[kHead], 3);
    LW_CHECK_EQ(odd.grade[kBody], 0);
    LW_CHECK_EQ(odd.heal_left[kBody], 0.0f);
    LW_CHECK_EQ(odd.grade[kHands], 0);
    LW_CHECK_EQ(odd.grade[kFeet], 1);
    LW_CHECK_EQ(odd.heal_left[kFeet], 300.0f);
}

// D257: the text of each part tells the grade, the loss and the cure.
LW_TEST(Fase14_Frost_PartText)
{
    const A::ConsequenceParams params;
    LW_CHECK(A::FrostbitePartText(A::BodyPart::Maos, 0, params, E::Difficulty::Intermediario).empty());
    const auto hands = A::FrostbitePartText(A::BodyPart::Maos, 2, params, E::Difficulty::Intermediario);
    LW_CHECK(Has(hands, "Grade 2 of 3."));
    LW_CHECK(Has(hands, "Your combat skills are 20 lower."));
    LW_CHECK(Has(hands, "Lockpicking and Pickpocket are 40 lower."));
    LW_CHECK(Has(hands, "Bows draw 10% slower."));
    LW_CHECK(Has(hands, "Spells take 0.3 s longer to cast."));
    LW_CHECK(Has(hands, "every 5 minutes"));
    LW_CHECK(Has(hands, "a bed, a shrine or a cure disease potion"));
    LW_CHECK(Has(A::FrostbitePartText(A::BodyPart::Corpo, 1, params, E::Difficulty::Intermediario),
        "Health, magicka and stamina recover 15% slower."));
    LW_CHECK(Has(A::FrostbitePartText(A::BodyPart::Cabeca, 1, params, E::Difficulty::Intermediario), "Speech is 10 lower."));
    LW_CHECK(Has(A::FrostbitePartText(A::BodyPart::Pes, 1, params, E::Difficulty::Intermediario), "You move 10% slower."));
}

// D257: the parts the clothing covers, by slot.
LW_TEST(Fase14_CoveredZones)
{
    M::ClothingPiece shirt;
    shirt.slot_mask = 4 | 8; // body and hands
    M::ClothingPiece hood;
    hood.slot_mask = 2; // hair
    const auto covered = M::CoveredZones({ shirt, hood });
    LW_CHECK(covered[kHead]);
    LW_CHECK(covered[kBody]);
    LW_CHECK(covered[kHands]);
    LW_CHECK(!covered[kFeet]);
    const auto naked = M::CoveredZones({});
    LW_CHECK(!naked[0] && !naked[1] && !naked[2] && !naked[3]);
}

// D260: first person fades to black over fBlackout; third person, or the
// switch off, keeps the fall of D162.
LW_TEST(Fase14_Blackout_FirstPerson)
{
    A::ConsequenceParams params;
    const A::FaintTimes third = A::FaintTimesOf(params, false);
    const A::FaintTimes comparison = A::FaintTimesOf(params, false, true);
    LW_CHECK(comparison.blackout);
    LW_CHECK_EQ(comparison.black_start, third.fall);
    LW_CHECK_EQ(comparison.black, third.black);
    LW_CHECK_EQ(comparison.fade_in, third.fade_in);
    LW_CHECK(!third.blackout);
    LW_CHECK_EQ(third.fall, A::FaintTimesOf(params).fall);
    LW_CHECK_EQ(third.black_start, A::FaintTimesOf(params).black_start);
    const A::FaintTimes first = A::FaintTimesOf(params, true);
    LW_CHECK(first.blackout);
    LW_CHECK_EQ(first.fall, 3.0f);
    LW_CHECK_EQ(first.black_start, 3.0f);
    LW_CHECK_EQ(first.black, third.black);
    params.resgate_blackout_segundos = 100.0f;
    LW_CHECK_EQ(A::FaintTimesOf(params, true).fall, 15.0f);
    params.resgate_blackout_primeira_pessoa = false;
    LW_CHECK(!A::FaintTimesOf(params, true).blackout);
}
