#pragma once

// ActorAxes.h
// Longwinter - Apply (pure application layer)
//
// Turns the continuous penalties of a Consequences into the VALUE each actor
// value modifier should carry - the target a ModifierLedger then steps to.
// The runtime reads the actor (base value, current total, what our ledger
// holds) and hands the numbers in; nothing here touches the game.
//
// One actor value per axis, and the scale of each is part of its rule:
//   Health       - frostbite: a fraction of the PERMANENT health goes away
//                  from the maximum (never read back through our own
//                  modifier, so the penalty does not feed on itself).
//   Magicka      - the regeneration multiplier: a fraction of its base.
//   Speed        - the movement multiplier: a fraction of its base.
//   WeaponRight / WeaponLeft - the melee speed multipliers. Their resting
//                  value is 0 and the game swings at normal speed there, so
//                  0 behaves as 1; the target is the difference that brings
//                  the effective multiplier to (1 - penalty).
//   Bow          - the draw speed bonus rests at 0 and has no base to scale
//                  from; the penalty is multiplied by a configured scale.
//
// And the load: the game saves our globals always, and the actor's temporary
// modifier only on SOME actor values - measured in game, per axis (see
// AxisPersistence). ClassifyRestore says what the reading on load can tell,
// plus what that measurement already told.

#include "Apply/ConsequenceParams.h"
#include "Apply/Consequences.h"

#include <cstddef>

namespace Longwinter::Apply
{
    enum class Axis
    {
        Health,
        Magicka,
        Stamina,
        Speed,
        WeaponRight,
        WeaponLeft,
        Bow,
        HealRate, // D164
        // D256: the skills, in skill points (the stage and frostbite).
        OneHanded,
        TwoHanded,
        Archery,
        Block,
        Alteration,
        Conjuration,
        Destruction,
        Illusion,
        Restoration,
        Lockpicking,
        Pickpocket,
        Sneak,
        Speech,
        Count
    };

    inline constexpr std::size_t kAxisCount = static_cast<std::size_t>(Axis::Count);

    const char* ToString(Axis axis);

    // D256: true for the skill axes (OneHanded to Speech).
    bool IsSkillAxis(Axis axis);

    // D256: the skill points the stage and frostbite take from a skill axis
    // (0 on any other axis).
    float SkillPoints(Axis axis, const Consequences& consequences);

    // D256: the modifier that takes `points` from a skill that is worth
    // `without_ours` before our modifier - never below zero, so a skill at 5
    // loses 5 and not 30.
    float SkillTarget(float points, float without_ours);

    // D256: true for the skill axes (OneHanded to Speech).
    bool IsSkillAxis(Axis axis);

    // D256: the skill points the stage and frostbite take from a skill axis
    // (0 on any other axis).
    float SkillPoints(Axis axis, const Consequences& consequences);

    // D256: the modifier that takes `points` from a skill that is worth
    // `without_ours` before our modifier - never below zero, so a skill at 5
    // loses 5 and not 30.
    float SkillTarget(float points, float without_ours);

    // D256: true for the skill axes (OneHanded to Speech).
    bool IsSkillAxis(Axis axis);

    // D256: the skill points the stage and frostbite take from a skill axis
    // (0 on any other axis).
    float SkillPoints(Axis axis, const Consequences& consequences);

    // D256: the modifier that takes `points` from a skill that is worth
    // `without_ours` before our modifier - never below zero, so a skill at 5
    // loses 5 and not 30.
    float SkillTarget(float points, float without_ours);

    // What the runtime read from the actor for one axis.
    struct AxisReading
    {
        float base = 0.0f;    // base value - permanent value for Health
        float current = 0.0f; // the total the game uses now, ours included
        float ours = 0.0f;    // what our ledger has applied (ModifierLedger::Applied)
    };

    // The modifier value this mod should hold on `axis`. Always finite; 0
    // when the penalty is 0.
    float AxisTarget(Axis axis, const Consequences& consequences, const AxisReading& reading, const ConsequenceParams& params);

    // The smallest change worth a write on `axis`, from the passo_minimo
    // fraction and the axis scale. Never negative.
    float AxisMinStep(Axis axis, const AxisReading& reading, const ConsequenceParams& params);

    // What the load can tell about one ledger, comparing the total saved in
    // our global with the modifier the actor carries now (same slot).
    enum class RestoreBranch
    {
        Nothing,      // nothing was saved: the ledger starts empty
        Persisted,    // the actor carries what we saved: keep the saved total
        NotPersisted, // the actor lost ours: reapply the saved total at once (D201)
        Ambiguous     // someone else also writes the slot: the reading cannot decide
    };

    const char* ToString(RestoreBranch branch);

    // Whether the game keeps what we wrote in an actor value's TEMPORARY
    // modifier across a save and a load. This is a MEASURED premise, not a
    // guess: a clean save with our modifiers set (health -15, carry weight
    // +0.01, speed -14, both weapon speeds +0.86, bow draw -0.14), loaded
    // twice in the same run - health and carry weight came back, the
    // speed, weapon and bow axes came back at 0. Magicka regeneration was 0
    // in that save, so it was never measured.
    enum class ModifierPersistence
    {
        Persists,   // measured: the save keeps it
        Lost,       // measured: the load drops it
        Unmeasured  // nobody measured it
    };

    const char* ToString(ModifierPersistence persistence);

    ModifierPersistence AxisPersistence(Axis axis);

    // The branch for one ledger. With someone else in the slot the reading
    // alone cannot tell ours apart (Ambiguous) - unless the axis is known to
    // drop our modifier on load: then whatever the actor carries is someone
    // else's, and ours is gone (NotPersisted).
    RestoreBranch ClassifyRestore(float saved, float read, ModifierPersistence persistence);

    // The total the ledger restarts with, for a branch. NotPersisted keeps
    // the saved total too, because the load writes it back (D201,
    // ReappliedOnRestore). Ambiguous keeps the
    // saved total: it only remains on an axis that persists or was never
    // measured, and there the reading gave no reason to think ours was lost.
    // Adopting 0 instead is not the safe side - on an axis that did persist
    // the actor keeps ours, and the next tick would apply the target again
    // on top of it.
    float RestoredTotal(RestoreBranch branch, float saved);

    // D201: what the load writes back on the actor so the modifier is the
    // one the save recorded - the saved total when the actor lost ours
    // (NotPersisted), 0 otherwise. Before D201 the ledger restarted at 0 and
    // the next tick (3 s later) reapplied it from the stage of that tick.
    float ReappliedOnRestore(RestoreBranch branch, float saved);
}
