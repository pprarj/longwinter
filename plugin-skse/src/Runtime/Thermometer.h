#pragma once

// Thermometer.h
// Longwinter - Runtime (D142 B, D147, D251-D255)
//
// The reading, engine side. [Thermometer] bThermometerEnabled (on by default
// since D251) gives the player the lesser power THERM_POWER (0x885 in
// Longwinter_Core.esp, "Read the Elements") and takes it away when off.
// Casting it, or the reading key ([Leitura] iTecla), shows the reading: six
// lines decided by the pure Apply/Reading from the snapshot the last tick
// published. bThermometerAlways still shows the body line from the tick,
// throttled (Apply/Thermometer). The cause messages (D254) step here too.

#include "Apply/Reading.h"

#include <string>
#include <vector>

namespace Longwinter::Runtime::Thermometer
{
    // kDataLoaded: resolves the power and registers the TESSpellCastEvent sink.
    void Initialize();

    // Gives or takes the power to match the .ini. Runs from the first tick
    // after a load or new game, and from any tick where the switch changed.
    void EnsurePower(const char* reason);

    // Conserto rodada 9 A (D308): the reading power from the camp wheel.
    bool PowerHeld();
    void ReadFromWheel();

    // Every tick, after the contract board commits. Off costs one compare.
    void OnTick(float delta_seconds);

    // A load or a new game: the throttle, the trend, the cause lock and the
    // snapshot clear, and the power is re-checked.
    void Reset(const char* reason);

    // --- Fase 13 ---

    // A worn piece covering a zone or the selected outer layer.
    struct PieceInfo
    {
        std::string name;
        float insulation = 0.0f;
        float sealing = 0.0f;
        bool outer_cloak = false;
    };

    // What the last tick read, with the params it was read under, so a
    // reader on another thread (the SMF page) never touches the config.
    struct ReadingSnapshot
    {
        bool valid = false;
        Apply::ReadingInput input;
        Apply::ReadingParams params;
        Apply::ThermometerParams thermometer;
        std::vector<PieceInfo> pieces;
    };

    // The place this tick into the trend window; returns the trend now.
    Apply::PlaceTrend PushPlace(float place, float delta_seconds);

    // The tick publishes; any thread reads a copy.
    void Publish(const Apply::ReadingInput& input, std::vector<PieceInfo> pieces);
    ReadingSnapshot Snapshot();

    // Game thread: shows the reading (box or notifications) and logs READ.
    void ShowReading(const char* asked);

    // Every tick: the causes through the lock; a cause that starts shows
    // once, and every start is logged CAUSE, shown or held back.
    void StepCauses(const Apply::CauseFlags& flags, float delta_seconds, bool stage_spoke);
}
