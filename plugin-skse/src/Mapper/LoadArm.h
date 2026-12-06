#pragma once

// Longwinter - arming the cycle once per load.
//
// The cycle arms on SKSE's kPostLoadGame / kNewGame. On some runtimes those
// messages do not arrive, and the cycle never arms. This decides, from the
// messages that do arrive and from what each frame sees, when to arm: on the
// message, or by a fallback once the player has stood in a loaded cell,
// outside the loading screen and the main menu, for a short grace - and never
// twice in the same load. Pure: no engine header.

namespace Longwinter::Mapper
{
    enum class ArmSource
    {
        None,
        Message,
        Fallback,
    };

    enum class ArmAction
    {
        None,
        Arm,
        AlreadyArmed,
    };

    struct LoadArmGate
    {
        bool armed_this_load = false;
        ArmSource source = ArmSource::None;
        // Real seconds the world has been ready without an arm.
        float ready_seconds = 0.0f;
    };

    // Seconds the world must stay ready before the fallback arms. Long enough
    // that a message sent at the end of the load wins the race.
    inline constexpr float kFallbackGraceSeconds = 2.0f;

    // A new load begins (kPreLoadGame, or the main menu opening): the next
    // arm is allowed again, by message or by fallback.
    void BeginLoad(LoadArmGate& gate);

    // kPostLoadGame or kNewGame arrived. Arm, unless this load is already armed.
    ArmAction OnLoadMessage(LoadArmGate& gate);

    // Once per frame. `world_ready`: the player is in a loaded cell, outside
    // the loading screen and the main menu, with the game not paused.
    // `frame_seconds`: the frame's real time.
    ArmAction OnFrame(LoadArmGate& gate, bool world_ready, float frame_seconds,
        float grace_seconds = kFallbackGraceSeconds);
}
