#pragma once

// RacialTable.h
// Longwinter - Engine/Thermal (nucleo puro)
//
// Q36: bonus racial como TABELA DE DADO, nunca como `if`. ResistFrost
// vanilla fica fora dela de proposito - e um ActorValue que a Fase 4 pode
// somar por fora, se um dia decidir; este nucleo nao o le nem o aplica.
//
// Valores simbolicos, de afinidade tradicional das racas com frio/calor -
// nao ha numero no documento da Fase 1 para isto (ele so pede "a tabela,
// como dado"). Positivo puxa o alvo para cima (ajuda no frio, atrapalha no
// calor); negativo faz o oposto. Todos pequenos de proposito: e um bonus
// racial, nao um substituto para roupa. Parametro, ajustavel no .ini da
// Fase 9 - ver o registro de decisoes desta fase.

#include "Engine/Thermal/ThermalTypes.h"

namespace Longwinter::Engine::Thermal
{
    float GetRacialThermalBonus(PlayableRace race);
}
