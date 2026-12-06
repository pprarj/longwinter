#pragma once

#include "Apply/Thermometer.h"

#include <string>
#include <string_view>

// The temperature bar drawn by the DLL (D131 route A, D132, D144). Game
// thread only; the drawing itself happens in a Present hook.
namespace Longwinter::Runtime::Hud
{
    // Arms the Present hook (retried lazily from Update until the swapchain
    // exists). Shared by the bars, widgets and the warm-hands prompt.
    void Install();
    // D160: the wetness bar marks the level lines (0 = no mark).
    void Update(float bodyTemp, float wetness, float markDamp = 0.0f, float markWet = 0.0f, float markSoaked = 0.0f);
    void Reset();
    // D211: the thermometer widget - the place temperature and its band word,
    // drawn beside the bar in its own box. `side` -1 cold, 0 mild, +1 hot.
    // Off: nothing is drawn. Hidden with the bar (menus, load, black).
    void UpdateWidget(bool on, const std::string& text, int side, const Apply::ThermometerParams& params);
    // D224: the body widget - the body temperature and its stage's word, in
    // a box like the thermometer's, below or beside it ([Thermometer]
    // iBodyWidgetPlace). Off: nothing is drawn. Hides with the bar.
    void UpdateBodyWidget(bool on, const std::string& text, int side, const Apply::ThermometerParams& params);
    void UpdateContextPrompt(bool on, std::string_view binding = {}, std::string_view action = "STOP WARMING HANDS");
    // D235: the widget places straight from a settings write, on any
    // thread, without waiting for the tick a menu holds. Places only: the
    // switches and the text stay with the tick.
    void SetPlacement(const Apply::ThermometerParams& params);
    // D190: the rescue's black screen and the fade back from it - no bar.
    void SetBlackout(bool on);
}
