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
// And the load: the game saves the actor's modifiers AND our globals, and the
// two only agree if the modifier really persisted. ClassifyRestore says what
// the reading on load can tell, and no more.

#include "Apply/ConsequenceParams.h"
#include "Apply/Consequences.h"

#include <cstddef>

namespace Longwinter::Apply
{
    enum class Axis
    {
        Health,
        Magicka,
        Speed,
        WeaponRight,
        WeaponLeft,
        Bow,
        Count
    };

    inline constexpr std::size_t kAxisCount = static_cast<std::size_t>(Axis::Count);

    const char* ToString(Axis axis);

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
        NotPersisted, // the actor carries nothing: start empty, the next tick reapplies
        Ambiguous     // someone else also writes the slot: the reading cannot decide
    };

    const char* ToString(RestoreBranch branch);

    RestoreBranch ClassifyRestore(float saved, float read);

    // The total the ledger restarts with, for a branch. Ambiguous keeps the
    // saved total: the game saves the actor's modifiers with the rest of the
    // actor, and the reading gave no reason to think otherwise.
    float RestoredTotal(RestoreBranch branch, float saved);
}
