#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace Longwinter::Runtime::CampPersistence
{
    struct BedLink
    {
        std::uint32_t art, marker, tent, slot;
    };

    struct KitOrigin
    {
        std::uint32_t placed, holder, kit_local;
    };

    struct WardrobeLink
    {
        std::uint32_t storage, tent, empty, hung;
    };

    void Install();
    void Remember(BedLink link);
    void Remember(KitOrigin origin);
    std::optional<BedLink> FindBed(std::uint32_t art);
    std::optional<BedLink> FindMarker(std::uint32_t marker);
    std::optional<KitOrigin> TakeKit(std::uint32_t placed);
    void Forget(std::uint32_t placed);
    void SetBedRestMarker(std::uint32_t marker);
    std::uint32_t BedRestMarker();
    void Remember(WardrobeLink link);
    std::optional<WardrobeLink> FindWardrobe(std::uint32_t reference);
    std::vector<WardrobeLink> Wardrobes();
    void ForgetWardrobe(std::uint32_t storage);
}
