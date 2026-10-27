Scriptname Longwinter Hidden
{Public contract for Longwinter (D140, P5-P8). Read-only in v1.
The surface only grows: minor = added
functions, major = breaking change. Version encoding:
  major*10000 + minor*100 + patch  (0.2.12 -> 212).
GetVersion needs no SKSE; the four state getters are native (Longwinter.dll).
All functions tolerate None and a missing plugin/global.}

; -- Version ---------------------------------------------------------------

Int Function GetVersion() Global
	GlobalVariable gv = Game.GetFormFromFile(0x882, "Longwinter_Core.esp") as GlobalVariable
	If gv == None
		Return 0
	EndIf
	Return gv.GetValueInt()
EndFunction

; -- Thermal state (read-only) --------------------------------------------
; Native since 0.2.15 (Fase 10F Etapa B): Longwinter.dll registers these four
; and they read the state the last thermal tick published. Same signatures
; as the v1 stubs they replace.
; An actor the tick does not track (None, a creature, anyone outside high
; process, or any actor before the first tick after a load) reads as the
; neutral: 0.0, 5 (Morno), False. Without the DLL the VM leaves them unbound
; and the call returns the type default (0.0, 0, False) with a log error.

; Body temperature of the last tick (signed scale, -100 cold .. +100 hot).
Float Function GetTemperature(Actor akTarget) Native Global

; 0=Morte 1=Hipotermia 2=Congelando 3=ComFrio 4=Fresco 5=Morno
; 6=Quente 7=Superaquecido 8=Exaustao 9=Desmaio
Int Function GetStage(Actor akTarget) Native Global

; True when the last tick placed the actor under a shelter grade (tent floor).
Bool Function IsSheltered(Actor akTarget) Native Global

; 0=Humanoid 1=Beast. v1 has no per-class scale: every class returns 1.0.
Float Function GetCalibrationForActorClass(Int aiClass) Native Global
