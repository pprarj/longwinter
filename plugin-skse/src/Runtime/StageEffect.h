#pragma once
// StageEffect.h
// Longwinter - Runtime
//
// D170: the stage's display-only ability. One ability per stage that has a
// consequence (Longwinter_Core.esp); the player carries the one of the stage
// they are in, whose effect description says what the stage does now. It
// applies nothing - the ledger is the source.

#include "Engine/Thermal/ThermalTypes.h"

#include <array>
#include <cstddef>
#include <string>

namespace RE
{
    class PlayerCharacter;
}

namespace Longwinter::Runtime::StageEffect
{
    // Carry the stage's ability with this text, and none of the others. An
    // empty text carries none. Idempotent: called every tick, it also
    // reconciles whatever a save brought back.
    void Show(RE::PlayerCharacter* player, Engine::Thermal::Stage stage, const std::string& text);

    // The states that bite outside the stage, each with its own
    // display-only ability beside the stage's: frostbite, wet clothing,
    // exposure debt. The index of each in ShowConditions' array.
    enum class Condition : std::size_t
    {
        Frostbite,
        Wet,
        Debt,
        // D257: one per frostbitten part, in Apply::BodyPart order.
        FrostHead,
        FrostBody,
        FrostHands,
        FrostFeet,
        // D341: the cold damage while the stage deals it.
        ColdDamage,
        Heatstroke,
        Count
    };
    inline constexpr std::size_t kConditionCount = static_cast<std::size_t>(Condition::Count);

    // D340 (sonda): on every Magic menu open, log each active effect the
    // player carries - ours and the others - so a round says whether ours were
    // live while the menu showed. Registered at kDataLoaded.
    void RegisterMenuProbe();

    // Carry each condition's ability whose text is not empty, with that
    // text, and drop the rest. Idempotent, like Show.
    void ShowConditions(RE::PlayerCharacter* player, const std::array<std::string, kConditionCount>& texts);

    // Carry none of them, stage or condition (switch off, consequences off).
    void Clear(RE::PlayerCharacter* player);
}
