#pragma once

// HeatSeed.h
// Longwinter - Mapper (Fase 2)
//
// A semente de fontes de calor: copia ESTATICA das FormLists de fonte de
// calor do Campfire (M5), feita uma vez, com a origem registrada. O
// Campfire NUNCA e lido em tempo de execucao (D-3) - a semente so aponta
// para objetos do jogo base, e os objetos do proprio Campfire.esm ficaram de
// fora (eles nao existem sem o Campfire).

#include "Engine/Thermal/ThermalTypes.h"
#include "Mapper/MapperParams.h"

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace Longwinter::Mapper
{
    enum class HeatTier
    {
        Large,
        Medium,
        Small,
        Other
    };

    const char* ToString(HeatTier tier);

    struct HeatSeedEntry
    {
        std::uint32_t local_form_id; // sem o indice de load order
        std::string_view plugin;     // master que define o objeto
        HeatTier tier;
        std::string_view editor_id;  // so para log e para o T010
    };

    std::span<const HeatSeedEntry> HeatSeed();

    // Uma fonte perto do ator, como o leitor a encontrou.
    struct NearbyHeat
    {
        HeatTier tier = HeatTier::Other;
        float distance_units = 0.0f; // unidades do jogo
    };

    float HeatTierOutput(HeatTier tier, const MapperParams& params);

    // Unidades -> metros (D016) e faixa -> saida; descarta o que esta alem
    // do raio de busca.
    Engine::Thermal::ThermalHeatSources BuildHeatSources(const std::vector<NearbyHeat>& nearby, const MapperParams& params);
}
