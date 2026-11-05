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
#include "Engine/Thermal/ThermalParams.h"
#include "Engine/Thermal/ThermalTypes.h"

#include <string>

namespace Longwinter::Apply
{
    std::string StageEffectText(Engine::Thermal::Stage stage,
        const Consequences& consequences,
        const ConsequenceParams& params,
        Engine::Thermal::Difficulty difficulty);

    // The three states that bite outside the stage, each with its own
    // display-only effect beside the stage's. Same rule as the stage: an
    // empty text shows no effect, and the ledger stays the source.

    // Frostbite: the maximum health held while the penalty lasts, in any
    // stage (D064, D083). The stage text no longer repeats it.
    std::string FrostbiteEffectText(const Consequences& consequences);

    // The named levels of the clothing's water, the same as
    // Mapper::WetnessLevel (the Mapper sits above this layer, so the runtime
    // passes the level in).
    enum class WetLevel
    {
        Seco,
        Umido,
        Molhado,
        Encharcado
    };

    // Wet clothing: the level, and what the water does to the cold today -
    // the insulation it takes, the cold target it worsens, the warming it
    // holds (D156), the warmth drying costs (D160). `wetness` and
    // `wet_weight` as in ThermalInput.
    std::string WetEffectText(WetLevel level, float wetness, float wet_weight,
        const Engine::Thermal::ThermalParams& thermal);

    // Exposure debt: the slower recovery while any debt is left (D066).
    std::string DebtEffectText(float debt, const ConsequenceParams& params);
}
