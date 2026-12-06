#pragma once

// SettingsPage.h
// Longwinter - Runtime (D149)
//
// The Longwinter pages in the SKSE Menu Framework Mod Control Panel: one page
// per settings-catalog page (Mapper/SettingsCatalog), the same keys the
// SkyUI MCM shows, read and written through Runtime/Settings - so a change
// in either menu, or in the ini with the game running, shows up in the
// other. The SMF is OPTIONAL: without it the plugin logs one line and the
// MCM and the ini stay the way to change settings.
//
// Mechanism after Honest Work's settings page (its D079/D195, read for this
// phase): IsInstalled() gate, SetSection + AddSectionItem, values committed
// when the widget is released rather than on every frame of a drag.

namespace Longwinter::Runtime::SettingsPage
{
    // kDataLoaded: registers the pages when the SMF is installed.
    void Register();

    // D180: true once the pages are in the SMF. The MCM asks this (through
    // LW_Settings.MenuFrameworkActive) and leaves SkyUI's list, so the
    // player meets one menu, not the same pages twice. Any thread.
    bool Active();
}
