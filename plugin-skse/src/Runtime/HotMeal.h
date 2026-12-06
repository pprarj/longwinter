#pragma once
// HotMeal.h
// Longwinter - Runtime
//
// Fase 15 (D280-D284): hot food and hot drink on the player. Eating an item
// of [Comida] sComidas, or drinking one of sBebidas, renews its clock: a
// GLOB of Longwinter_Core.esp holding the GAME hour it ends, so it rides in
// the save like the debt (D071). The tick reads the clocks into the harvest
// and shows Warm Inside in Active Effects while one runs (D170, D177).

#include <string>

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
        float food_left = 0.0f;  // game hours
        float drink_left = 0.0f; // game hours
    };

    // The clocks against the calendar. Logs FOOD end when one runs out.
    Now Read();

    // Carry Warm Inside with this text; an empty text drops it. Idempotent.
    void Show(RE::PlayerCharacter* player, const std::string& text);
}