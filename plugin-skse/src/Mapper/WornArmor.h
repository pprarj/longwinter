#pragma once

// WornArmor.h
// Longwinter - Mapper (pure)
//
// Which armors an actor wears, slot by slot - decided over a plain list the
// runtime builds from the actor's inventory, in the inventory's own order.
//
// There are two readers, and they must agree. The player's asks the engine
// once per biped slot (32 calls, each rebuilding the whole inventory): for
// each slot, the first worn armor in inventory order that covers it, a piece
// covering several slots kept once, at its first slot. The NPC's reads the
// inventory once, because it runs for every actor near the player. The two
// functions below are those two readings; the bench holds them equal, slot
// by slot, on the same inventory.

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Longwinter::Mapper
{
    struct InventoryArmor
    {
        std::uint32_t slot_mask = 0; // the biped slots the armor covers
        bool worn = false;           // count above zero and marked worn
    };

    // The player's reading: slot by slot, as the engine's per-slot lookup
    // answers it. Indices into `inventory`, in the order the pieces are kept.
    std::vector<std::size_t> WornBySlotScan(const std::vector<InventoryArmor>& inventory);

    // The NPC's reading: one pass over the inventory, same answer.
    std::vector<std::size_t> WornOnePass(const std::vector<InventoryArmor>& inventory);
}
