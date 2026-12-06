#pragma once

#include "Mapper/Camp.h"

#include <array>
#include <cstdint>
#include <iosfwd>
#include <optional>
#include <vector>

namespace Longwinter::Mapper
{
    struct ExternalTent
    {
        std::uint32_t local_id = 0;
        Shelter shelter;
        float floor = 0.0f;
        float ceiling = 0.0f;
        std::vector<GroundPoint> outline;
    };

    using TentPoint = std::array<float, 3>;
    using TentAxes = std::array<TentPoint, 3>;

    // Rows use local units of the NIF. Invalid files fail as a whole.
    std::optional<std::vector<ExternalTent>> ReadExternalTents(std::istream& catalogue, bool plugin_loaded);

    constexpr bool ExternalCampRefIsLive(bool dynamic, bool loaded, bool disabled, bool removed)
    {
        return dynamic && loaded && !disabled && !removed;
    }

    bool InsideExternalTent(const ExternalTent& tent, const TentPoint& offset, const TentAxes& rotation, float scale);
    bool PreferExternalTent(const Shelter& candidate, const Shelter& current);
}
