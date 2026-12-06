ScriptName SKI_ConfigManager extends SKI_QuestBase Hidden

; Compile-time interface only (D180). SkyUI ships this script compiled, not
; as source; LW_MCM needs the two calls below to leave and rejoin the MCM
; list. NEVER compile this file into Scripts: a SKI_ConfigManager.pex of
; ours would shadow SkyUI's. It is an import folder (-i) for LW_MCM only.
;
; RegisterMod returns the menu's slot (the existing one when already listed),
; -1 with no free slot, -2 while the manager is busy. UnregisterMod clears
; the slot and returns its index, -1 when the menu was not listed, -2 busy.

Int Function RegisterMod(SKI_ConfigBase a_menu, String a_modName)
	Return -1
EndFunction

Int Function UnregisterMod(SKI_ConfigBase a_menu)
	Return -1
EndFunction
