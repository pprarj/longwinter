#pragma once

// The temperature bar drawn by the DLL (D131 route A, D132, D144). Game
// thread only; the drawing itself happens in a Present hook.
namespace Longwinter::Runtime::Hud
{
    // Arms the Present hook (retried lazily from Update until the swapchain
    // exists). Called only when [Visual] bBarra is on - off, nothing hooks.
    void Install();
    void Update(float bodyTemp, float wetness);
    void Reset();
}
