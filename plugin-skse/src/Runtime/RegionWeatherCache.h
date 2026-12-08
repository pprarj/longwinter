#pragma once

#include "Mapper/CellClimate.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace Longwinter::Runtime
{
    struct RegionWeatherCacheEntry
    {
        struct Global
        {
            std::uint32_t region;
            const float* value;
            float weight;
        };

        Mapper::RegionShare share;
        // Links into loaded form data. Cleared with the Reader's load/reset
        // caches. Cells with static weather keep this vector empty.
        std::vector<Global> globals;

        std::optional<std::uint32_t> ChangedRegion() const
        {
            for (const auto& global : globals) {
                if (Mapper::RegionWeatherWeight(0, *global.value) != global.weight) {
                    return global.region;
                }
            }
            return std::nullopt;
        }
    };
}
