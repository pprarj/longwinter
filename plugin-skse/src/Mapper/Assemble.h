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
#include "Mapper/CellClimate.h"
#include "Mapper/Clothing.h"
#include "Mapper/HeatSeed.h"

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
        ActivityState activity;
        std::string race_editor_id;
        bool has_vampire_keyword = false;
    };

    // O estado por ator que atravessa tiques (so o jogador nesta fase).
    // Vive em memoria; o formato no co-save e decisao cara e fica para
    // quando houver o que guardar (Docs\DECISIONS.md D017).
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
        CellClimate cell;          // a derivada, antes do estado por celula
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
}
