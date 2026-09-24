#pragma once

// CellClimate.h
// Longwinter - Mapper (Fase 2)
//
// A temperatura do lugar, DERIVADA do que a celula ja carrega - nunca de uma
// tabela curada por celula (N-6). Celula de mod funciona no dia um.
//
// Cadeia de fallback (M8), em ordem:
//   interior: keyword da Location (ou de uma mae) -> cor do lighting
//             template -> padrao de pedra fechada
//   exterior: lista de tempos da regiao -> lista de tempos do clima ->
//             so o tempo corrente
// O tempo corrente, a noite e o vento valem so no exterior.

#include "Mapper/MapperParams.h"
#include "Mapper/MapperTypes.h"

#include <cstdint>
#include <unordered_map>

namespace Longwinter::Mapper
{
    CellClimate DeriveCellClimate(const CellSnapshot& cell, const MapperParams& params);

    // A cautela da BACKLOG (temperatura de comodo por disputa): o ambiente
    // SAI de um estado por celula, e nao direto da derivacao. Hoje o estado
    // e so a derivada, com relaxamento instantaneo; quando a Fase de comodo
    // chegar, e aqui que a lareira acesa ha uma hora esquenta a sala - sem
    // mudar quem le.
    class CellTemperatureState
    {
    public:
        // Devolve a temperatura corrente da celula, andando em direcao a
        // derivada. relaxamento <= 0 = instantaneo.
        float Update(std::uint32_t cell_id, float derived, float delta_seconds, const MapperParams& params);

        void Clear() { _current.clear(); }
        std::size_t Size() const { return _current.size(); }

    private:
        std::unordered_map<std::uint32_t, float> _current;
    };
}
