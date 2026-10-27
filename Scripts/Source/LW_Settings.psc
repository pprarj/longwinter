Scriptname LW_Settings Hidden
{Internal settings bridge of Longwinter (D148): reads and writes Longwinter.ini through the DLL, so no setting needs the game closed. NOT part of the public contract - other mods read Longwinter.psc, which stays read-only (D140 P7).}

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
