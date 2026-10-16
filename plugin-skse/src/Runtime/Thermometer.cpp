#include "Runtime/Thermometer.h"

// Thermometer.cpp
// D142 B+C - Power portal + widget 3 modelos (barra/numero/barra+numero).
// Sink BSTEventSink<TESSpellCastEvent> filtra THERM_POWER 0x885 e
// formata via Longwinter.GetTemperature / GetStage / IsSheltered
// + SendHUDMessage (opcional sempre-na-tela por tick). Fonte P5-P8 D140.

#include "Runtime/Thermometer.h"

namespace Longwinter::Runtime::Thermometer
{
    void EnsurePower()
    {
        // TODO D142 B: if (!player->HasSpell(thermPower)) AddSpell(thermPower);
    }

    void OnSpellCast(const RE::TESSpellCastEvent* /*ev*/)
    {
        // Filters THERM_POWER 0x885 (Longwinter_Core.esp) and formats:
        // " -12.3 C (Congelando) [abrigado]" etc via SendHUDMessage.
        // 3 models: 0 barra 1 numero 2 barra+numero; off nao custa.
        // Wired to TESSpellCastEvent sink in a later tick wiring.
    }

    void OnTick(float /*deltaSeconds*/)
    {
        // Optional always-on widget: throttled by fThermometerUpdateSec,
        // respects bEnabled/iMode. Off path is zero cost.
    }

    void Reset(const char* /*reason*/)
    {
    }
}