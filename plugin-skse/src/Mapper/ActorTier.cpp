#include "Mapper/ActorTier.h"

#include <algorithm>

namespace Longwinter::Mapper
{
    const char* ToString(ActorTier tier)
    {
        switch (tier) {
        case ActorTier::Player:
            return "Player";
        case ActorTier::Follower:
            return "Follower";
        case ActorTier::Npc:
            return "Npc";
        default:
            return "Ignored";
        }
    }

    bool IsPerson(const std::vector<std::string>& race_keyword_editor_ids)
    {
        return std::ranges::find(race_keyword_editor_ids, std::string(kPersonRaceKeyword)) != race_keyword_editor_ids.end();
    }

    ActorTier Classify(const ActorFacts& facts)
    {
        if (facts.is_player) {
            return ActorTier::Player;
        }
        if (facts.is_dead || facts.is_disabled) {
            return ActorTier::Ignored;
        }
        // A creature stays out even when it follows the player - a dog or a
        // horse is not a companion the cold was designed for.
        if (!facts.is_person) {
            return ActorTier::Ignored;
        }
        if (facts.is_teammate) {
            return ActorTier::Follower;
        }
        // Away from the player an NPC carries no thermal state at all.
        if (!facts.in_high_process) {
            return ActorTier::Ignored;
        }
        return ActorTier::Npc;
    }
}
