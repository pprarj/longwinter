#pragma once

#include "Mapper/KeyNames.h"

#include <atomic>
#include <chrono>
#include <Windows.h>

namespace Longwinter::Runtime::Shortcut
{
    inline std::atomic<std::chrono::steady_clock::duration::rep> capture_until = 0;

    inline bool Capturing()
    {
        return capture_until.load() > std::chrono::steady_clock::now().time_since_epoch().count();
    }

    inline int Modifiers()
    {
        return ((GetAsyncKeyState(VK_CONTROL) & 0x8000) ? Mapper::kShortcutCtrl : 0) |
            ((GetAsyncKeyState(VK_MENU) & 0x8000) ? Mapper::kShortcutAlt : 0) |
            ((GetAsyncKeyState(VK_SHIFT) & 0x8000) ? Mapper::kShortcutShift : 0);
    }

    inline bool Match(int shortcut, int code)
    {
        return code > 0 && code <= Mapper::kShortcutKeyMask && (code | Modifiers()) == shortcut && !Capturing();
    }
}
