#pragma once

// FollowerConsequences.h
// Longwinter - Apply (pure)
//
// What the cold does to a recruited follower: the player's table, with two
// changes and for two different reasons.
//
// 1. Bleedout is the ceiling. Wherever the player's table would kill, the
//    follower goes DOWN instead - and never dies of the cold. A companion has
//    little say over where the player leads it, and lethality is paid for
//    with agency.
//
// 2. Nothing the save would keep is held on the follower. This mod remembers
//    a follower only in memory, and a load forgets it; a modifier still
//    standing on an actor value the save keeps would outlive that memory and
//    stay on the actor for good. So the frostbite penalty on maximum health,
//    held for as long as the marker is lit, is left out. The damage is not a
//    modifier - it heals on its own - and stays. What the player sees, the
//    follower falling in the blizzard, is whole; what goes is a sequel, not
//    the bite. The known way to make terminal frostbite bite a follower, if
//    it is ever wanted, is to scale the DAMAGE, not the maximum.
//
// The cast-time offset stays out as well: its channel belongs to the player.

#include "Apply/ConsequenceParams.h"
#include "Apply/Consequences.h"
#include "Engine/Thermal/ThermalOutput.h"

namespace Longwinter::Apply
{
    struct FollowerConsequences
    {
        // The player's shape, with `kill` always false and the frostbite
        // penalty and the cast-time offset always 0.
        Consequences consequences;
        // Where the player would have died: take the follower to bleedout.
        bool down = false;
    };

    FollowerConsequences EvaluateFollower(const Engine::Thermal::ThermalOutput& output,
        const ConsequenceInput& input,
        const ConsequenceParams& params,
        ConsequenceState& state);
}
