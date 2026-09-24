#pragma once

// Tick.h
// Longwinter - Runtime (Fase 2)
//
// O tique termico do jogador. Mecanismo (Docs\DECISIONS.md D018): gancho no
// slot virtual Actor::Update (0xAD) da vtable do PlayerCharacter. O delta de
// quadro se acumula ate ThermalParams::tique_segundos, e so entao roda a
// colheita, o mapeador e o nucleo. Nao depende de Papyrus, nao conta tempo
// com o jogo pausado, e o delta_seconds e o tempo acumulado de verdade.

namespace Longwinter::Runtime
{
    namespace Tick
    {
        void Install();

        // kPostLoadGame / kNewGame: zera o estado (D017) e arma o tique.
        void Reset(const char* reason);

        // kPreLoadGame: desarma ate a carga terminar.
        void Disarm();
    }
}
