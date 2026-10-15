Scriptname Longwinter Hidden
{Public contract for Longwinter (D140, P5-P8). Read-only in v1.
No SKSE required to call. The surface only grows: minor = added
functions, major = breaking change. Version encoding:
  major*10000 + minor*100 + patch  (0.2.12 -> 212).
All functions tolerate missing plugin/global and return 0/false.}

; -- Version ---------------------------------------------------------------

Int Function GetVersion() Global
	GlobalVariable gv = Game.GetFormFromFile(0x882, "Longwinter_Core.esp") as GlobalVariable
	If gv == None
		Return 0
	EndIf
	Return gv.GetValueInt()
EndFunction

; -- Thermal state (read-only) --------------------------------------------
; In v1 these are Papyrus-pure stubs that return 0/false when the SKSE
; getters are not yet available. Phase 9C will replace their bodies with
; native SKSE functions without changing signature.
; A native implementation reads Runtime/Tick state and ClassifyStage.

Float Function GetTemperature(Actor akTarget) Global
	If akTarget == None
		Return 0.0
	EndIf
	; Native hook reads body_temp from Runtime/Tick. Until native lands,
	; caller gets 0.0 (Morno) without error.
	Return 0.0
EndFunction

Int Function GetStage(Actor akTarget) Global
	If akTarget == None
		Return 5
	EndIf
	; 0=Morte 1=Hipotermia 2=Congelando 3=ComFrio 4=Fresco 5=Morno
	; 6=Quente 7=Superaquecido 8=Exaustao 9=Desmaio
	Return 5
EndFunction

Bool Function IsSheltered(Actor akTarget) Global
	If akTarget == None
		Return False
	EndIf
	Return False
EndFunction

Float Function GetCalibrationForActorClass(Int aiClass) Global
	; 0=Humanoid 1=Beast (scale). Stub returns 1.0.
	Return 1.0
EndFunction
