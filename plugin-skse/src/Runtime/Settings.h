#pragma once

// Settings.h
// Longwinter - Runtime (D148)
//
// The settings bridge the in-game menus use (Fase 10F D1; the menus are D2):
// reads the active preferences and writes Longwinter.user.ini, so no setting needs
// the game closed. Exposed to Papyrus as Native Global functions of the
// internal script LW_Settings - NOT the public contract Longwinter.psc,
// which stays read-only (D140 P7).
//
//   Refresh()                         re-reads the file (the menu calls it when
//                                     it opens: an edit made with the game
//                                     running shows up there)
//   GetString/GetFloat/GetInt/GetBool the value in the file, or the default
//                                     the caller passes when the key is absent
//                                     or unreadable
//   SetString/SetFloat/SetInt/SetBool writes one line (Mapper/IniWriter) and
//                                     asks the config to reload: the next tick
//                                     already runs with the new value
//
// The file is re-read right before every write, so an edit made outside the
// game is never overwritten by an older copy.

//
// The SKSE Menu Framework uses this snapshot and writer. The legacy
// Papyrus bindings still expose the catalog and use the same storage.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Longwinter::Runtime::Settings
{
    // SKSEPluginLoad: hands the registration to SKSE.
    bool Register();

    // The value in the file now, or the default when absent or unreadable.
    std::optional<std::string> Text(std::string_view a_section, std::string_view a_key);
    float FloatOr(std::string_view a_section, std::string_view a_key, float a_default);
    std::int32_t IntOr(std::string_view a_section, std::string_view a_key, std::int32_t a_default);
    bool BoolOr(std::string_view a_section, std::string_view a_key, bool a_default);

    // Writes one key (see Write in the .cpp: in place, re-read first) and
    // asks the config to reload. False when refused or the file failed.
    bool Write(std::string_view a_section, std::string_view a_key, const std::string& a_value);

    enum class ResetResult { Applied, AlreadyDefault, Failed };
    ResetResult ResetToDefaults();

    // Re-reads the file and asks the config to reload (Papyrus Refresh).
    bool Reload();

    // Re-reads the file only when its time stamp changed since the last
    // read or write: an edit made with the game running reaches the menus.
    bool ReloadIfFileChanged();
}
