#pragma once
// StageEffect.h
// Longwinter - Apply (pure)
//
// D170: the text of the display-only effect each stage puts in Active
// Effects. The ledger (D071) is still what bites; this only says, in the
// player's words, what the stage is doing right now. Pure: the runtime hands
// in the stage and the consequences this tick evaluated, and shows what comes
// back. An empty text means the stage does nothing worth a line, and no
// effect is shown.

#include "Apply/ConsequenceParams.h"
#include "Apply/Consequences.h"
#include "Engine/Thermal/ThermalTypes.h"

#include <string>

namespace Longwinter::Apply
{
    std::string StageEffectText(Engine::Thermal::Stage stage,
        const Consequences& consequences,
        const ConsequenceParams& params,
        Engine::Thermal::Difficulty difficulty);
}
