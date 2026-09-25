#pragma once

// ActorTier.h
// Longwinter - Mapper (pure)
//
// Who the cold reaches, and how. The runtime reads a few facts off each actor
// the tick meets and this decides, with no engine header, so the bench can
// prove every filter bites:
//
//   Player   - the full model, through its own path. Never handled as an NPC,
//              even when the engine lists the player among the high actors.
//   Follower - a recruited teammate: the full model, with bleedout as the
//              ceiling instead of death.
//   Npc      - a person near the player, in high process: the NPC table.
//   Ignored  - everything else. Creatures above all: the engine uses one
//              class for people and animals, so without the person test a
//              bear or a horse would enter the system by omission.

#include <string>
#include <vector>

namespace Longwinter::Mapper
{
    enum class ActorTier
    {
        Player,
        Follower,
        Npc,
        Ignored
    };

    const char* ToString(ActorTier tier);

    // The race keyword the game gives to people - every playable race, their
    // children and the named NPC races - and never to animals or monsters.
    inline constexpr const char* kPersonRaceKeyword = "ActorTypeNPC";

    // True when the race keywords (editor IDs) mark a person.
    bool IsPerson(const std::vector<std::string>& race_keyword_editor_ids);

    struct ActorFacts
    {
        bool is_player = false;
        bool is_person = false;       // IsPerson over the race keywords
        bool in_high_process = false; // the actor's process level is high
        bool is_teammate = false;     // recruited by the player
        bool is_dead = false;
        bool is_disabled = false;
    };

    ActorTier Classify(const ActorFacts& facts);
}
