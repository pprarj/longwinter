#pragma once

// Tick.h
// Longwinter - Runtime (Fase 2)
//
// O tique termico do jogador. Mecanismo (Docs\DECISIONS.md D018): gancho no
// slot virtual Actor::Update (0xAD) da vtable do PlayerCharacter. O delta de
// quadro se acumula ate ThermalParams::tique_segundos, e so entao roda a
// colheita, o mapeador e o nucleo. Nao depende de Papyrus, nao conta tempo
// com o jogo pausado, e o delta_seconds e o tempo acumulado de verdade.

#include "Mapper/Assemble.h"
#include "Mapper/CellClimate.h"

namespace Longwinter::Runtime
{
    namespace Tick
    {
        void Install();

        // kPostLoadGame / kNewGame: zera o estado e arma o tique. A divida e
        // o marcador de congelamento voltam do save, e o jogo novo comeca
        // limpo.
        void Reset(const char* reason, bool new_game);

        // kPreLoadGame: desarma ate a carga terminar.
        void Disarm();

        // O estado termico de agora, para o montar medir os candidatos a
        // tenda pelo modelo (D037). Copias: quem le nao muda o tique.
        Mapper::ActorThermalState PlayerState();
        Mapper::CellTemperatureState CellsSnapshot();
    }
}
