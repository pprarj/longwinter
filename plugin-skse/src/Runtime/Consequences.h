#pragma once

// Consequences.h
// Longwinter - Runtime (Fase 4)
//
// Where the thermal output BITES: the pure Apply layer decides what to apply,
// and this module applies it to the player - damage, death, fainting, the
// continuous penalties, the cast time offset - and keeps what must survive a
// save in the plugin's own globals.
//
// Continuous penalties go through one ModifierLedger per actor value, on the
// temporary modifier slot, and only through it: never an ability added and
// removed, which is how a value modifier piles up on the actor. The total of
// every ledger is written to a global each tick, so a load knows what the
// actor already carries.
//
// The three frostbite cures arrive here as game events - the end of a sleep,
// a shrine blessing, a cure disease potion - and each logs its own line when
// it arrives, lit marker or not.

#include "Apply/Consequences.h"
#include "Engine/Thermal/ThermalInput.h"
#include "Engine/Thermal/ThermalOutput.h"
#include "Engine/Thermal/ThermalParams.h"

#include <string>

namespace Longwinter::Runtime::Consequences
{
    // What the state carried over a load.
    struct Restored
    {
        float exposure_debt = 0.0f;
        bool frostbite_marker = false;
    };

    // kDataLoaded: resolve the globals in Longwinter_Core.esp, register the
    // cure event sinks.
    void Initialize();

    // kPostLoadGame / kNewGame: read back what the save carried, reconcile
    // every ledger with the actor, and register the cast time channel with
    // Lodestone (through the Papyrus script). A new game starts clean.
    Restored OnGameLoaded(bool new_game);

    // The parameters for this tick's model, with exposure debt slowing the
    // recovery. Unchanged when the consequences are switched off.
    Engine::Thermal::ThermalParams TickParams(const Engine::Thermal::ThermalParams& params,
        float prev_body_temp,
        float prev_debt);

    // The cure to apply to this tick's INPUT marker - a sleep that ended this
    // tick, or a shrine or potion seen since the last tick. Consumes it.
    Apply::FrostbiteCure TakeCure(bool slept);

    // One tick: evaluate and apply to the player. Returns the dump fields
    // (keys prefixed cq_, lg_ and av_), for the TICK line.
    // D158: after waking from a faint, no new faint for at least this long.
    void HoldFaint(float seconds);

    std::string Apply(RE::PlayerCharacter* player,
        const Engine::Thermal::ThermalInput& input,
        const Engine::Thermal::ThermalOutput& output,
        float delta_seconds);
}
