#pragma once

// KeyNames.h
// Longwinter - Mapper (pure, D181)
//
// DirectInput key codes by the name a player reads on the keyboard. The ini
// keeps the code (SkyUI's key map writes it); the SKSE Menu Framework page
// showed the bare number in a slider, so it now picks from this list.

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace Longwinter::Mapper
{
    struct KeyName
    {
        std::int32_t code;
        std::string_view name;
    };

    // Every named key, in code order.
    std::span<const KeyName> KeyNames();

    // The name of a code; empty when the code has none here.
    std::string_view KeyNameOf(std::int32_t code);

    inline constexpr int kShortcutKeyMask = 0xFF;
    inline constexpr int kShortcutCtrl = 0x100;
    inline constexpr int kShortcutAlt = 0x200;
    inline constexpr int kShortcutShift = 0x400;
    inline constexpr int kShortcutMax = 0x7FF;

    std::string ShortcutName(int shortcut);
}
