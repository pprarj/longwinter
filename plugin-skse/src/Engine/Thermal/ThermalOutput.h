#pragma once

// ThermalOutput.h
// Longwinter - Engine/Thermal (nucleo puro)
//
// A estrutura de saida inteira. O nucleo CALCULA e DEVOLVE; quem tira
// vida, poe debuff, mata, ou mexe em ActorValue e a Fase 4 (nao-escopo
// desta fase).
//
// "Conforto somado do lugar" (Q19/N-5) NAO esta aqui - ver o registro de decisoes
// desta fase: a soma depende de estado de acampamento que so a Fase 3b
// conhece, e o proprio documento da Fase 1 manda mover nesse caso.

#include "Engine/Thermal/ThermalTypes.h"

namespace Longwinter::Engine::Thermal
{
    struct ThermalOutput
    {
        float body_temp = 0.0f; // T_corpo, escala assinada [-100, +100] (Q26)

        Stage stage = Stage::Fresco;               // Q23/Q27
        bool stage_changed = false;                // Q28
        StageDirection stage_direction = StageDirection::Nenhuma; // Q28

        float exposure_debt = 0.0f; // Q20

        VolumePenalty volume_penalty; // Q31/Q33, nunca pericia

        bool frostbite_marker = false; // Q29 - terminal, nao letal

        // D160 - seams for the 1.0 package (frostbite, shivering, ice), read by
        // nothing yet. `evaporative_cost` is what drying took from the
        // environment this tick, before the difficulty (>= 0). `skin_wind` is
        // the raw wind on the body, before the sealing (<= 0, wind_raw).
        float evaporative_cost = 0.0f;
        float skin_wind = 0.0f;

        // D156 measured: true when the wet-cold hold kept the body from
        // warming this tick (the warming side was due and was held).
        bool wet_cold_held = false;

        // D262: how much of the extreme-cold rule held this tick [0,1], and
        // the multiplier it put on the cooling rate (1 = none).
        float extreme_cold = 0.0f;
        float extreme_brake = 1.0f;
        float fire_rain_protection = 0.0f; // fraction of the cold cooling rate removed
        float fire_rain_warmth = 0.0f; // extra fire input used by the body target
    };
}
