#pragma once

// Thermometer.h
// Longwinter - Runtime (D142 B, D147)
//
// The optional thermometer, engine side. [Thermometer] bThermometerEnabled
// gives the player the lesser power THERM_POWER (0x885 in
// Longwinter_Core.esp) and takes it away when off. Casting it shows one HUD
// line; bThermometerAlways also shows it from the tick, throttled. The
// reading is the player's entry on the contract board the last tick
// published (Runtime/Contract) - straight from the DLL, never through
// Papyrus. What the line says and when is the pure Apply/Thermometer.

namespace Longwinter::Runtime::Thermometer
{
    // kDataLoaded: resolves the power and registers the TESSpellCastEvent sink.
    void Initialize();

    // Gives or takes the power to match the .ini. Runs from the first tick
    // after a load or new game, and from any tick where the switch changed.
    void EnsurePower(const char* reason);

    // Every tick, after the contract board commits. Off costs one compare.
    void OnTick(float delta_seconds);

    // A load or a new game: the throttle clears and the power is re-checked.
    void Reset(const char* reason);
}
