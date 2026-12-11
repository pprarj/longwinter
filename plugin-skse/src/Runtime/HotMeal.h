#pragma once
// HotMeal.h
// Longwinter - Runtime
//
// Fase 15 (D280-D284): hot food and hot drink on the player. Eating an item
// of [Comida] sComidas, or drinking one of sBebidas, renews its clock: a
// GLOB of Longwinter_Core.esp holding the GAME hour it ends, so it rides in
// the save like the debt (D071). The tick reads the clocks into the harvest
// and shows Warm Inside in Active Effects while one runs (D170, D177).

#include "Mapper/Food.h"

#include <memory>
#include <unordered_map>

namespace RE
{
    class PlayerCharacter;
}

namespace Longwinter::Runtime::HotMeal
{
    // The TESEquipEvent sink. Called once, on data loaded.
    void Register();

    struct Now
    {
        bool food = false;
        bool drink = false;
        bool alcohol = false;
        float food_left = 0.0f;  // game hours
        float drink_left = 0.0f; // game hours
        float alcohol_left = 0.0f;
    };

    // The clocks against the calendar. Logs FOOD end when one runs out.
    Now Read();

    using CardKinds = std::unordered_map<std::uint32_t, Mapper::HotKind>;
    std::shared_ptr<const CardKinds> CardItems();
    Mapper::HotClocks CardClocks();

    // Clear per-load observations and reconcile the saved clocks and ability.
    void Reset();

    // Reflect the saved clocks in a single timed display effect.
    void RefreshDisplay(RE::PlayerCharacter* player, const Now& hot, std::optional<float> warmth, bool counts);
}
