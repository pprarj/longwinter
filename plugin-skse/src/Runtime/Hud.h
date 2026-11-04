#pragma once

// The temperature bar drawn by the DLL (D131 route A, D132, D144). Game
// thread only; the drawing itself happens in a Present hook.
namespace Longwinter::Runtime::Hud
{
    // Arms the Present hook (retried lazily from Update until the swapchain
    // exists). Called only when [Visual] bBarra is on - off, nothing hooks.
    void Install();
    // D160: the wetness bar marks the level lines (0 = no mark).
    void Update(float bodyTemp, float wetness, float markDamp = 0.0f, float markWet = 0.0f, float markSoaked = 0.0f);
    void Reset();
}
