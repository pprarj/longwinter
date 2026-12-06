#include "Mapper/ExternalFire.h"

#include <algorithm>
#include <cmath>

namespace Longwinter::Mapper
{
    std::span<const ExternalFireBase> ExternalFireBases(ExternalCamp camp, std::size_t resolved_shells)
    {
        // Campfire's four SetFuel states, using the heat ranks of their paired
        // lights. Wayfarer 3.9's burning MSTT is distinct from its firepit.
        static constexpr ExternalFireBase campfire[]{
            { 0x032333, HeatTier::Small }, { 0x032334, HeatTier::Small }, { 0x05C8D6, HeatTier::Small },
            { 0x0328A6, HeatTier::Medium }, { 0x0328A8, HeatTier::Medium }, { 0x05C8D8, HeatTier::Medium },
            { 0x0328B9, HeatTier::Medium }, { 0x040013, HeatTier::Medium },
            { 0x033E67, HeatTier::Large }, { 0x033E69, HeatTier::Large }, { 0x06ABB2, HeatTier::Large }
        };
        static constexpr ExternalFireBase wayfarer[]{ { 0x00006E, HeatTier::Medium } };
        if (!resolved_shells) {
            return {};
        }
        return camp == ExternalCamp::Campfire ? std::span<const ExternalFireBase>(campfire)
                                               : std::span<const ExternalFireBase>(wayfarer);
    }

    void AddExternalFire(std::vector<ExternalFire>& fires, const ExternalFire& candidate)
    {
        const auto same_fire = [&candidate](const ExternalFire& current) {
            const auto& a = current.position;
            const auto& b = candidate.position;
            // Fuel replacement reuses the same anchor. Leave nearby fires of
            // the other mod, and separate anchors of this mod, independent.
            constexpr float replacement_units = 8.0f;
            return current.ref == candidate.ref || (current.camp == candidate.camp &&
                std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]) <= replacement_units);
        };
        const auto match = std::ranges::find_if(fires, same_fire);
        if (match == fires.end()) {
            fires.push_back(candidate);
        } else if (candidate.heat.tier < match->heat.tier ||
            (candidate.heat.tier == match->heat.tier && candidate.ref < match->ref)) {
            *match = candidate;
        }
    }
}
