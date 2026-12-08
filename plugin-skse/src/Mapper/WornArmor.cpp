#include "Mapper/WornArmor.h"

#include <algorithm>
#include <array>
#include <optional>

namespace Longwinter::Mapper
{
    namespace
    {
        constexpr std::uint32_t kSlotCount = 32;

        void KeepOnce(std::vector<std::size_t>& kept, std::size_t index)
        {
            if (std::ranges::find(kept, index) == kept.end()) {
                kept.push_back(index);
            }
        }

        void KeepOuterCloaks(const std::vector<InventoryArmor>& inventory, std::vector<std::size_t>& kept)
        {
            for (std::size_t i = 0; i < inventory.size(); ++i) {
                if (inventory[i].worn && inventory[i].outer_cloak) {
                    KeepOnce(kept, i);
                }
            }
        }
    }

    std::vector<std::size_t> WornBySlotScan(const std::vector<InventoryArmor>& inventory)
    {
        std::vector<std::size_t> kept;
        for (std::uint32_t bit = 0; bit < kSlotCount; ++bit) {
            const std::uint32_t slot = 1u << bit;
            for (std::size_t i = 0; i < inventory.size(); ++i) {
                if (inventory[i].worn && (inventory[i].slot_mask & slot) != 0) {
                    KeepOnce(kept, i);
                    break; // the lookup answers with the first match
                }
            }
        }
        KeepOuterCloaks(inventory, kept);
        return kept;
    }

    std::vector<std::size_t> WornOnePass(const std::vector<InventoryArmor>& inventory)
    {
        // Each slot goes to the first worn armor, in inventory order, that
        // covers it; then the owners are listed in slot order.
        std::array<std::optional<std::size_t>, kSlotCount> owner{};
        for (std::size_t i = 0; i < inventory.size(); ++i) {
            if (!inventory[i].worn) {
                continue;
            }
            for (std::uint32_t bit = 0; bit < kSlotCount; ++bit) {
                if ((inventory[i].slot_mask & (1u << bit)) != 0 && !owner[bit]) {
                    owner[bit] = i;
                }
            }
        }
        std::vector<std::size_t> kept;
        for (const auto& slot_owner : owner) {
            if (slot_owner) {
                KeepOnce(kept, *slot_owner);
            }
        }
        KeepOuterCloaks(inventory, kept);
        return kept;
    }
}
