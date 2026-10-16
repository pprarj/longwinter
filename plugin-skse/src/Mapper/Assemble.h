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
        // Fase 8: perk bonuses read by Reader, applied by Assemble (D136).
        struct PerkBonus
        {
            float insulation = 0.0f; // +clothing_insulation (cold side)
            float sealing = 0.0f;    // +clothing_sealing [0,1]
            float hot_drink = 0.0f;  // +hot_drink_bonus
            float magic = 0.0f;      // +magic_bonus
        } perk;
        // Fase 10 Etapa C (D134) - rescue geography, MINIMO: only water + exit.
        // Estrada/sombra adiadas (veredito B). Agua = pontual GetWaterHeight +
        // IsSwimming fallback; saida = interior door with ExtraTeleport.
        // No estrada, no havok ray for shade; shade = sunny_day existente.
        bool near_water = false;              // water under feet (pontual)
        float water_height = 0.0f;            // last GetWaterHeight result (0 if none)
        bool has_water_flag = false;          // cellFlags & kHasWater
        bool is_swimming = false;             // ActorState::IsSwimming fallback
        bool near_exit = false;               // interior door with kTeleport in range
        float nearest_exit_distance_m = -1.0f; // meters, -1 if none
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
        // What the lasting spells put into magic_bonus, before the offset.
        MagicHeat magic;
        ClothingTotals clothing;
    };

    Assembled Assemble(const Harvest& harvest,
        const ActorThermalState& state,
        CellTemperatureState& cells,
        float delta_seconds,
        const MapperParams& mapper,
        const Engine::Thermal::ThermalParams& thermal);

    // O estado seguinte. A umidade ja foi andada no Assemble e vem do input.
    ActorThermalState Advance(const Engine::Thermal::ThermalInput& input, const Engine::Thermal::ThermalOutput& output);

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
