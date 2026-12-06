#pragma once

#include <cstdint>

namespace Longwinter::Apply
{
    constexpr bool IsWalkingStick(std::uint32_t item, std::uint32_t core, std::uint32_t studio)
    {
        return item != 0 && (item == core || item == studio);
    }

    constexpr bool WornWalkingStick(std::uint32_t item, std::uint32_t core, std::uint32_t studio, int count, bool worn)
    {
        return IsWalkingStick(item, core, studio) && count > 0 && worn;
    }

    struct WalkingStickEffects
    {
        int active = 0;
        float magnitude = 0.0f;

        void Observe(std::uint32_t spell, std::uint32_t ability, float amount)
        {
            if (spell != 0 && spell == ability) {
                ++active;
                magnitude += amount;
            }
        }
    };
}
