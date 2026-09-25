// test_mapper_worn_armor.cpp
// Two readers of worn clothing - the player's, slot by slot, and the NPC's,
// one pass - on the SAME inventory, compared piece by piece and in order.
// Comparing the total insulation would pass two different sets that happen
// to add up the same; the day the player and the NPC disagree on what counts
// as clothing, only this case says so.
//
// WHAT THESE CASES DO NOT PROVE: that either reader agrees with the ENGINE.
// The player's reader in the game asks Actor::GetWornArmor once per slot;
// WornBySlotScan is that lookup's body rewritten as plain code (per slot,
// the first worn armor in inventory order that covers it). A green run here
// says the two PURE readings agree - not that the engine answers like them.
// That half is measured in the game.

#include "TestFramework.h"

#include "Mapper/WornArmor.h"

#include <cstdint>
#include <random>

using namespace Longwinter::Mapper;

namespace
{
    constexpr std::uint32_t Slot(int bit) { return 1u << bit; }

    void CheckSame(const std::vector<InventoryArmor>& inventory)
    {
        const auto scan = WornBySlotScan(inventory);
        const auto pass = WornOnePass(inventory);
        LW_CHECK_EQ(pass.size(), scan.size());
        for (std::size_t i = 0; i < scan.size() && i < pass.size(); ++i) {
            LW_CHECK_EQ(pass[i], scan[i]);
        }
    }
}

// The cases that could split the two: an unworn piece in the way, two worn
// pieces over one slot (the first in inventory order wins, in both), a piece
// over several slots kept once, and a piece that owns no slot of its own.
LW_TEST(Mapper_WornArmor_TheTwoPureReadersAgree_SlotBySlot_OnTheTrickyCases)
{
    const std::vector<InventoryArmor> inventory = {
        { Slot(2), false },                       // 0: a spare cuirass in the pack
        { Slot(2) | Slot(3), true },              // 1: a robe over body and hands
        { Slot(3), true },                        // 2: gloves, the hands already owned by the robe
        { Slot(0) | Slot(1) | Slot(12), true },   // 3: a hood over head, hair and circlet slot
        { Slot(7), true },                        // 4: boots
        { 0, true },                              // 5: an armor with no biped slot
        { Slot(30), true },                       // 6: a mod slot
    };
    const auto scan = WornBySlotScan(inventory);
    const std::vector<std::size_t> expected = { 3, 1, 4, 6 };
    LW_CHECK_EQ(scan.size(), expected.size());
    for (std::size_t i = 0; i < expected.size() && i < scan.size(); ++i) {
        LW_CHECK_EQ(scan[i], expected[i]);
    }
    CheckSame(inventory);
}

LW_TEST(Mapper_WornArmor_TheTwoPureReadersAgree_OnEmptyAndNaked)
{
    CheckSame({});
    CheckSame({ { Slot(2), false }, { Slot(7), false } });
    LW_CHECK(WornOnePass({ { Slot(2), false } }).empty());
}

// A thousand random inventories, overlaps and all: the two stay equal.
LW_TEST(Mapper_WornArmor_TheTwoPureReadersAgree_OnRandomInventories)
{
    std::mt19937 rng(20260925);
    std::uniform_int_distribution<int> size(0, 12);
    std::uniform_int_distribution<int> bits(0, 3);
    std::uniform_int_distribution<int> bit(0, 31);
    std::bernoulli_distribution worn(0.7);
    for (int round = 0; round < 1000; ++round) {
        std::vector<InventoryArmor> inventory(static_cast<std::size_t>(size(rng)));
        for (auto& armor : inventory) {
            for (int b = bits(rng); b > 0; --b) {
                armor.slot_mask |= Slot(bit(rng));
            }
            armor.worn = worn(rng);
        }
        CheckSame(inventory);
    }
}
