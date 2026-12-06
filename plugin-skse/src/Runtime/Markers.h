#pragma once
// Markers.h
// Longwinter - Runtime
//
// D220: the three marker abilities (feels cold, feels hot, soaked) on the
// player, as Apply::StepMarkers decides. They are hidden effects - no icon,
// no text, nothing applied - for other mods to read with HasMagicEffect.

#include "Apply/Markers.h"

namespace RE
{
    class PlayerCharacter;
}

namespace Longwinter::Runtime::Markers
{
    // Step the markers and carry the abilities that are on. Idempotent:
    // called every tick, it also reconciles what a save brought back.
    void OnTick(RE::PlayerCharacter* player, const Apply::MarkerInput& in);

    // Forget the last state (game loaded); the next tick reconciles the
    // abilities the save brought back.
    void Reset();
}
