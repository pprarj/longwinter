Scriptname LW_MCM extends SKI_ConfigBase
{Longwinter MCM (D149). Every option reads and writes Longwinter.ini through
 the DLL settings bridge (LW_Settings, D148): a change is saved at once and
 the next tick already runs with it. The pages and keys come from the DLL's
 settings catalog, the same list the SKSE Menu Framework page shows.}

; D171: never one bare word - a word the VM's string cache holds in another
; case comes back in that case (D168).
String Property PAGE_STATUS = "Survival Status" AutoReadonly

; LW_Settings.EntryKind values.
Int Property KIND_BOOL = 0 AutoReadonly
Int Property KIND_INT = 1 AutoReadonly
Int Property KIND_FLOAT = 2 AutoReadonly
Int Property KIND_TEXT = 3 AutoReadonly
Int Property KIND_CHOICE = 4 AutoReadonly
Int Property KIND_KEY = 5 AutoReadonly

; Option id -> catalog entry, for the page on screen.
Int[] _optIds
Int[] _optEntries
Int _optCount

; -- Version: a new list of pages reaches saves made with the old menu -----

Int Function GetVersion()
	Return 3
EndFunction

Event OnVersionUpdate(Int a_version)
	BuildPages()
EndEvent

Event OnConfigInit()
	ModName = "Longwinter"
	BuildPages()
EndEvent

Event OnConfigOpen()
	; An edit made in the ini with the game running shows up here.
	LW_Settings.Refresh()
	BuildPages()
EndEvent

Function BuildPages()
	String[] catalog = LW_Settings.Pages()
	If catalog.Length == 0
		Pages = new String[1]
		Pages[0] = PAGE_STATUS
		Return
	EndIf
	Pages = Utility.CreateStringArray(catalog.Length + 1)
	Pages[0] = PAGE_STATUS
	Int i = 0
	While i < catalog.Length
		Pages[i + 1] = catalog[i]
		i += 1
	EndWhile
EndFunction

; -- Pages ------------------------------------------------------------------

Event OnPageReset(String a_page)
	_optIds = new Int[128]
	_optEntries = new Int[128]
	_optCount = 0
	SetCursorFillMode(TOP_TO_BOTTOM)
	SetCursorPosition(0)

	If a_page == "" || a_page == PAGE_STATUS
		ShowStatus()
		Return
	EndIf

	Int[] entries = LW_Settings.PageEntries(a_page)
	AddHeaderOption(a_page)
	Int half = (entries.Length + 1) / 2
	Int i = 0
	While i < entries.Length
		If i == half
			SetCursorPosition(1)
			AddHeaderOption("")
		EndIf
		AddEntry(entries[i])
		i += 1
	EndWhile
EndEvent

; The contract's number (major*10000 + minor*100 + patch) as x.y.z - one
; source for the label and for GetVersion (D153).
String Function VersionString(Int code)
	If code <= 0
		Return "unknown"
	EndIf
	Return (code / 10000) + "." + ((code / 100) % 100) + "." + (code % 100)
EndFunction

; A temperature as text with one decimal, rounded: -89.27 -> "-89.3".
String Function Tenths(Float a_value)
	String sign = ""
	Float magnitude = a_value
	If a_value < 0.0
		magnitude = -a_value
	EndIf
	Int scaled = Math.Floor(magnitude * 10.0 + 0.5)
	If a_value < 0.0 && scaled > 0
		sign = "-"
	EndIf
	Return sign + (scaled / 10) + "." + (scaled % 10)
EndFunction

; The contract stage index (Longwinter.psc) by the name the thermometer shows.
String Function StageName(Int a_stage)
	If a_stage == 0
		Return "Dying of cold"
	ElseIf a_stage == 1
		Return "Hypothermia"
	ElseIf a_stage == 2
		Return "Freezing"
	ElseIf a_stage == 3
		Return "Cold"
	ElseIf a_stage == 4
		Return "Chilly"
	ElseIf a_stage == 6
		Return "Warm"
	ElseIf a_stage == 7
		Return "Overheated"
	ElseIf a_stage == 8
		Return "Heat exhaustion"
	ElseIf a_stage == 9
		Return "Fainting"
	EndIf
	Return "Comfortable"
EndFunction

Function ShowStatus()
	AddHeaderOption("Longwinter")
	AddTextOption("Mod version", VersionString(Longwinter.GetVersion()), OPTION_FLAG_DISABLED)
	Actor player = Game.GetPlayer()
	; D168: one decimal and the stage by name - a whole number hid a body
	; a little under zero, and the stage index said nothing to the player.
	AddTextOption("Body temperature", Tenths(Longwinter.GetTemperature(player)), OPTION_FLAG_DISABLED)
	AddTextOption("Current stage", StageName(Longwinter.GetStage(player)), OPTION_FLAG_DISABLED)
	String sheltered = "No"
	If Longwinter.IsSheltered(player)
		sheltered = "Yes"
	EndIf
	AddTextOption("In a shelter", sheltered, OPTION_FLAG_DISABLED)
	AddTextOption("Difficulty level", DifficultyText(), OPTION_FLAG_DISABLED)
	SetCursorPosition(1)
	AddHeaderOption("How settings work")
	AddTextOption("Saved at once", "", OPTION_FLAG_DISABLED)
	AddTextOption("Applied on the next update", "", OPTION_FLAG_DISABLED)
	AddTextOption("Advanced pages come last", "", OPTION_FLAG_DISABLED)
EndFunction

; D171: the level in play, by the name the menu gives it. A test run's
; [Debug] iNivel wins over the menu, and the line says so.
String Function DifficultyText()
	Int e = FindEntry("Geral", "iDificuldade")
	Int forced = LW_Settings.GetInt("Debug", "iNivel", -1)
	If forced >= 0 && forced <= 2
		Return ChoiceText(e, forced) + " (test setting)"
	EndIf
	Return ChoiceText(e, LW_Settings.GetInt("Geral", "iDificuldade", 1))
EndFunction

; The catalog entry of an ini key, or -1. Walks the pages: called once per
; Status page, not per frame.
Int Function FindEntry(String asSection, String asKey)
	String[] catalog = LW_Settings.Pages()
	Int p = 0
	While p < catalog.Length
		Int[] entries = LW_Settings.PageEntries(catalog[p])
		Int i = 0
		While i < entries.Length
			If LW_Settings.EntryKey(entries[i]) == asKey && LW_Settings.EntrySection(entries[i]) == asSection
				Return entries[i]
			EndIf
			i += 1
		EndWhile
		p += 1
	EndWhile
	Return -1
EndFunction

; The name of a Choice value; the number when the entry has no such name.
String Function ChoiceText(Int e, Int a_value)
	If e >= 0
		String[] names = LW_Settings.EntryChoices(e)
		If a_value >= 0 && a_value < names.Length
			Return names[a_value]
		EndIf
	EndIf
	Return a_value as String
EndFunction

Function AddEntry(Int e)
	Int kind = LW_Settings.EntryKind(e)
	String label = LW_Settings.EntryLabel(e)
	Int option = -1
	If kind == KIND_BOOL
		option = AddToggleOption(label, ReadBool(e))
	ElseIf kind == KIND_INT
		option = AddSliderOption(label, ReadInt(e) as Float, "{0}")
	ElseIf kind == KIND_FLOAT
		option = AddSliderOption(label, ReadFloat(e), LW_Settings.EntryFormat(e))
	ElseIf kind == KIND_TEXT
		option = AddInputOption(label, ReadText(e))
	ElseIf kind == KIND_CHOICE
		option = AddMenuOption(label, ChoiceText(e, ReadInt(e)))
	ElseIf kind == KIND_KEY
		option = AddKeyMapOption(label, ReadInt(e))
	EndIf
	If option >= 0 && _optCount < 128
		_optIds[_optCount] = option
		_optEntries[_optCount] = e
		_optCount += 1
	EndIf
EndFunction

Int Function EntryOf(Int a_option)
	Int i = 0
	While i < _optCount
		If _optIds[i] == a_option
			Return _optEntries[i]
		EndIf
		i += 1
	EndWhile
	Return -1
EndFunction

; -- Values: the file, or the catalog default when the key is not set -------

Bool Function ReadBool(Int e)
	Return LW_Settings.GetBool(LW_Settings.EntrySection(e), LW_Settings.EntryKey(e), (LW_Settings.EntryDefault(e) as Int) != 0)
EndFunction

Int Function ReadInt(Int e)
	Return LW_Settings.GetInt(LW_Settings.EntrySection(e), LW_Settings.EntryKey(e), LW_Settings.EntryDefault(e) as Int)
EndFunction

Float Function ReadFloat(Int e)
	Return LW_Settings.GetFloat(LW_Settings.EntrySection(e), LW_Settings.EntryKey(e), LW_Settings.EntryDefault(e) as Float)
EndFunction

String Function ReadText(Int e)
	Return LW_Settings.GetString(LW_Settings.EntrySection(e), LW_Settings.EntryKey(e), LW_Settings.EntryDefault(e))
EndFunction

; The slider hands back a float with stepping noise (0.0219999); the ini
; gets the value at the digits the option shows.
Float Function RoundToEntry(Int e, Float a_value)
	String format = LW_Settings.EntryFormat(e)
	Float scale = 1.0
	If format == "{1}"
		scale = 10.0
	ElseIf format == "{2}"
		scale = 100.0
	ElseIf format == "{3}"
		scale = 1000.0
	EndIf
	Return Math.Floor(a_value * scale + 0.5) / scale
EndFunction

Function ShowValue(Int a_option, Int e)
	Int kind = LW_Settings.EntryKind(e)
	If kind == KIND_BOOL
		SetToggleOptionValue(a_option, ReadBool(e))
	ElseIf kind == KIND_INT
		SetSliderOptionValue(a_option, ReadInt(e) as Float, "{0}")
	ElseIf kind == KIND_FLOAT
		SetSliderOptionValue(a_option, ReadFloat(e), LW_Settings.EntryFormat(e))
	ElseIf kind == KIND_TEXT
		SetInputOptionValue(a_option, ReadText(e))
	ElseIf kind == KIND_CHOICE
		SetMenuOptionValue(a_option, ChoiceText(e, ReadInt(e)))
	ElseIf kind == KIND_KEY
		SetKeyMapOptionValue(a_option, ReadInt(e))
	EndIf
EndFunction

; -- Option events ------------------------------------------------------------

Event OnOptionSelect(Int a_option)
	Int e = EntryOf(a_option)
	If e < 0 || LW_Settings.EntryKind(e) != KIND_BOOL
		Return
	EndIf
	LW_Settings.SetBool(LW_Settings.EntrySection(e), LW_Settings.EntryKey(e), !ReadBool(e))
	ShowValue(a_option, e)
EndEvent

Event OnOptionSliderOpen(Int a_option)
	Int e = EntryOf(a_option)
	If e < 0
		Return
	EndIf
	If LW_Settings.EntryKind(e) == KIND_INT
		SetSliderDialogStartValue(ReadInt(e) as Float)
	Else
		SetSliderDialogStartValue(ReadFloat(e))
	EndIf
	SetSliderDialogDefaultValue(LW_Settings.EntryDefault(e) as Float)
	SetSliderDialogRange(LW_Settings.EntryMin(e), LW_Settings.EntryMax(e))
	SetSliderDialogInterval(LW_Settings.EntryStep(e))
EndEvent

Event OnOptionSliderAccept(Int a_option, Float a_value)
	Int e = EntryOf(a_option)
	If e < 0
		Return
	EndIf
	String section = LW_Settings.EntrySection(e)
	String iniKey = LW_Settings.EntryKey(e)
	If LW_Settings.EntryKind(e) == KIND_INT
		LW_Settings.SetInt(section, iniKey, Math.Floor(a_value + 0.5))
	Else
		LW_Settings.SetFloat(section, iniKey, RoundToEntry(e, a_value))
	EndIf
	ShowValue(a_option, e)
EndEvent

Event OnOptionInputOpen(Int a_option)
	Int e = EntryOf(a_option)
	If e >= 0
		SetInputDialogStartText(ReadText(e))
	EndIf
EndEvent

Event OnOptionInputAccept(Int a_option, String a_input)
	Int e = EntryOf(a_option)
	If e < 0
		Return
	EndIf
	; Refused (empty, or holding ; or #): the option keeps the old text.
	LW_Settings.SetString(LW_Settings.EntrySection(e), LW_Settings.EntryKey(e), a_input)
	ShowValue(a_option, e)
EndEvent

; D171: a Choice opens a list of names; the value written is the index.
Event OnOptionMenuOpen(Int a_option)
	Int e = EntryOf(a_option)
	If e < 0 || LW_Settings.EntryKind(e) != KIND_CHOICE
		Return
	EndIf
	SetMenuDialogOptions(LW_Settings.EntryChoices(e))
	SetMenuDialogStartIndex(ReadInt(e))
	SetMenuDialogDefaultIndex(LW_Settings.EntryDefault(e) as Int)
EndEvent

Event OnOptionMenuAccept(Int a_option, Int a_index)
	Int e = EntryOf(a_option)
	If e < 0 || a_index < 0
		Return
	EndIf
	LW_Settings.SetInt(LW_Settings.EntrySection(e), LW_Settings.EntryKey(e), a_index)
	ShowValue(a_option, e)
EndEvent

; D171: a key is picked by pressing it; a key another control already uses
; asks first.
Event OnOptionKeyMapChange(Int a_option, Int a_keyCode, String a_conflictControl, String a_conflictName)
	Int e = EntryOf(a_option)
	If e < 0
		Return
	EndIf
	If a_conflictControl != ""
		String owner = a_conflictControl
		If a_conflictName != ""
			owner = a_conflictControl + " (" + a_conflictName + ")"
		EndIf
		If !ShowMessage("This key is already mapped to " + owner + ". Use it anyway?", True)
			Return
		EndIf
	EndIf
	LW_Settings.SetInt(LW_Settings.EntrySection(e), LW_Settings.EntryKey(e), a_keyCode)
	ShowValue(a_option, e)
EndEvent

Event OnOptionDefault(Int a_option)
	Int e = EntryOf(a_option)
	If e < 0
		Return
	EndIf
	LW_Settings.SetString(LW_Settings.EntrySection(e), LW_Settings.EntryKey(e), LW_Settings.EntryDefault(e))
	ShowValue(a_option, e)
EndEvent

Event OnOptionHighlight(Int a_option)
	Int e = EntryOf(a_option)
	If e < 0
		Return
	EndIf
	; D171: a player option says what it changes in the game; an advanced
	; one keeps the ini line.
	String help = LW_Settings.EntryHelp(e)
	If help != ""
		SetInfoText(help)
		Return
	EndIf
	SetInfoText(LW_Settings.EntryLabel(e) + ". Longwinter.ini [" + LW_Settings.EntrySection(e) + "] " + LW_Settings.EntryKey(e) + ", default " + LW_Settings.EntryDefault(e) + ".")
EndEvent
