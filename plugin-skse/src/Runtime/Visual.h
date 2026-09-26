#pragma once

// Visual.h
// Longwinter - Runtime
//
// The engine side of what the player SEES: the stage message on the HUD, the
// screen tint and the camera shake in the deep stages, the fade when the heat
// knocks you down, and the drinking animation on the cold drink. What to show
// is decided in Apply/Visual; this module only draws it, and writes one
// "VISUAL ..." line to the log for every effect it fires or holds back - so a
// run can tell "it did not fire" from "it fired and could not be seen".
//
// Every effect has its own switch in [Visual] and every switch is born off.
// The forms (the tint modifiers, the fade, the idle) are named in the .ini as
// "Plugin.esm|HEX" and resolved on first use, and again whenever the .ini
// changes them.

#include "Engine/Thermal/ThermalOutput.h"

namespace Longwinter::Runtime::Visual
{
    // Every tick, after the thermal output: the message on a stage change,
    // then the tint and the shake for the stage the player is in.
    void OnTick(RE::PlayerCharacter* player, const Engine::Thermal::ThermalOutput& output, float delta_seconds);

    // The heat knocked the player down (Runtime/Consequences).
    void OnFaint();

    // The cold drink reached the player. Safe from any thread: the idle is
    // requested from the main thread, through the task queue.
    void QueueDrink();

    // kPostLoadGame / kNewGame: take the tint off, forget the lock and the
    // shake cadence.
    void Reset(const char* reason);
}
