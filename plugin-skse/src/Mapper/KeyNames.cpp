#include "Mapper/KeyNames.h"

#include <array>

namespace Longwinter::Mapper
{
    std::string ShortcutName(int shortcut)
    {
        const int code = shortcut & kShortcutKeyMask;
        if (code == 0) {
            return "No key";
        }
        std::string label;
        if (shortcut & kShortcutCtrl) {
            label += "Ctrl+";
        }
        if (shortcut & kShortcutAlt) {
            label += "Alt+";
        }
        if (shortcut & kShortcutShift) {
            label += "Shift+";
        }
        const auto key = KeyNameOf(code);
        label += key.empty() ? "Key " + std::to_string(code) : std::string(key);
        return label;
    }

    namespace
    {
        // DirectInput scan codes (dinput.h DIK_*), the numbers the ini and
        // SkyUI's key map write.
        constexpr std::array kKeys = {
            KeyName{ 1, "Escape" },
            KeyName{ 2, "1" },
            KeyName{ 3, "2" },
            KeyName{ 4, "3" },
            KeyName{ 5, "4" },
            KeyName{ 6, "5" },
            KeyName{ 7, "6" },
            KeyName{ 8, "7" },
            KeyName{ 9, "8" },
            KeyName{ 10, "9" },
            KeyName{ 11, "0" },
            KeyName{ 12, "-" },
            KeyName{ 13, "=" },
            KeyName{ 14, "Backspace" },
            KeyName{ 15, "Tab" },
            KeyName{ 16, "Q" },
            KeyName{ 17, "W" },
            KeyName{ 18, "E" },
            KeyName{ 19, "R" },
            KeyName{ 20, "T" },
            KeyName{ 21, "Y" },
            KeyName{ 22, "U" },
            KeyName{ 23, "I" },
            KeyName{ 24, "O" },
            KeyName{ 25, "P" },
            KeyName{ 26, "[" },
            KeyName{ 27, "]" },
            KeyName{ 28, "Enter" },
            KeyName{ 29, "Left Ctrl" },
            KeyName{ 30, "A" },
            KeyName{ 31, "S" },
            KeyName{ 32, "D" },
            KeyName{ 33, "F" },
            KeyName{ 34, "G" },
            KeyName{ 35, "H" },
            KeyName{ 36, "J" },
            KeyName{ 37, "K" },
            KeyName{ 38, "L" },
            KeyName{ 39, ";" },
            KeyName{ 40, "'" },
            KeyName{ 41, "`" },
            KeyName{ 42, "Left Shift" },
            KeyName{ 43, "\\" },
            KeyName{ 44, "Z" },
            KeyName{ 45, "X" },
            KeyName{ 46, "C" },
            KeyName{ 47, "V" },
            KeyName{ 48, "B" },
            KeyName{ 49, "N" },
            KeyName{ 50, "M" },
            KeyName{ 51, "," },
            KeyName{ 52, "." },
            KeyName{ 53, "/" },
            KeyName{ 54, "Right Shift" },
            KeyName{ 55, "Num *" },
            KeyName{ 56, "Left Alt" },
            KeyName{ 57, "Space" },
            KeyName{ 58, "Caps Lock" },
            KeyName{ 59, "F1" },
            KeyName{ 60, "F2" },
            KeyName{ 61, "F3" },
            KeyName{ 62, "F4" },
            KeyName{ 63, "F5" },
            KeyName{ 64, "F6" },
            KeyName{ 65, "F7" },
            KeyName{ 66, "F8" },
            KeyName{ 67, "F9" },
            KeyName{ 68, "F10" },
            KeyName{ 69, "Num Lock" },
            KeyName{ 70, "Scroll Lock" },
            KeyName{ 71, "Num 7" },
            KeyName{ 72, "Num 8" },
            KeyName{ 73, "Num 9" },
            KeyName{ 74, "Num -" },
            KeyName{ 75, "Num 4" },
            KeyName{ 76, "Num 5" },
            KeyName{ 77, "Num 6" },
            KeyName{ 78, "Num +" },
            KeyName{ 79, "Num 1" },
            KeyName{ 80, "Num 2" },
            KeyName{ 81, "Num 3" },
            KeyName{ 82, "Num 0" },
            KeyName{ 83, "Num ." },
            KeyName{ 87, "F11" },
            KeyName{ 88, "F12" },
            KeyName{ 156, "Num Enter" },
            KeyName{ 157, "Right Ctrl" },
            KeyName{ 181, "Num /" },
            KeyName{ 183, "Print Screen" },
            KeyName{ 184, "Right Alt" },
            KeyName{ 197, "Pause" },
            KeyName{ 199, "Home" },
            KeyName{ 200, "Up" },
            KeyName{ 201, "Page Up" },
            KeyName{ 203, "Left" },
            KeyName{ 205, "Right" },
            KeyName{ 207, "End" },
            KeyName{ 208, "Down" },
            KeyName{ 209, "Page Down" },
            KeyName{ 210, "Insert" },
            KeyName{ 211, "Delete" },
        };
    }

    std::span<const KeyName> KeyNames()
    {
        return kKeys;
    }

    std::string_view KeyNameOf(std::int32_t code)
    {
        for (const auto& key : kKeys) {
            if (key.code == code) {
                return key.name;
            }
        }
        return {};
    }
}
