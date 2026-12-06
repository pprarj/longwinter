// test_mapper_roster.cpp
// The roster of actors other than the player. The case that matters most is
// the first: an actor leaving must be handed back EXACTLY what this mod put
// on it before its entry is dropped. Drop first and the modifier stays on the
// actor - and on an actor value the save keeps, it stays for good, in a save
// no clean test would ever reproduce.

#include "TestFramework.h"

#include "Mapper/ActorRoster.h"

#include <map>
#include <utility>

using namespace Longwinter::Mapper;
using Longwinter::Apply::Axis;

namespace
{
    // A fake world: the total modifier each actor carries on each axis,
    // which only the deltas we write can move.
    struct FakeActors
    {
        std::map<std::pair<std::uint32_t, std::size_t>, float> carried;
        bool reachable = true;
        int writes = 0;

        ActorRoster::RemoveFn Remover()
        {
            return [this](std::uint32_t id, std::size_t slot, float delta) {
                if (!reachable) {
                    return false;
                }
                carried[{ id, slot }] += delta;
                ++writes;
                return true;
            };
        }

        float Carried(std::uint32_t id, Axis axis) { return carried[{ id, static_cast<std::size_t>(axis) }]; }

        // What the tick does when it applies: the ledger step and the write.
        void Apply(RosterEntry& entry, std::uint32_t id, Axis axis, float target)
        {
            carried[{ id, static_cast<std::size_t>(axis) }] += entry.ledgers[static_cast<std::size_t>(axis)].Step(target);
        }
    };
}

LW_TEST(Mapper_Roster_LeavingHandsBackEverything_BeforeTheEntryIsDropped)
{
    ActorRoster roster;
    FakeActors world;
    RosterEntry& entry = roster.Touch(0x1234, ActorTier::Npc, 1);
    world.Apply(entry, 0x1234, Axis::Magicka, -0.37f);
    world.Apply(entry, 0x1234, Axis::Magicka, -0.41f); // the target moved
    LW_CHECK_NEAR(world.Carried(0x1234, Axis::Magicka), -0.41, 1e-6);

    LW_CHECK(roster.Leave(0x1234, world.Remover()));
    LW_CHECK_EQ(world.Carried(0x1234, Axis::Magicka), 0.0f); // exact, not "close"
    LW_CHECK(roster.Find(0x1234) == nullptr);
    LW_CHECK_EQ(world.writes, 1);
}

// An actor that cannot be reached keeps its entry and its ledgers: the debt
// of a removal is remembered until it can be paid.
LW_TEST(Mapper_Roster_UnreachableActor_KeepsItsEntry_UntilTheRemovalLands)
{
    ActorRoster roster;
    FakeActors world;
    RosterEntry& entry = roster.Touch(7, ActorTier::Npc, 1);
    world.Apply(entry, 7, Axis::Magicka, -0.25f);

    world.reachable = false;
    LW_CHECK(!roster.Leave(7, world.Remover()));
    RosterEntry* kept = roster.Find(7);
    LW_CHECK(kept != nullptr);
    if (kept) {
        LW_CHECK_NEAR(kept->ledgers[static_cast<std::size_t>(Axis::Magicka)].Applied(), -0.25, 1e-6);
    }

    // Still unseen at the next sweep, and reachable again: it goes, cleanly.
    world.reachable = true;
    roster.Sweep(2, world.Remover());
    LW_CHECK(roster.Find(7) == nullptr);
    LW_CHECK_EQ(world.Carried(7, Axis::Magicka), 0.0f);
}

// At the end of a tick an NPC nobody saw leaves; a follower out of sight
// stays, frozen - it neither warms nor cools until it is seen again.
LW_TEST(Mapper_Roster_Sweep_UnseenNpcLeaves_UnseenFollowerFreezes)
{
    ActorRoster roster;
    FakeActors world;
    roster.Touch(1, ActorTier::Npc, 1);
    RosterEntry& follower = roster.Touch(2, ActorTier::Follower, 1);
    follower.state.body_temp = -42.0f;
    follower.state.exposure_debt = 17.0f;
    roster.Touch(3, ActorTier::Npc, 1);

    roster.Touch(3, ActorTier::Npc, 2); // only this one is seen in tick 2
    roster.Sweep(2, world.Remover());

    LW_CHECK(roster.Find(1) == nullptr);
    LW_CHECK(roster.Find(3) != nullptr);
    RosterEntry* frozen = roster.Find(2);
    LW_CHECK(frozen != nullptr);
    if (frozen) {
        LW_CHECK_EQ(frozen->state.body_temp, -42.0f);
        LW_CHECK_EQ(frozen->state.exposure_debt, 17.0f);
    }
}

// An NPC carries no state while away: every entry starts neutral, including
// one that left and came back.
LW_TEST(Mapper_Roster_EveryEntryStartsNeutral_EvenOnReturn)
{
    ActorRoster roster;
    FakeActors world;
    RosterEntry& first = roster.Touch(9, ActorTier::Npc, 1);
    first.state.body_temp = -70.0f;
    first.state.frostbite_marker = true;
    roster.Sweep(2, world.Remover()); // not seen: gone

    RosterEntry& back = roster.Touch(9, ActorTier::Npc, 3);
    LW_CHECK_EQ(back.state.body_temp, 0.0f);
    LW_CHECK_EQ(back.state.exposure_debt, 0.0f);
    LW_CHECK(!back.state.frostbite_marker);
    LW_CHECK_EQ(back.state.wetness, 0.0f);
    for (const auto& ledger : back.ledgers) {
        LW_CHECK_EQ(ledger.Applied(), 0.0f);
    }
}

// The ceiling governs who ENTERS, never who is served. Cutting the engine's
// list at N instead would leave the actor past N unvisited - and, since the
// list's order changes from tick to tick, actors would drift in and out of
// service with a modifier left standing.
LW_TEST(Mapper_Roster_Ceiling_LimitsAdmission_NeverService)
{
    ActorRoster roster;
    FakeActors world;
    LW_CHECK(roster.Admit(1, ActorTier::Npc, 1, 2) != nullptr);
    LW_CHECK(roster.Admit(2, ActorTier::Npc, 1, 2) != nullptr);
    LW_CHECK(roster.Admit(3, ActorTier::Npc, 1, 2) == nullptr); // full: no state this tick
    LW_CHECK(roster.Find(3) == nullptr);
    LW_CHECK(roster.Admit(4, ActorTier::Follower, 1, 2) != nullptr); // followers do not count

    // Next tick the engine lists them in another order: the two already in
    // are still served, the waiting one still waits.
    LW_CHECK(roster.Admit(3, ActorTier::Npc, 2, 2) == nullptr);
    LW_CHECK(roster.Admit(2, ActorTier::Npc, 2, 2) != nullptr);
    LW_CHECK(roster.Admit(1, ActorTier::Npc, 2, 2) != nullptr);

    // The ceiling lowered under them (an .ini reload): whoever is in stays
    // served until it leaves.
    LW_CHECK(roster.Admit(1, ActorTier::Npc, 3, 0) != nullptr);
    LW_CHECK(roster.Admit(2, ActorTier::Npc, 3, 0) != nullptr);

    // One leaves; a place opens; the waiting one enters.
    roster.Admit(2, ActorTier::Npc, 4, 2);
    roster.Sweep(4, world.Remover());
    LW_CHECK(roster.Find(1) == nullptr);
    LW_CHECK(roster.Admit(3, ActorTier::Npc, 5, 2) != nullptr);
}

// An actor with a modifier on it drops out of the engine's list: the sweep
// finds it in the ROSTER and hands back exactly what was applied. A sweep
// that walked the engine's list would never meet it again.
LW_TEST(Mapper_Roster_ActorGoneFromTheEngineList_IsSweptToZero)
{
    ActorRoster roster;
    FakeActors world;
    RosterEntry* a = roster.Admit(10, ActorTier::Npc, 1, 40);
    RosterEntry* b = roster.Admit(11, ActorTier::Npc, 1, 40);
    LW_CHECK(a != nullptr && b != nullptr);
    if (a && b) {
        world.Apply(*a, 10, Axis::Magicka, -0.3f);
        world.Apply(*b, 11, Axis::Magicka, -0.2f);
    }
    roster.Admit(11, ActorTier::Npc, 2, 40); // only 11 is still listed
    roster.Sweep(2, world.Remover());
    LW_CHECK(roster.Find(10) == nullptr);
    LW_CHECK_EQ(world.Carried(10, Axis::Magicka), 0.0f);
    LW_CHECK_NEAR(world.Carried(11, Axis::Magicka), -0.2, 1e-6); // the one still near keeps it
}

// The module switched off: every actor, followers too, is handed back what
// this mod put on it - the roster empties, and the world is as before.
LW_TEST(Mapper_Roster_SwitchedOff_EveryoneLeaves_FollowersToo)
{
    ActorRoster roster;
    FakeActors world;
    RosterEntry* npc = roster.Admit(1, ActorTier::Npc, 1, 40);
    RosterEntry* follower = roster.Admit(2, ActorTier::Follower, 1, 40);
    LW_CHECK(npc != nullptr && follower != nullptr);
    if (npc && follower) {
        world.Apply(*npc, 1, Axis::Magicka, -0.3f);
        world.Apply(*follower, 2, Axis::Speed, -12.0f);
        world.Apply(*follower, 2, Axis::WeaponRight, 0.85f);
    }
    roster.LeaveAll(world.Remover());
    LW_CHECK_EQ(roster.Size(), static_cast<std::size_t>(0));
    LW_CHECK_EQ(world.Carried(1, Axis::Magicka), 0.0f);
    LW_CHECK_EQ(world.Carried(2, Axis::Speed), 0.0f);
    LW_CHECK_EQ(world.Carried(2, Axis::WeaponRight), 0.0f);
}

LW_TEST(Mapper_Roster_FollowerAxesExcludeUnmappedPlayerAxes)
{
    constexpr std::array expected{ Axis::Health, Axis::Magicka, Axis::Speed,
        Axis::WeaponRight, Axis::WeaponLeft, Axis::Bow };
    LW_CHECK(kFollowerAxes == expected);
}

LW_TEST(Mapper_Roster_TransientActorKeepsStateAndResumes)
{
    const ActorTickReadiness ready{ true, true, true, true, true };
    LW_CHECK(ready.Ready());
    for (bool ActorTickReadiness::*unavailable : { &ActorTickReadiness::in_high_process,
             &ActorTickReadiness::has_cell, &ActorTickReadiness::has_3d, &ActorTickReadiness::has_actor_base,
             &ActorTickReadiness::has_actor_values }) {
        auto transient = ready;
        transient.*unavailable = false;
        LW_CHECK(!transient.Ready());
    }

    ActorRoster roster;
    FakeActors world;
    for (const ActorTier tier : { ActorTier::Npc, ActorTier::Follower }) {
        auto& first = roster.Touch(7, tier, 1);
        first.state.body_temp = -42.0f;
        world.Apply(first, 7, Axis::Magicka, -0.25f);

        roster.Defer(7, 2);
        roster.Defer(8, 2);
        roster.Sweep(2, world.Remover());
        LW_CHECK_EQ(roster.Size(), 1u);
        LW_CHECK_EQ(world.writes, 0);
        LW_CHECK_EQ(world.Carried(7, Axis::Magicka), -0.25f);

        auto* resumed = roster.Admit(7, tier, 3, 1);
        LW_CHECK(resumed != nullptr);
        if (resumed) {
            LW_CHECK_EQ(resumed->state.body_temp, -42.0f);
            world.Apply(*resumed, 7, Axis::Magicka, -0.5f);
            LW_CHECK_EQ(world.Carried(7, Axis::Magicka), -0.5f);
        }
        roster.Clear();
        world.carried.clear();
    }
}
