// test_mapper_actor_tier.cpp
// Who the cold reaches. Each filter has a case that fails the day someone
// deletes it: a creature slipping in changes the balance of the wilds without
// a single other test noticing.

#include "TestFramework.h"

#include "Mapper/ActorTier.h"

using namespace Longwinter::Mapper;

namespace
{
    ActorFacts Villager()
    {
        ActorFacts facts;
        facts.is_person = true;
        facts.in_high_process = true;
        return facts;
    }
}

LW_TEST(Mapper_ActorTier_PersonNearThePlayer_IsAnNpc)
{
    LW_CHECK(Classify(Villager()) == ActorTier::Npc);
}

// The engine gives people and animals the same class: a bear in high process
// is exactly a villager with a different race.
LW_TEST(Mapper_ActorTier_Creature_IsIgnored_EvenInHighProcess)
{
    ActorFacts bear = Villager();
    bear.is_person = false;
    LW_CHECK(Classify(bear) == ActorTier::Ignored);

    // A creature following the player stays out too.
    ActorFacts dog = bear;
    dog.is_teammate = true;
    LW_CHECK(Classify(dog) == ActorTier::Ignored);
}

// An NPC away from the player carries no thermal state at all.
LW_TEST(Mapper_ActorTier_NpcOutsideHighProcess_IsIgnored)
{
    ActorFacts far = Villager();
    far.in_high_process = false;
    LW_CHECK(Classify(far) == ActorTier::Ignored);
}

// The engine may list the player among the high actors: the NPC loop must
// never treat it as one, or the player would be harvested twice a tick.
LW_TEST(Mapper_ActorTier_Player_IsNeverAnNpc)
{
    ActorFacts player = Villager();
    player.is_player = true;
    LW_CHECK(Classify(player) == ActorTier::Player);
    player.is_teammate = true;
    LW_CHECK(Classify(player) == ActorTier::Player);
}

// A recruited follower gets the full model wherever it stands.
LW_TEST(Mapper_ActorTier_Teammate_IsAFollower_InOrOutOfHighProcess)
{
    ActorFacts follower = Villager();
    follower.is_teammate = true;
    LW_CHECK(Classify(follower) == ActorTier::Follower);
    follower.in_high_process = false;
    LW_CHECK(Classify(follower) == ActorTier::Follower);
}

LW_TEST(Mapper_ActorTier_DeadOrDisabled_IsIgnored)
{
    ActorFacts dead = Villager();
    dead.is_dead = true;
    LW_CHECK(Classify(dead) == ActorTier::Ignored);
    dead.is_teammate = true;
    LW_CHECK(Classify(dead) == ActorTier::Ignored);

    ActorFacts disabled = Villager();
    disabled.is_disabled = true;
    LW_CHECK(Classify(disabled) == ActorTier::Ignored);
}

// The person test reads the race keyword by editor ID, the same way the
// vampire keyword is read.
LW_TEST(Mapper_ActorTier_IsPerson_ByTheRaceKeyword)
{
    LW_CHECK(IsPerson({ "ActorTypeNPC" }));
    LW_CHECK(IsPerson({ "Vampire", "ActorTypeNPC" }));
    LW_CHECK(!IsPerson({ "ActorTypeAnimal" }));
    LW_CHECK(!IsPerson({ "ActorTypeCreature", "ActorTypeDwarven" }));
    LW_CHECK(!IsPerson({}));
}
