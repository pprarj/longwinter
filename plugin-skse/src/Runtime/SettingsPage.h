#pragma once

// SettingsPage.h
// Longwinter - Runtime (D149)
//
// The Longwinter pages in the SKSE Menu Framework Mod Control Panel: one page
// per settings-catalog page (Mapper/SettingsCatalog). Runtime/Settings
// reads and writes Longwinter.user.ini. Without SMF the file still works.
//
// Mechanism after Honest Work's settings page (its D079/D195, read for this
// phase): IsInstalled() gate, SetSection + AddSectionItem, values committed
// when the widget is released rather than on every frame of a drag.

namespace Longwinter::Runtime::SettingsPage
{
    // kDataLoaded: registers the pages when the SMF is installed.
    void Register();

    // True once the pages are in SMF. Retained for the legacy Papyrus bridge.
    bool Active();
}
