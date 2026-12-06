// test_apply_axes.cpp
// Fase 4, Etapa B - from a penalty to the value each actor value modifier
// carries, and what the load can tell about a saved ledger.
//
// The runtime only reads the actor and writes the delta; every rule that
// decides the NUMBER lives here, so it runs on the bench.

#include "TestFramework.h"

#include "Apply/ActorAxes.h"
#include "Apply/ModifierLedger.h"

#include <cmath>
#include <limits>

using namespace Longwinter::Apply;

namespace
{
    bool Near(float a, float b, float eps = 1e-5f)
    {
        return std::fabs(a - b) <= eps;
    }
}

// No penalty, no modifier - on every axis, whatever the actor reads.
LW_TEST(Axes_NoPenalty_TargetsZeroEverywhere)
{
    const Consequences none;
    const ConsequenceParams params;
    AxisReading reading{ 100.0f, 100.0f, 0.0f };
    for (std::size_t i = 0; i < kAxisCount; ++i) {
        LW_CHECK_EQ(AxisTarget(static_cast<Axis>(i), none, reading, params), 0.0f);
    }
    // The melee rule has a jump at the resting 0 (0 and 1 are the same
    // speed): with no penalty it must NOT write the 1.
    AxisReading resting{ 0.0f, 0.0f, 0.0f };
    LW_CHECK_EQ(AxisTarget(Axis::WeaponRight, none, resting, params), 0.0f);
}

// Health, magicka and speed take a fraction of their BASE, and only the base:
// the current value carries our own modifier and would feed the penalty back.
LW_TEST(Axes_BaseScaledAxes_FractionOfBase)
{
    Consequences c;
    c.frostbite_health_penalty = 0.15f;
    c.magicka_regen_penalty = 0.5f;
    c.volume.movimento = 0.16f;
    const ConsequenceParams params;

    LW_CHECK(Near(AxisTarget(Axis::Health, c, { 250.0f, 212.5f, -37.5f }, params), -37.5f));
    LW_CHECK(Near(AxisTarget(Axis::Magicka, c, { 100.0f, 50.0f, -50.0f }, params), -50.0f));
    LW_CHECK(Near(AxisTarget(Axis::Speed, c, { 100.0f, 100.0f, 0.0f }, params), -16.0f));
    // Same target whatever the current total reads: other effects moving the
    // total do not move what is ours.
    LW_CHECK(Near(AxisTarget(Axis::Speed, c, { 100.0f, 130.0f, -16.0f }, params), -16.0f));
    // A base that is not positive has nothing to take a fraction of.
    LW_CHECK_EQ(AxisTarget(Axis::Magicka, c, { 0.0f, 0.0f, 0.0f }, params), 0.0f);
    LW_CHECK_EQ(AxisTarget(Axis::Speed, c, { -5.0f, 0.0f, 0.0f }, params), 0.0f);
}

// The melee multipliers rest at 0, and 0 swings at normal speed: the target
// brings the EFFECTIVE multiplier to (1 - penalty).
LW_TEST(Axes_WeaponSpeed_ZeroIsNeutral)
{
    Consequences c;
    c.volume.velocidade_ataque_corpo_a_corpo = 0.2f;
    const ConsequenceParams params;

    // Resting at 0, nothing of ours yet: write 0.8, which is 80% speed.
    LW_CHECK(Near(AxisTarget(Axis::WeaponRight, c, { 0.0f, 0.0f, 0.0f }, params), 0.8f));
    // Ours already applied: the actor reads 0.8, and the target stays 0.8.
    LW_CHECK(Near(AxisTarget(Axis::WeaponLeft, c, { 0.0f, 0.8f, 0.8f }, params), 0.8f));
    // Someone else set it to 1.3: we take 20% of that.
    LW_CHECK(Near(AxisTarget(Axis::WeaponRight, c, { 0.0f, 1.3f, 0.0f }, params), 1.04f - 1.3f));

    // Walking the ledger with the rule converges and stays: the effective
    // multiplier of the total is 0.8 on every step.
    ModifierLedger ledger;
    float engine = 0.0f;
    for (int step = 0; step < 5; ++step) {
        engine += ledger.Step(AxisTarget(Axis::WeaponRight, c, { 0.0f, engine, ledger.Applied() }, params));
        LW_CHECK(Near(engine, 0.8f));
    }
    engine += ledger.Zero();
    LW_CHECK_EQ(engine, 0.0f);
}

// The bow bonus rests at 0 with no base: the configured scale sets the size.
LW_TEST(Axes_Bow_UsesConfiguredScale)
{
    Consequences c;
    c.volume.tempo_de_puxar_arco = 0.16f;
    ConsequenceParams params;
    LW_CHECK(Near(AxisTarget(Axis::Bow, c, { 0.0f, 0.0f, 0.0f }, params), -0.16f));
    params.arco_escala = 50.0f;
    LW_CHECK(Near(AxisTarget(Axis::Bow, c, { 0.0f, 0.0f, 0.0f }, params), -8.0f));
    params.arco_escala = -3.0f;
    LW_CHECK_EQ(AxisTarget(Axis::Bow, c, { 0.0f, 0.0f, 0.0f }, params), 0.0f);
}

// Nothing that reaches the actor can be NaN or infinite.
LW_TEST(Axes_NonFinite_NeverReachesTheActor)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    Consequences c;
    c.frostbite_health_penalty = nan;
    c.magicka_regen_penalty = 0.5f;
    c.volume.movimento = inf;
    c.volume.velocidade_ataque_corpo_a_corpo = 0.3f;
    c.volume.tempo_de_puxar_arco = 0.2f;
    ConsequenceParams params;
    params.arco_escala = nan;
    const AxisReading readings[] = { { nan, nan, nan }, { inf, -inf, 0.0f }, { 100.0f, nan, 0.0f } };
    for (const auto& reading : readings) {
        for (std::size_t i = 0; i < kAxisCount; ++i) {
            const Axis axis = static_cast<Axis>(i);
            LW_CHECK(std::isfinite(AxisTarget(axis, c, reading, params)));
            LW_CHECK(std::isfinite(AxisMinStep(axis, reading, params)));
            LW_CHECK(AxisMinStep(axis, reading, params) >= 0.0f);
        }
    }
}

// The write step follows the axis scale: 0.2 point of 100 speed, 0.002 of a
// multiplier of 1.
LW_TEST(Axes_MinStep_FollowsTheScale)
{
    const ConsequenceParams params;
    LW_CHECK(Near(AxisMinStep(Axis::Speed, { 100.0f, 100.0f, 0.0f }, params), 0.2f));
    LW_CHECK(Near(AxisMinStep(Axis::WeaponRight, { 0.0f, 0.0f, 0.0f }, params), 0.002f));
    LW_CHECK(Near(AxisMinStep(Axis::Bow, { 0.0f, 0.0f, 0.0f }, params), 0.002f));
}

// The load: what the actor carries now, against what our global saved.
LW_TEST(Axes_Restore_ThreeBranchesAndNothing)
{
    const ModifierPersistence u = ModifierPersistence::Unmeasured;
    // Nothing saved: nothing to reconcile, whatever the slot reads.
    LW_CHECK(ClassifyRestore(0.0f, 0.0f, u) == RestoreBranch::Nothing);
    LW_CHECK(ClassifyRestore(0.0f, 25.0f, u) == RestoreBranch::Nothing);
    // The actor carries exactly what we saved: it persisted.
    LW_CHECK(ClassifyRestore(-16.0f, -16.0f, u) == RestoreBranch::Persisted);
    LW_CHECK(ClassifyRestore(-16.0f, -16.00001f, u) == RestoreBranch::Persisted);
    // The actor carries nothing: the modifier did not survive the save.
    LW_CHECK(ClassifyRestore(-16.0f, 0.0f, u) == RestoreBranch::NotPersisted);
    // Something else in the slot: the reading cannot decide.
    LW_CHECK(ClassifyRestore(-16.0f, 34.0f, u) == RestoreBranch::Ambiguous);
    LW_CHECK(ClassifyRestore(-16.0f, -40.0f, u) == RestoreBranch::Ambiguous);

    LW_CHECK_EQ(RestoredTotal(RestoreBranch::Persisted, -16.0f), -16.0f);
    LW_CHECK_EQ(RestoredTotal(RestoreBranch::Ambiguous, -16.0f), -16.0f);
    LW_CHECK_EQ(RestoredTotal(RestoreBranch::NotPersisted, -16.0f), -16.0f); // D201: written back
    LW_CHECK_EQ(ReappliedOnRestore(RestoreBranch::NotPersisted, -16.0f), -16.0f);
    LW_CHECK_EQ(ReappliedOnRestore(RestoreBranch::Persisted, -16.0f), 0.0f);
    LW_CHECK_EQ(ReappliedOnRestore(RestoreBranch::Ambiguous, -16.0f), 0.0f);
    LW_CHECK_EQ(ReappliedOnRestore(RestoreBranch::Nothing, -16.0f), 0.0f);
    LW_CHECK_EQ(RestoredTotal(RestoreBranch::Nothing, -16.0f), 0.0f);
}

// The two outcomes of a save, walked through a ledger and an "engine" float:
// both converge back to the target, and zeroing leaves the slot clean.
LW_TEST(Axes_Restore_ConvergesWhetherOrNotTheModifierPersisted)
{
    const float target = -16.0f;
    for (const bool persisted : { true, false }) {
        // Before the save: the ledger put the target on the engine.
        ModifierLedger before;
        float engine = 0.0f;
        engine += before.Step(target);
        const float saved = before.Applied();

        // The load: the engine kept the modifier or lost it.
        if (!persisted) {
            engine = 0.0f;
        }
        ModifierLedger after;
        const RestoreBranch branch =
            ClassifyRestore(saved, engine, persisted ? ModifierPersistence::Persists : ModifierPersistence::Lost);
        LW_CHECK(branch == (persisted ? RestoreBranch::Persisted : RestoreBranch::NotPersisted));
        after.Adopt(RestoredTotal(branch, saved));
        // D201: the load itself puts the saved modifier back.
        engine += ReappliedOnRestore(branch, saved);
        LW_CHECK_EQ(engine, target);

        // The next tick: the engine carries the target, not twice it, not 0.
        engine += after.Step(target);
        LW_CHECK_EQ(engine, target);
        engine += after.Zero();
        LW_CHECK_EQ(engine, 0.0f);
    }
}

// Which axes the save keeps, as measured in game: health and nothing else of
// the penalty axes; magicka regeneration was never measured.
LW_TEST(Axes_Persistence_MeasuredTable)
{
    LW_CHECK(AxisPersistence(Axis::Health) == ModifierPersistence::Persists);
    LW_CHECK(AxisPersistence(Axis::Speed) == ModifierPersistence::Lost);
    LW_CHECK(AxisPersistence(Axis::WeaponRight) == ModifierPersistence::Lost);
    LW_CHECK(AxisPersistence(Axis::WeaponLeft) == ModifierPersistence::Lost);
    LW_CHECK(AxisPersistence(Axis::Bow) == ModifierPersistence::Lost);
    LW_CHECK(AxisPersistence(Axis::Magicka) == ModifierPersistence::Unmeasured);
}

// The case the suite lacked: a third party (a potion, another mod) shares the
// slot at load. On an axis the load drops, what the actor carries is theirs
// alone - ours must be re-applied and, later, removed without touching
// theirs. On an axis the save keeps, the same reading means ours is still
// there. Both walk back to "only the third party" once the target is 0.
LW_TEST(Axes_Restore_ThirdPartyInTheSlot_FollowsTheAxisPersistence)
{
    const float target = -14.0f;
    const float theirs = 30.0f;
    for (const bool keeps : { true, false }) {
        ModifierLedger before;
        float engine = theirs;
        engine += before.Step(target);
        const float saved = before.Applied();

        // The load: the axis keeps ours, or drops ours and keeps theirs.
        if (!keeps) {
            engine = theirs;
        }
        const ModifierPersistence persistence = keeps ? ModifierPersistence::Persists : ModifierPersistence::Lost;
        const RestoreBranch branch = ClassifyRestore(saved, engine, persistence);
        LW_CHECK(branch == (keeps ? RestoreBranch::Ambiguous : RestoreBranch::NotPersisted));
        ModifierLedger after;
        after.Adopt(RestoredTotal(branch, saved));
        engine += ReappliedOnRestore(branch, saved); // D201
        LW_CHECK_EQ(engine, theirs + target);

        // The next tick holds theirs plus our target; zeroing leaves theirs.
        engine += after.Step(target);
        LW_CHECK_EQ(engine, theirs + target);
        engine += after.Zero();
        LW_CHECK_EQ(engine, theirs);
    }
}

// What the lost axis would do without the measurement: the reading alone is
// Ambiguous, the ledger adopts a total the actor does not carry, and zeroing
// then removes what was never applied - the residue the table prevents.
LW_TEST(Axes_Restore_ThirdPartyInTheSlot_UnmeasuredLeavesResidueOnALostAxis)
{
    const float target = -14.0f;
    const float theirs = 30.0f;
    ModifierLedger before;
    float engine = theirs;
    engine += before.Step(target);
    const float saved = before.Applied();

    engine = theirs; // the load dropped ours
    const RestoreBranch branch = ClassifyRestore(saved, engine, ModifierPersistence::Unmeasured);
    LW_CHECK(branch == RestoreBranch::Ambiguous);
    ModifierLedger after;
    after.Adopt(RestoredTotal(branch, saved));
    engine += after.Step(target);
    LW_CHECK_EQ(engine, theirs); // our penalty is missing
    engine += after.Zero();
    LW_CHECK_EQ(engine, theirs - target); // and +14 that nobody asked for
}
