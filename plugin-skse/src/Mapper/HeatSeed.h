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
#include <optional>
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
        bool warms_hands = false;    // a stationary hearth, fire or equivalent
    };

    std::span<const HeatSeedEntry> HeatSeed();

    struct HandWarmingFire
    {
        std::uint32_t ref;
        std::uint32_t base;
        float real_distance_units;
    };

    // A fonte termica pode ter a distancia ajustada pela lona. O gesto
    // usa a distancia real colhida no mesmo passe.
    struct NearbyHeat
    {
        HeatTier tier = HeatTier::Other;
        float distance_units = 0.0f; // unidades do jogo
        std::optional<HandWarmingFire> hand_warming_fire;
        bool own_lit_fire = false;
    };

    std::optional<HandWarmingFire> FindHandWarmingFire(std::span<const NearbyHeat> nearby, std::uint32_t current = 0);
    bool HandWarmingInReach(const std::optional<HandWarmingFire>& fire);

    float HeatTierOutput(HeatTier tier, const MapperParams& params);

    // Unidades -> metros (D016) e faixa -> saida; descarta o que esta alem
    // do raio de busca.
    Engine::Thermal::ThermalHeatSources BuildHeatSources(const std::vector<NearbyHeat>& nearby,
        const MapperParams& params, bool own_lit_only = false);
}
