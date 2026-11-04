#pragma once

// Assemble.h
// Longwinter - Mapper (Fase 2)
//
// Colheita + estado anterior -> ThermalInput, e ThermalOutput -> estado
// seguinte. E o encanamento inteiro, puro: o runtime so colhe, chama isto,
// chama Tick() e guarda o estado. Por estar aqui, a suite de banco prova
// que todo campo de ThermalInput chega preenchido.

#include "Engine/Thermal/ThermalInput.h"
#include "Engine/Thermal/ThermalOutput.h"
#include "Engine/Thermal/ThermalParams.h"
#include "Mapper/Body.h"
#include "Mapper/Camp.h"
#include "Mapper/CellClimate.h"
#include "Mapper/Clothing.h"
#include "Mapper/HeatSeed.h"
#include "Mapper/Magic.h"

#include <string>
#include <vector>

namespace Longwinter::Mapper
{
    // Tudo que o leitor colhe num tique, ja como dado simples.
    struct Harvest
    {
        CellSnapshot cell;
        std::vector<ClothingPiece> clothing;
        std::vector<NearbyHeat> heat;
        std::vector<NearbyShelter> shelters; // Fase 3a: abrigos no alcance
        // Fase 3b: o que e nosso e esta montado no alcance, e a fogueira
        // vanilla mais perto (-1: nenhuma) - o descanso decide o raio.
        std::vector<PlacedPiece> camp_pieces;
        float campfire_distance_units = -1.0f;
        // Fase 5: the conjured tents in range, by their own bases - never in
        // camp_pieces (D099). The greater one rests like a camp (D101).
        std::vector<ConjuredPiece> conjured;
        ActivityState activity;
        std::string race_editor_id;
        bool has_vampire_keyword = false;
        // Fase 5: our lasting spells active on the actor.
        ActiveMagic magic;
        // Fase 8: the perks the actor HAS, one value each, read by Reader
        // (D136). Assemble decides whether each one applies this tick - a
        // perk only works in the context its name promises (D153).
        struct PerkBonus
        {
            float tenacity = 0.0f; // Survival Tenacidade: +insulation, cold side only
            float sealing = 0.0f;  // Survival Costura Vedada: +sealing, cold side only
            float warm_sip = 0.0f; // Survival Gole Aquecido: +hot_drink_bonus, with a hot drink active
            float hearth = 0.0f;   // Camping Fogueira Duradoura: +insulation, campfire in camp radius, cold side
            float rest = 0.0f;     // Camping Descanso Revigorante: +sealing, in camp, cold side
            float conjure = 0.0f;  // Camping Abrigo Conjurado: +magic_bonus, inside a conjured shelter
        } perk;
        // A hot drink is active on the actor. Nothing in the mod makes one
        // yet (the Drink line is the Chilled Draught, a COLD drink), so
        // nothing sets this and Gole Aquecido stays inert until one exists.
        bool hot_drink_active = false;
        // Fase 10 Etapa C (D134) - rescue geography, MINIMO: only water.
        // Estrada/sombra adiadas (veredito B). Agua = pontual GetWaterHeight +
        // IsSwimming fallback. The exit-door search left in D153: nothing
        // consumed it before 1.0.
        bool near_water = false;              // water under feet (pontual)
        float water_height = 0.0f;            // last GetWaterHeight result (0 if none)
        bool has_water_flag = false;          // cellFlags & kHasWater
        bool is_swimming = false;             // ActorState::IsSwimming fallback
    };

    // O estado por ator que atravessa tiques (so o jogador nesta fase).
    // Vive em memoria; o formato no co-save e decisao cara e fica para
    // quando houver o que guardar (decisao D017).
    struct ActorThermalState
    {
        float body_temp = 0.0f;
        float exposure_debt = 0.0f;
        bool frostbite_marker = false;
        float wetness = 0.0f;
        // D166: seconds of steady rain on the actor, [0, chuva_amena_minutos
        // * 60] - up in the rain, down as fast out of it. In memory only.
        float rain_seconds = 0.0f;
    };

    struct Assembled
    {
        Engine::Thermal::ThermalInput input;
        CellClimate cell;          // a derivada, antes do estado por celula e do abrigo
        Shelter shelter;           // o abrigo aplicado neste tique
        CellClimate sheltered;     // o lugar que o nucleo recebeu: estado + abrigo
        // Inside a shelter: what was added to magic_bonus so the heat
        // received reaches the target unscaled (ShelterHeatOffset). 0 outside.
        float shelter_heat_offset = 0.0f;
        // D156/D157, for the tick dump: whether the wet-cold rule held the
        // warming this tick, and the cold factor on the drying.
        bool wet_cold_hold = false;
        float cold_drying = 1.0f;
        // D160: the water's balance this tick, every term, and its level.
        WetnessStep wet;
        WetnessLevel wet_level = WetnessLevel::Seco;
        // What the lasting spells put into magic_bonus, before the offset.
        MagicHeat magic;
        ClothingTotals clothing;
        // D166: the steady-rain clock after this tick, its progress used in
        // this tick (from the clock before), and the weight on the wetness.
        float rain_seconds = 0.0f;
        float rain_progress = 0.0f;
    };

    Assembled Assemble(const Harvest& harvest,
        const ActorThermalState& state,
        CellTemperatureState& cells,
        float delta_seconds,
        const MapperParams& mapper,
        const Engine::Thermal::ThermalParams& thermal);

    // O estado seguinte. A umidade ja foi andada no Assemble e vem do input.
    ActorThermalState Advance(const Engine::Thermal::ThermalInput& input, const Engine::Thermal::ThermalOutput& output);
    // D166: the same, carrying the steady-rain clock of the tick.
    ActorThermalState Advance(const Assembled& assembled, const Engine::Thermal::ThermalOutput& output);

    // Onde o corpo assentaria se as entradas deste tique ficassem paradas: o
    // mesmo tique com um delta enorme, partindo de onde o corpo esta agora.
    // E a forma que a suite ja usa para ler o alvo sem esperar
    // (Mapper_Ladder_*), exposta para o despejo - a escada de T011 se le no
    // primeiro tique de cada caso, e nao depois de 15 min de inercia em jogo
    // (decisao D021). Nao muda estado nenhum.
    Engine::Thermal::ThermalOutput ProjectSettled(const Engine::Thermal::ThermalInput& input,
        const Engine::Thermal::ThermalOutput& output,
        const Engine::Thermal::ThermalParams& thermal);
}
