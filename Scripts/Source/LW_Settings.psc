Scriptname LW_Settings Hidden
{Internal settings bridge of Longwinter: reads and writes Longwinter.ini through the DLL, so no setting needs the game closed. NOT part of the public contract - other mods read Longwinter.psc, which stays read-only.}

; Every function is answered by Longwinter.dll. Without the DLL they are
; unbound: the VM logs an error and returns the type's default.

; Re-reads Longwinter.ini from disk. Call it when the menu opens, so an
; edit made with the game running shows up. False if the file is missing.
Bool Function Refresh() Global Native

; The value in the file, or asDefault when the key is absent or unreadable.
String Function GetString(String asSection, String asKey, String asDefault) Global Native
Float Function GetFloat(String asSection, String asKey, Float afDefault) Global Native
Int Function GetInt(String asSection, String asKey, Int aiDefault) Global Native
Bool Function GetBool(String asSection, String asKey, Bool abDefault) Global Native

; Writes one key, keeping every comment and the order of the file, and the
; next tick already runs with it. False if the value cannot be written
; (empty, or holding ; or #) or the file cannot be opened.
Bool Function SetString(String asSection, String asKey, String asValue) Global Native
Bool Function SetFloat(String asSection, String asKey, Float afValue) Global Native
Bool Function SetInt(String asSection, String asKey, Int aiValue) Global Native
Bool Function SetBool(String asSection, String asKey, Bool abValue) Global Native

; The menus' key list (D149): the pages, and per page the catalog entries
; to show. Both menus (this MCM and the SKSE Menu Framework page) walk the
; same list, so they always offer the same keys.
String[] Function Pages() Global Native
Int[] Function PageEntries(String asPage) Global Native

; One catalog entry. Kind: 0 switch, 1 whole number, 2 number, 3 text.
; Default is the text the shipped ini documents. Format is SkyUI's "{N}".
String Function EntrySection(Int aiEntry) Global Native
String Function EntryKey(Int aiEntry) Global Native
String Function EntryLabel(Int aiEntry) Global Native
String Function EntryDefault(Int aiEntry) Global Native
Int Function EntryKind(Int aiEntry) Global Native
Float Function EntryMin(Int aiEntry) Global Native
Float Function EntryMax(Int aiEntry) Global Native
Float Function EntryStep(Int aiEntry) Global Native
String Function EntryFormat(Int aiEntry) Global Native

; D171: the help line of a player entry ("" on an advanced one), whether the
; entry is on the advanced pages, and the names of a Choice entry (index =
; the value it writes).
String Function EntryHelp(Int aiEntry) Global Native
Bool Function EntryAdvanced(Int aiEntry) Global Native
String[] Function EntryChoices(Int aiEntry) Global Native

; D180: True while the SKSE Menu Framework holds the Longwinter pages (Status
; included); the MCM then takes itself off SkyUI's list.
Bool Function MenuFrameworkActive() Global Native

; The player status page uses the same shelter summary as the SMF.
String Function GetShelterStatus() Global Native

; Fase 18 (D323): puts another copy of the guide book, Notes for the Long
; Winter, in the player's pack (on the main thread, a moment later).
Function GiveGuide() Global Native

; Conserto rodada 10 C (D343): the first-run messages show once per game. The
; refusal turns them off in every game, until turned back on; it lives in the
; player's file, outside the save. ResetIntroSeen shows them again in this
; game (the book apart).
Bool Function IntroRefused() Global Native
Function SetIntroRefused(Bool a_refused) Global Native
Function ResetIntroSeen() Global Native
