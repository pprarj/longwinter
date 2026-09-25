#pragma once

// NpcConsequences.h
// Longwinter - Apply (pure)
//
// What the cold does to an NPC near the player - a separate table, and the
// difference is the point. An NPC never takes cold damage and never dies of
// it, at any level: otherwise the cold would be the player's best weapon -
// wait a few days, then walk out and loot. So the NPC table is not "the
// player's, milder"; it is built from nothing, and only what is listed here
// reaches the actor.
//
// What reaches it today is the magicka regeneration penalty and nothing else.
// The movement, melee and bow penalties come from the BULK of clothing, not
// from temperature, and on an NPC they would slow an armoured guard at noon.
// Faint, frostbite and the cast-time offset stay out too: a knocked-down or
// weakened NPC is loot, and the cast-time channel belongs to the player.
//
// That makes the NPC's cold nearly invisible - on purpose. This layer builds
// the state and applies it; the visual module is what will make it seen.

#include "Apply/ConsequenceParams.h"
#include "Apply/Consequences.h"
#include "Engine/Thermal/ThermalOutput.h"

namespace Longwinter::Apply
{
    // The same Consequences shape as the player's, so a reader can compare
    // them field by field - every field other than the magicka penalty is
    // zero, false or "Nenhuma", in every stage and at every level.
    Consequences EvaluateNpc(const Engine::Thermal::ThermalOutput& output,
        const ConsequenceInput& input,
        const ConsequenceParams& params);
}
