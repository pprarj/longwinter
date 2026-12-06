#pragma once

namespace Longwinter::Runtime::HeatIdle
{
    // The pose layer writes rotations into the third-person graph's final output.
    // Its lifetime and all actor queries are owned by the player's update thread.
    void ConfigureBoot(bool stationary, bool moving);
    bool BootEnabled();
    bool BootEnabled(bool moving);
    bool Active();
    bool Moving();
    bool Begin(RE::PlayerCharacter* player, bool moving = false);
    bool Matches(RE::PlayerCharacter* player);
    void Advance(float seconds);
    void InterruptForInput();
    void Stop(const char* reason);
    void CollectRetired();
}
