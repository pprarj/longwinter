#pragma once

// Thermometer.h
// Longwinter - Runtime (D142 B+C, Etapa E - esqueleto)
// Widget termometro opcional (liga/desliga). Fonte P5-P8 D140:
//   Longwinter.GetTemperature / GetStage / IsSheltered (0x882=212).
// Sem ThermalInput novo, sem Value Modifier, sem malha nova.
// B = Power portal  MGEF 0x884 + SPEL 0x885  (lw_plugin THERM_EFFECT/POWER)
//     sink TESSpellCastEvent -> Format + SendHUDMessage 3 modelos:
//       0=barra  1=numero  2=barra+numero  (on/off pelo jogador).
// C = MCM Debug oraculo (LW_MCM.psc) lendo Longwinter.psc stubs.
// Infra reusa SendHUDMessage / TESSpellCastEvent de Camp/Visual (D038).

#include <cstdint>

namespace RE
{
    class TESForm;
    struct TESSpellCastEvent;
}

namespace Longwinter::Runtime::Thermometer
{
    // Chamado em kPostLoadGame/kNewGame se faltar o Power (AddSpell poder).
    void EnsurePower();

    // Sink TESSpellCastEvent: filtra formID == THERM_POWER (0x885) e
    // despacha Format+SendHUDMessage via SKSE TaskInterface.
    // Modelo de apresentacao lido de [Thermometer] bEnabled/iMode.
    void OnSpellCast(const RE::TESSpellCastEvent* ev);

    // Chamado a cada tick se widget sempre-na-tela estiver ligado:
    // formata e SendHUDMessage quando bEnabled && mode != off.
    void OnTick(float deltaSeconds);

    void Reset(const char* reason);
}