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
    };
}
