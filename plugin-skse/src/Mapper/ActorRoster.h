#pragma once

// ActorRoster.h
// Longwinter - Mapper (pure)
//
// The thermal state of every actor other than the player, in memory only.
//
// An NPC has no state while it is away from the player: it enters with a
// neutral body the first tick it is seen near, and its entry is dropped when
// it leaves. A follower keeps its entry while out of sight - it neither warms
// nor cools until it is seen again - and a load clears everyone, because the
// save carries none of this.
//
// Each entry owns one ledger per actor value, which is the only way to take
// off exactly what this mod put on (the actor's modifier sums every
// contributor, and ours cannot be recovered by subtraction). Leaving is where
// that goes wrong silently: dropping the entry before its ledgers are emptied
// strands the modifier on the actor, and on an actor value the save keeps it
// stays for good. So the call that drops an entry is the call that hands the
// removal to the runtime - and an entry whose removal did not land is kept.

#include "Apply/ActorAxes.h"
#include "Apply/ModifierLedger.h"
#include "Mapper/ActorTier.h"
#include "Mapper/Assemble.h"

#include <array>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace Longwinter::Mapper
{
    // One ledger per penalty axis, plus one for the carry weight nudge that
    // refreshes movement speed when it is left standing.
    inline constexpr std::size_t kRefreshSlot = Apply::kAxisCount;
    inline constexpr std::size_t kLedgerSlots = Apply::kAxisCount + 1;

    inline constexpr std::array kFollowerAxes{
        Apply::Axis::Health, Apply::Axis::Magicka, Apply::Axis::Speed,
        Apply::Axis::WeaponRight, Apply::Axis::WeaponLeft, Apply::Axis::Bow
    };

    struct ActorTickReadiness
    {
        bool in_high_process;
        bool has_cell;
        bool has_3d;
        bool has_actor_base;
        bool has_actor_values;

        bool Ready() const
        {
            return in_high_process && has_cell && has_3d && has_actor_base && has_actor_values;
        }
    };

    struct RosterEntry
    {
        ActorTier tier = ActorTier::Npc;
        ActorThermalState state; // neutral on entry
        Apply::ConsequenceState consequence;
        std::array<Apply::ModifierLedger, kLedgerSlots> ledgers;
        bool refresh_high = false;
        std::uint64_t last_seen_tick = 0;
    };

    class ActorRoster
    {
    public:
        // Writes one removal delta on one ledger slot of one actor - an axis,
        // or kRefreshSlot for carry weight. Returns false when
        // the actor could not be reached (unloaded, deleted): the entry is then
        // kept with its ledgers intact, to try again later.
        using RemoveFn = std::function<bool(std::uint32_t actor_id, std::size_t slot, float delta)>;

        // The entry for `actor_id`, created neutral if absent. The tier is
        // refreshed every call - an NPC recruited mid-game becomes a follower.
        RosterEntry& Touch(std::uint32_t actor_id, ActorTier tier, std::uint64_t tick);

        // The ceiling governs who ENTERS, never who is served: an actor
        // already in the roster is always touched (and so keeps being served
        // until it leaves), a follower always enters, and a new NPC enters
        // only while fewer than `npc_cap` NPCs are in. The criterion is the
        // order of the calls - the first new NPCs the tick meets take the
        // free places; the rest get no thermal state this tick and try again
        // on the next. Returns nullptr when the actor was not admitted.
        RosterEntry* Admit(std::uint32_t actor_id, ActorTier tier, std::uint64_t tick, int npc_cap);

        RosterEntry* Find(std::uint32_t actor_id);

        // A listed actor can be between updates to its engine state. Keep
        // its existing entry through the sweep and retry from the same state.
        void Defer(std::uint32_t actor_id, std::uint64_t tick);

        // Takes off everything this mod applied to the actor, through
        // `remove`, and drops the entry - only if every non-zero removal
        // landed. Returns true when the entry is gone.
        bool Leave(std::uint32_t actor_id, const RemoveFn& remove);

        // End of a tick: every NPC not seen in `tick` leaves. This walks the
        // ROSTER, not the engine's list: an actor that left high process is
        // no longer in that list to be found, and the roster is the only
        // record of whom this mod owes a removal. Followers stay,
        // frozen, until they are seen again. Entries kept by a failed removal
        // are retried on every sweep.
        void Sweep(std::uint64_t tick, const RemoveFn& remove);

        // The module switched off: everyone leaves, followers included, and
        // takes back what this mod put on them. Entries whose removal did not
        // land stay, and are retried on the next call.
        void LeaveAll(const RemoveFn& remove);

        // A load or a new game: the actors carry what the save kept, and
        // this mod remembers none of it. Forgets without emitting anything.
        void Clear() { _entries.clear(); }

        std::size_t Size() const { return _entries.size(); }
        int NpcCount() const;

    private:
        std::unordered_map<std::uint32_t, RosterEntry> _entries;
    };
}
