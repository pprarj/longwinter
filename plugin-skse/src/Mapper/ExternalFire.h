#pragma once

#include "Mapper/HeatSeed.h"

#include <array>

namespace Longwinter::Mapper
{
    enum class ExternalCamp
    {
        Campfire,
        Wayfarer
    };

    struct ExternalFireBase
    {
        std::uint32_t local_id;
        HeatTier tier;
    };

    std::span<const ExternalFireBase> ExternalFireBases(ExternalCamp camp, std::size_t resolved_shells);

    struct ExternalFire
    {
        ExternalCamp camp;
        std::uint32_t ref;
        std::array<float, 3> position;
        NearbyHeat heat;
    };

    void AddExternalFire(std::vector<ExternalFire>& fires, const ExternalFire& candidate);
}
