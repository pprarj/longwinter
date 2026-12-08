#pragma once

// WornArmor.h
// Longwinter - Mapper (pure)
//
// Which armors an actor wears, slot by slot - decided over a plain list the
// runtime builds from the actor's inventory, in the inventory's own order.
//
// Each biped slot goes to the first worn armor covering it. Keep a piece once
// even if it wins several slots. Also keep every recognized outer cloak so
// the mapper can compare layers when a mod allows overlapping worn slots.

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Longwinter::Mapper
{
    struct InventoryArmor
    {
        std::uint32_t slot_mask = 0; // the biped slots the armor covers
        bool worn = false;           // count above zero and marked worn
        bool outer_cloak = false;
    };

    // The reference scan uses the engine's per-slot order.
    std::vector<std::size_t> WornBySlotScan(const std::vector<InventoryArmor>& inventory);

    // The runtime's one-pass reading uses the same inventory order.
    std::vector<std::size_t> WornOnePass(const std::vector<InventoryArmor>& inventory);
}
