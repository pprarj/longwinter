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
#include <unordered_set>
#include <vector>

namespace Longwinter::Mapper
{
    // D166: `rain_progress` [0, 1] is how far steady rain has gone in a mild
    // region (Assemble keeps the clock): the rain cap there runs from
    // teto_chuva_ameno at 0 to teto_chuva at 1. 1 = the cap of before D166.
    CellClimate DeriveCellClimate(const CellSnapshot& cell, const MapperParams& params, float rain_progress = 1.0f);

    // D166: 1 in a region with no snow in its weather list, falling in a
    // line to 0 at chuva_amena_fracao. 0 when the fraction is not positive.
    float RegionMildness(float snow_share, const MapperParams& params);
    float SeaColdFloor(float world_y);

    // Uma lista de tempos de uma Region que toca a celula: o cabecalho RDAT
    // (flag Override, prioridade) e as chances ja somadas pelo leitor.
    struct RegionWeatherList
    {
        bool override_flag = false;
        int priority = 0;
        float total_chance = 0.0f;
        float snow_chance = 0.0f;
    };

    struct RegionShare
    {
        bool has = false;
        float snow = 0.0f;
        bool from_override = false;
    };

    // D042 (a D025 estreitada): havendo lista com flag Override,
    // manda a de MAIOR prioridade entre elas - empate soma as empatadas. Sem
    // Override nenhuma, soma todas, como antes. O wiki do Creation Kit so
    // documenta a prioridade ENTRE Regions com Override; onde nao ha, a soma
    // continua sendo a aproximacao. Lista sem chance nao conta.
    RegionShare CombineRegionWeather(const std::vector<RegionWeatherList>& lists);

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

        // A tick harvests many actors, and a cell is a place, not an actor:
        // it must move once per tick however many actors stand in it, or a
        // crowded town would drift faster than an empty road. Between
        // BeginTick and EndTick, the first Update of a cell advances it and
        // every later Update of the same cell returns that value untouched.
        // Outside the window each Update is its own tick, as before.
        void BeginTick()
        {
            _in_tick = true;
            _advanced.clear();
        }

        void EndTick()
        {
            _in_tick = false;
            _advanced.clear();
        }

        void Clear()
        {
            _current.clear();
            _advanced.clear();
            _in_tick = false;
        }
        std::size_t Size() const { return _current.size(); }

    private:
        std::unordered_map<std::uint32_t, float> _current;
        std::unordered_set<std::uint32_t> _advanced; // cells moved in the open tick
        bool _in_tick = false;
    };
}
