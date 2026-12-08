#pragma once

// CellClimate.h
// Longwinter - Mapper (Fase 2)
//
// A temperatura deriva dos dados da celula. As minas quentes e a regiao
// vulcanica usam a classificacao explicita trazida pelo Reader.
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
#include <optional>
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

    // D192: how much of the snowy-ground cold applies, 0..1, from the share
    // of snow or ice on the ground (a line from neve_chao_inicio to
    // neve_chao_cheio).
    float GroundSnowWeight(float ground_snow, const MapperParams& params);
    // D192: the place pulled toward neve_chao_teto by that weight; a place
    // already at or under it is returned as is.
    float GroundSnowCold(float ambient, float ground_snow, const MapperParams& params);

    // D194: how much of the cold-sea cold applies, 0..1 - the larger of the
    // open-sea weight (a line from mar_aberto_inicio to mar_aberto_cheio)
    // and the floating-ice weight (a line from 0 to gelo_flutuante_cheio
    // pieces).
    float ColdSeaWeight(float sea_share, int floating_ice, const MapperParams& params);
    // D194: the place pulled toward mar_gelado_teto by that weight; a place
    // already at or under it is returned as is.
    float ColdSeaCold(float ambient, float weight, const MapperParams& params);
    // D206: the snowy-ground share with the sea under floating ice counted as
    // snowy ground - pack ice is a snow field, not open water. The sea share
    // is added at the floating-ice weight (0 to gelo_flutuante_cheio pieces),
    // capped at 1. With no ice near, the ground share is returned as is.
    float IcedGroundShare(float ground_snow, float sea_share, int floating_ice, const MapperParams& params);

    // Uma lista de tempos de uma Region que toca a celula: o cabecalho RDAT
    // (flag Override, prioridade) e as chances ja somadas pelo leitor.
    struct RegionWeatherList
    {
        bool override_flag = false;
        int priority = 0;
        float total_chance = 0.0f;
        float snow_chance = 0.0f;
        bool volcanic = false;
    };

    struct RegionShare
    {
        bool has = false;
        float snow = 0.0f;
        bool from_override = false;
        bool volcanic = false;
    };

    // D042 (a D025 estreitada): havendo lista com flag Override,
    // manda a de MAIOR prioridade entre elas - empate soma as empatadas. Sem
    // Override nenhuma, soma todas, como antes. O wiki do Creation Kit so
    // documenta a prioridade ENTRE Regions com Override; onde nao ha, a soma
    // continua sendo a aproximacao. Lista sem chance nao conta.
    // The weather selector substitutes a linked global for the fixed chance.
    float RegionWeatherWeight(std::uint32_t fixed, std::optional<float> global);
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
