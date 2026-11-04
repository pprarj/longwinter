#pragma once
// StageEffect.h
// Longwinter - Runtime
//
// D170: the stage's display-only ability. One ability per stage that has a
// consequence (Longwinter_Core.esp); the player carries the one of the stage
// they are in, whose effect description says what the stage does now. It
// applies nothing - the ledger is the source.

#include "Engine/Thermal/ThermalTypes.h"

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

    // Carry none of them (switch off, consequences off).
    void Clear(RE::PlayerCharacter* player);
}
