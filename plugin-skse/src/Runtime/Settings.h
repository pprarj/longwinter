#pragma once

// Settings.h
// Longwinter - Runtime (D148)
//
// The settings bridge the in-game menus use (Fase 10F D1; the menus are D2):
// reads and writes Longwinter.ini from inside the game, so no setting needs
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

namespace Longwinter::Runtime::Settings
{
    // SKSEPluginLoad: hands the registration to SKSE.
    bool Register();
}
