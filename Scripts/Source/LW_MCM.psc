Scriptname LW_MCM extends SKI_ConfigBase
{Longwinter MCM - 8 pages. Papyrus-only (does not occupy game canal).
 Pages: General | Cold & Clothing | Camp & Shelter | Spells | Visual | NPCs | Perks (CSF) | Debug.
 Reads/writes via GetModSettingFloat/Bool/String to the SKSE-side ini
 mirror; if native setters are not present the MCM still opens and shows
 defaults. No hard dependency on CSF to open.}

; -- Page ids --------------------------------------------------------------

String Property PAGE_GENERAL = "General" AutoReadonly
String Property PAGE_COLD = "Cold & Clothing" AutoReadonly
String Property PAGE_CAMP = "Camp & Shelter" AutoReadonly
String Property PAGE_SPELLS = "Spells" AutoReadonly
String Property PAGE_VISUAL = "Visual" AutoReadonly
String Property PAGE_NPCS = "NPCs" AutoReadonly
String Property PAGE_PERKS = "Perks (CSF)" AutoReadonly
String Property PAGE_DEBUG = "Debug" AutoReadonly

; -- Option handles --------------------------------------------------------

Int _generalMasterHandle
Int _generalHeatKillsHandle
Int _generalTickHandle

Int _coldVolumeHandle
Int _coldVolFactorHandle
Int _coldWetAggHandle

Int _campFireComfortHandle
Int _campRestGainHandle
Int _campGroupRadiusHandle

Int _spellSkinHandle
Int _spellWindHandle
Int _spellSootheHandle
Int _spellDrinkHandle
Int _spellShelterHandle

Int _visualMessagesHandle
Int _visualTintHandle
Int _visualShakeHandle
Int _visualShakeForceHandle
Int _visualShakeDurHandle
Int _visualShakeIntervalHandle
Int _visualFaintHandle
Int _visualDrinkAnimHandle

Int _npcsEnabledHandle
Int _npcsCapHandle
Int _npcsBleedoutHandle

Int _csfEnabledHandle
Int _csfTenacityHandle
Int _csfSealingSurvHandle
Int _csfWarmSipHandle
Int _csfHearthHandle
Int _csfRestHandle
Int _csfConjHandle

Int _dbgDumpTickHandle
Int _dbgScanNearbyHandle
Int _dbgLogCostHandle
Int _dbgCostEveryHandle

Int _infoVersionHandle
Int _infoMessageHandle

; Track toggle state locally: SKI_ConfigBase has no getter.
Bool _bGeneralMaster = True
Bool _bHeatKills = False
Bool _bVisualMessages = True
Bool _bVisualTint = True
Bool _bVisualShake = True
Bool _bVisualFaint = True
Bool _bVisualDrink = True
Bool _bNpcsEnabled = False
Bool _bCsfEnabled = False
Bool _bDbgDumpTick = False
Bool _bDbgScanNearby = False
Bool _bDbgLogCost = False

; -- SKI_ConfigBase overrides ----------------------------------------------

Event OnConfigInit()
	ModName = "Longwinter"
	Pages = new String[8]
	Pages[0] = PAGE_GENERAL
	Pages[1] = PAGE_COLD
	Pages[2] = PAGE_CAMP
	Pages[3] = PAGE_SPELLS
	Pages[4] = PAGE_VISUAL
	Pages[5] = PAGE_NPCS
	Pages[6] = PAGE_PERKS
	Pages[7] = PAGE_DEBUG
EndEvent

Event OnConfigOpen()
	; Nothing to resolve eagerly; CSF presence is checked per-page.
EndEvent

Event OnPageReset(String a_page)
	SetCursorPosition(0)

	If a_page == "" || a_page == PAGE_GENERAL
		SetCursorPosition(0)
		AddHeaderOption("Longwinter")
		_infoVersionHandle = AddTextOption("Version", "0.2.16 (" + Longwinter.GetVersion() + ")")
		_infoMessageHandle = AddTextOption("Status", "Running", OPTION_FLAG_DISABLED)
		AddEmptyOption()
		AddHeaderOption("General")
		_generalMasterHandle = AddToggleOption("Enable survival system", True)
		_generalHeatKillsHandle = AddToggleOption("Heat can kill (Realistic)", False)
		_generalTickHandle = AddSliderOption("Tick seconds", 3.0, "{1}")

	ElseIf a_page == PAGE_COLD
		SetCursorFillMode(TOP_TO_BOTTOM)
		SetCursorPosition(0)
		AddHeaderOption("Cold & Clothing")
		AddTextOption("Note", "", OPTION_FLAG_DISABLED)
		AddTextOption("Clothing warmth derives from", "", OPTION_FLAG_DISABLED)
		AddTextOption("material keywords.", "", OPTION_FLAG_DISABLED)
		_coldVolumeHandle = AddSliderOption("Volume threshold", 100.0, "{0}")
		_coldVolFactorHandle = AddSliderOption("Volume factor", 0.30, "{2}")
		_coldWetAggHandle = AddSliderOption("Wet aggravation", 0.50, "{2}")
		SetCursorPosition(1)
		AddHeaderOption("Tip")
		AddTextOption("Fine-tuning", "Edit Longwinter.ini [Roupa]/[Material]", OPTION_FLAG_DISABLED)

	ElseIf a_page == PAGE_CAMP
		SetCursorFillMode(TOP_TO_BOTTOM)
		SetCursorPosition(0)
		AddHeaderOption("Camp & Shelter")
		_campFireComfortHandle = AddSliderOption("Fire comfort", 4.0, "{1}")
		_campRestGainHandle = AddSliderOption("Rest gain per comfort", 0.10, "{2}")
		_campGroupRadiusHandle = AddSliderOption("Group scan radius (m)", 12.0, "{1}")
		SetCursorPosition(1)
		AddHeaderOption("Shelter grades")
		AddTextOption("Basic / Sturdy / Expedition", "", OPTION_FLAG_DISABLED)
		AddTextOption("see Longwinter.ini [Abrigo]", "", OPTION_FLAG_DISABLED)

	ElseIf a_page == PAGE_SPELLS
		AddHeaderOption("Spells (hours)")
		_spellSkinHandle = AddSliderOption("Skin warmth", 2.0, "{1}")
		_spellWindHandle = AddSliderOption("Wind ward", 4.0, "{1}")
		_spellSootheHandle = AddSliderOption("Soothe", 0.5, "{1}")
		_spellDrinkHandle = AddSliderOption("Warm drink", 0.5, "{1}")
		_spellShelterHandle = AddSliderOption("Conjured shelter", 8.0, "{1}")

	ElseIf a_page == PAGE_VISUAL
		SetCursorFillMode(TOP_TO_BOTTOM)
		SetCursorPosition(0)
		AddHeaderOption("Visual")
		_visualMessagesHandle = AddToggleOption("Stage messages", True)
		_visualTintHandle = AddToggleOption("Screen tint", True)
		_visualShakeHandle = AddToggleOption("Camera shake (deep stages)", True)
		_visualShakeForceHandle = AddSliderOption("Shake force", 0.2, "{2}")
		_visualShakeDurHandle = AddSliderOption("Shake duration (s)", 1.5, "{1}")
		_visualShakeIntervalHandle = AddSliderOption("Shake interval (s)", 15.0, "{0}")
		SetCursorPosition(1)
		_visualFaintHandle = AddToggleOption("Faint fade", True)
		_visualDrinkAnimHandle = AddToggleOption("Drink animation (Chilled Draught)", True)
		AddEmptyOption()
		AddHeaderOption("Note")
		AddTextOption("IMODs & messages", "", OPTION_FLAG_DISABLED)
		AddTextOption("Full list in Longwinter.ini [Visual]", "", OPTION_FLAG_DISABLED)

	ElseIf a_page == PAGE_NPCS
		AddHeaderOption("NPCs feel cold")
		_npcsEnabledHandle = AddToggleOption("NPCs feel cold (off by default)", False)
		_npcsCapHandle = AddSliderOption("Max actors", 40.0, "{0}")
		_npcsBleedoutHandle = AddSliderOption("Follower bleedout mode", 1.0, "{0}")
		AddEmptyOption()
		AddHeaderOption("Note")
		AddTextOption("NPC cold is off until measured.", "", OPTION_FLAG_DISABLED)

	ElseIf a_page == PAGE_PERKS
		SetCursorFillMode(TOP_TO_BOTTOM)
		SetCursorPosition(0)
		AddHeaderOption("Perks (Custom Skills Framework)")
		AddTextOption("Requires:", "", OPTION_FLAG_DISABLED)
		AddTextOption("Custom Skills Framework", "", OPTION_FLAG_DISABLED)
		AddTextOption("+ Longwinter_CSF.esp", "", OPTION_FLAG_DISABLED)
		_csfEnabledHandle = AddToggleOption("Enable CSF perks", False)
		_csfTenacityHandle = AddSliderOption("Tenacity (insulation)", 6.0, "{1}")
		_csfSealingSurvHandle = AddSliderOption("Sealed stitching (sealing)", 0.08, "{2}")
		_csfWarmSipHandle = AddSliderOption("Warm sip (drink warmth)", 8.0, "{1}")
		SetCursorPosition(1)
		_csfHearthHandle = AddSliderOption("Lasting hearth (insulation)", 4.0, "{1}")
		_csfRestHandle = AddSliderOption("Reviving rest (sealing)", 0.06, "{2}")
		_csfConjHandle = AddSliderOption("Conjured shelter (magic)", 12.0, "{1}")

	ElseIf a_page == PAGE_DEBUG
		AddHeaderOption("Thermometer (D142 C, oraculo)")
		; Oraculo Papyrus-puro: Longwinter.GetTemperature/GetStage/IsSheltered 0x882=212.
		; Sem DLL retorna 0/C (estagio 5 Morno); com DLL mostra valor real. Sem custo.
		Float temp = Longwinter.GetTemperature(Game.GetPlayer())
		Int stage = Longwinter.GetStage(Game.GetPlayer())
		Bool sheltered = Longwinter.IsSheltered(Game.GetPlayer())
		String sShelter = ""
		If sheltered
			sShelter = " [abrigado]"
		EndIf
		AddTextOption("Thermometer " + temp + " C (estagio " + stage + ")" + sShelter, "", OPTION_FLAG_DISABLED)
		AddEmptyOption()
		AddHeaderOption("Debug (only for testing)")
		_dbgDumpTickHandle = AddToggleOption("Dump tick (bDumpTick)", False)
		_dbgScanNearbyHandle = AddToggleOption("Scan nearby (bScanNearby)", False)
		_dbgLogCostHandle = AddToggleOption("Log cost (bLogCost)", False)
		_dbgCostEveryHandle = AddSliderOption("Cost every N ticks", 20.0, "{0}")
		AddEmptyOption()
		AddHeaderOption("Note")
		AddTextOption("Debug writes to SKSE log.", "", OPTION_FLAG_DISABLED)
		AddTextOption("Harness keys (sMarca etc.)", "never in this menu", OPTION_FLAG_DISABLED)
	EndIf
EndEvent

Event OnOptionSelect(Int a_option)
	If a_option == _infoVersionHandle
		ShowMessage("Longwinter " + Longwinter.GetVersion() + " - see Docs/CONTRATO.md for API.", False)
	ElseIf a_option == _generalMasterHandle
		_bGeneralMaster = !_bGeneralMaster
		SetToggleOptionValue(a_option, _bGeneralMaster)
	ElseIf a_option == _generalHeatKillsHandle
		_bHeatKills = !_bHeatKills
		SetToggleOptionValue(a_option, _bHeatKills)
	ElseIf a_option == _visualMessagesHandle
		_bVisualMessages = !_bVisualMessages
		SetToggleOptionValue(a_option, _bVisualMessages)
	ElseIf a_option == _visualTintHandle
		_bVisualTint = !_bVisualTint
		SetToggleOptionValue(a_option, _bVisualTint)
	ElseIf a_option == _visualShakeHandle
		_bVisualShake = !_bVisualShake
		SetToggleOptionValue(a_option, _bVisualShake)
	ElseIf a_option == _visualFaintHandle
		_bVisualFaint = !_bVisualFaint
		SetToggleOptionValue(a_option, _bVisualFaint)
	ElseIf a_option == _visualDrinkAnimHandle
		_bVisualDrink = !_bVisualDrink
		SetToggleOptionValue(a_option, _bVisualDrink)
	ElseIf a_option == _npcsEnabledHandle
		_bNpcsEnabled = !_bNpcsEnabled
		SetToggleOptionValue(a_option, _bNpcsEnabled)
	ElseIf a_option == _csfEnabledHandle
		_bCsfEnabled = !_bCsfEnabled
		SetToggleOptionValue(a_option, _bCsfEnabled)
	ElseIf a_option == _dbgDumpTickHandle
		_bDbgDumpTick = !_bDbgDumpTick
		SetToggleOptionValue(a_option, _bDbgDumpTick)
	ElseIf a_option == _dbgScanNearbyHandle
		_bDbgScanNearby = !_bDbgScanNearby
		SetToggleOptionValue(a_option, _bDbgScanNearby)
	ElseIf a_option == _dbgLogCostHandle
		_bDbgLogCost = !_bDbgLogCost
		SetToggleOptionValue(a_option, _bDbgLogCost)
	EndIf
EndEvent

Event OnOptionSliderOpen(Int a_option)
	If a_option == _generalTickHandle
		SetSliderDialogStartValue(3.0)
		SetSliderDialogRange(0.5, 10.0)
		SetSliderDialogInterval(0.5)
	ElseIf a_option == _coldVolumeHandle
		SetSliderDialogStartValue(100.0)
		SetSliderDialogRange(0.0, 400.0)
		SetSliderDialogInterval(10.0)
	ElseIf a_option == _coldVolFactorHandle
		SetSliderDialogStartValue(0.30)
		SetSliderDialogRange(0.0, 1.0)
		SetSliderDialogInterval(0.05)
	ElseIf a_option == _coldWetAggHandle
		SetSliderDialogStartValue(0.50)
		SetSliderDialogRange(0.0, 2.0)
		SetSliderDialogInterval(0.10)
	ElseIf a_option == _campFireComfortHandle
		SetSliderDialogStartValue(4.0)
		SetSliderDialogRange(0.0, 12.0)
		SetSliderDialogInterval(0.5)
	ElseIf a_option == _campRestGainHandle
		SetSliderDialogStartValue(0.10)
		SetSliderDialogRange(0.0, 0.50)
		SetSliderDialogInterval(0.05)
	ElseIf a_option == _campGroupRadiusHandle
		SetSliderDialogStartValue(12.0)
		SetSliderDialogRange(2.0, 40.0)
		SetSliderDialogInterval(1.0)
	ElseIf a_option == _spellSkinHandle
		SetSliderDialogStartValue(2.0)
		SetSliderDialogRange(0.0, 12.0)
		SetSliderDialogInterval(0.5)
	ElseIf a_option == _spellWindHandle
		SetSliderDialogStartValue(4.0)
		SetSliderDialogRange(0.0, 12.0)
		SetSliderDialogInterval(0.5)
	ElseIf a_option == _spellSootheHandle
		SetSliderDialogStartValue(0.5)
		SetSliderDialogRange(0.0, 12.0)
		SetSliderDialogInterval(0.5)
	ElseIf a_option == _spellDrinkHandle
		SetSliderDialogStartValue(0.5)
		SetSliderDialogRange(0.0, 12.0)
		SetSliderDialogInterval(0.5)
	ElseIf a_option == _spellShelterHandle
		SetSliderDialogStartValue(8.0)
		SetSliderDialogRange(0.0, 24.0)
		SetSliderDialogInterval(1.0)
	ElseIf a_option == _visualShakeForceHandle
		SetSliderDialogStartValue(0.20)
		SetSliderDialogRange(0.0, 1.0)
		SetSliderDialogInterval(0.05)
	ElseIf a_option == _visualShakeDurHandle
		SetSliderDialogStartValue(1.5)
		SetSliderDialogRange(0.2, 5.0)
		SetSliderDialogInterval(0.1)
	ElseIf a_option == _visualShakeIntervalHandle
		SetSliderDialogStartValue(15.0)
		SetSliderDialogRange(1.0, 60.0)
		SetSliderDialogInterval(1.0)
	ElseIf a_option == _npcsCapHandle
		SetSliderDialogStartValue(40.0)
		SetSliderDialogRange(1.0, 100.0)
		SetSliderDialogInterval(1.0)
	ElseIf a_option == _npcsBleedoutHandle
		SetSliderDialogStartValue(1.0)
		SetSliderDialogRange(0.0, 2.0)
		SetSliderDialogInterval(1.0)
	ElseIf a_option == _csfTenacityHandle
		SetSliderDialogStartValue(6.0)
		SetSliderDialogRange(0.0, 20.0)
		SetSliderDialogInterval(0.5)
	ElseIf a_option == _csfSealingSurvHandle
		SetSliderDialogStartValue(0.08)
		SetSliderDialogRange(0.0, 0.30)
		SetSliderDialogInterval(0.01)
	ElseIf a_option == _csfWarmSipHandle
		SetSliderDialogStartValue(8.0)
		SetSliderDialogRange(0.0, 20.0)
		SetSliderDialogInterval(0.5)
	ElseIf a_option == _csfHearthHandle
		SetSliderDialogStartValue(4.0)
		SetSliderDialogRange(0.0, 12.0)
		SetSliderDialogInterval(0.5)
	ElseIf a_option == _csfRestHandle
		SetSliderDialogStartValue(0.06)
		SetSliderDialogRange(0.0, 0.20)
		SetSliderDialogInterval(0.01)
	ElseIf a_option == _csfConjHandle
		SetSliderDialogStartValue(12.0)
		SetSliderDialogRange(0.0, 24.0)
		SetSliderDialogInterval(1.0)
	ElseIf a_option == _dbgCostEveryHandle
		SetSliderDialogStartValue(20.0)
		SetSliderDialogRange(1.0, 100.0)
		SetSliderDialogInterval(1.0)
	EndIf
EndEvent

Event OnOptionSliderAccept(Int a_option, Float a_value)
	If a_option == _generalTickHandle
		SetSliderOptionValue(a_option, a_value, "{1}")
	ElseIf a_option == _coldVolumeHandle
		SetSliderOptionValue(a_option, a_value, "{0}")
	ElseIf a_option == _coldVolFactorHandle
		SetSliderOptionValue(a_option, a_value, "{2}")
	ElseIf a_option == _coldWetAggHandle
		SetSliderOptionValue(a_option, a_value, "{2}")
	ElseIf a_option == _campFireComfortHandle
		SetSliderOptionValue(a_option, a_value, "{1}")
	ElseIf a_option == _campRestGainHandle
		SetSliderOptionValue(a_option, a_value, "{2}")
	ElseIf a_option == _campGroupRadiusHandle
		SetSliderOptionValue(a_option, a_value, "{1}")
	ElseIf a_option == _spellSkinHandle
		SetSliderOptionValue(a_option, a_value, "{1}")
	ElseIf a_option == _spellWindHandle
		SetSliderOptionValue(a_option, a_value, "{1}")
	ElseIf a_option == _spellSootheHandle
		SetSliderOptionValue(a_option, a_value, "{1}")
	ElseIf a_option == _spellDrinkHandle
		SetSliderOptionValue(a_option, a_value, "{1}")
	ElseIf a_option == _spellShelterHandle
		SetSliderOptionValue(a_option, a_value, "{1}")
	ElseIf a_option == _visualShakeForceHandle
		SetSliderOptionValue(a_option, a_value, "{2}")
	ElseIf a_option == _visualShakeDurHandle
		SetSliderOptionValue(a_option, a_value, "{1}")
	ElseIf a_option == _visualShakeIntervalHandle
		SetSliderOptionValue(a_option, a_value, "{0}")
	ElseIf a_option == _npcsCapHandle
		SetSliderOptionValue(a_option, a_value, "{0}")
	ElseIf a_option == _npcsBleedoutHandle
		SetSliderOptionValue(a_option, a_value, "{0}")
	ElseIf a_option == _csfTenacityHandle
		SetSliderOptionValue(a_option, a_value, "{1}")
	ElseIf a_option == _csfSealingSurvHandle
		SetSliderOptionValue(a_option, a_value, "{2}")
	ElseIf a_option == _csfWarmSipHandle
		SetSliderOptionValue(a_option, a_value, "{1}")
	ElseIf a_option == _csfHearthHandle
		SetSliderOptionValue(a_option, a_value, "{1}")
	ElseIf a_option == _csfRestHandle
		SetSliderOptionValue(a_option, a_value, "{2}")
	ElseIf a_option == _csfConjHandle
		SetSliderOptionValue(a_option, a_value, "{1}")
	ElseIf a_option == _dbgCostEveryHandle
		SetSliderOptionValue(a_option, a_value, "{0}")
	EndIf
EndEvent

Event OnOptionHighlight(Int a_option)
	If a_option == _generalMasterHandle
		SetInfoText("Master toggle. When off, Longwinter only tracks temperature.")
	ElseIf a_option == _generalHeatKillsHandle
		SetInfoText("[Consequencias] bCalorLetal. Heat kills only on Realistic.")
	ElseIf a_option == _generalTickHandle
		SetInfoText("[Tique] fSegundos. Thermal tick cadence.")
	ElseIf a_option == _visualMessagesHandle
		SetInfoText("[Visual] bMensagem. Stage change messages.")
	ElseIf a_option == _visualTintHandle
		SetInfoText("[Visual] bTela. Screen tint by stage.")
	ElseIf a_option == _visualShakeHandle
		SetInfoText("[Visual] bTremor. Camera shake in deep cold/heat.")
	ElseIf a_option == _npcsEnabledHandle
		SetInfoText("[NPCs] bLigado. NPCs feel cold (off by default, D115).")
	ElseIf a_option == _csfEnabledHandle
		SetInfoText("[CSF] bLigado. Enable perks (needs CSF framework + esp).")
	ElseIf a_option == _dbgDumpTickHandle
		SetInfoText("[Debug] bDumpTick. One log line per tick.")
	ElseIf a_option == _dbgScanNearbyHandle
		SetInfoText("[Debug] bScanNearby. Log heat sources on cell change.")
	ElseIf a_option == _dbgLogCostHandle
		SetInfoText("[Debug] bLogCost. Log tick cost every N ticks.")
	ElseIf a_option == _dbgCostEveryHandle
		SetInfoText("[Debug] iCustoACadaTiques.")
	Else
		SetInfoText("")
	EndIf
EndEvent

Event OnOptionDefault(Int a_option)
	If a_option == _generalMasterHandle
		SetToggleOptionValue(a_option, True)
	ElseIf a_option == _generalHeatKillsHandle
		SetToggleOptionValue(a_option, False)
	ElseIf a_option == _generalTickHandle
		SetSliderOptionValue(a_option, 3.0, "{1}")
	ElseIf a_option == _visualMessagesHandle
		SetToggleOptionValue(a_option, True)
	ElseIf a_option == _visualTintHandle
		SetToggleOptionValue(a_option, True)
	ElseIf a_option == _visualShakeHandle
		SetToggleOptionValue(a_option, True)
	ElseIf a_option == _visualShakeForceHandle
		SetSliderOptionValue(a_option, 0.2, "{2}")
	ElseIf a_option == _visualShakeDurHandle
		SetSliderOptionValue(a_option, 1.5, "{1}")
	ElseIf a_option == _visualShakeIntervalHandle
		SetSliderOptionValue(a_option, 15.0, "{0}")
	ElseIf a_option == _npcsEnabledHandle
		SetToggleOptionValue(a_option, False)
	ElseIf a_option == _csfEnabledHandle
		SetToggleOptionValue(a_option, False)
	ElseIf a_option == _dbgDumpTickHandle
		SetToggleOptionValue(a_option, False)
	ElseIf a_option == _dbgScanNearbyHandle
		SetToggleOptionValue(a_option, False)
	ElseIf a_option == _dbgLogCostHandle
		SetToggleOptionValue(a_option, False)
	EndIf
EndEvent
