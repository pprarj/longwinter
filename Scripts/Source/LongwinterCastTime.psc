Scriptname LongwinterCastTime Hidden
{Hands Longwinter's two cast time globals to the Lodestone CastTime channel.
The DLL calls Register on every game load and on a new game, before the
player can cast, and reads the code it returns into Longwinter.log.}

; Heat delays casting by a fixed number of seconds. Lodestone owns the engine
; hook and applies castingTimer * multiplier + offset on every charge, reading
; the two globals it was handed. Longwinter keeps the multiplier at 1 and the
; DLL writes only the offset. Registering again on each load is a harmless
; refresh on Lodestone's side.
;
; Return codes:
;    1  registered, and Longwinter_Core.esp is among the channel contributors
;    0  Lodestone refused the pair (a None argument)
;   -1  Lodestone is not installed
;   -2  Lodestone is older than 1.9.0 (the multi-contributor channel)
;   -3  registered, but Longwinter_Core.esp is not among the contributors

Int Function Register(GlobalVariable akMultiplier, GlobalVariable akOffset) Global
	Int version = Lodestone.GetVersion()
	If version <= 0
		Debug.Trace("Longwinter: CastTime not registered - Lodestone is not installed.")
		Debug.Notification("Longwinter: Lodestone is missing - heat will not slow casting.")
		Return -1
	EndIf
	If version < 1009000
		Debug.Trace("Longwinter: CastTime not registered - Lodestone " + Lodestone.GetVersionString() + " is older than 1.9.0.")
		Debug.Notification("Longwinter: Lodestone is too old - heat will not slow casting.")
		Return -2
	EndIf

	Bool accepted = Lodestone.RegisterCastTimeChannel(akMultiplier, akOffset)

	; The proof is our plugin's name in the channel, not the count: another
	; mod registering would make a count look right with ours missing.
	Int contributors = Lodestone.GetChannelContributorCount("CastTime")
	Bool listed = False
	Int i = 0
	While i < contributors && !listed
		listed = Lodestone.GetChannelContributorPlugin("CastTime", i) == "Longwinter_Core.esp"
		i += 1
	EndWhile

	Debug.Trace("Longwinter: CastTime register accepted=" + accepted + " listed=" + listed + " contributors=" + contributors + " lodestone=" + Lodestone.GetVersionString())
	If !accepted
		Return 0
	EndIf
	If !listed
		Return -3
	EndIf
	Return 1
EndFunction
