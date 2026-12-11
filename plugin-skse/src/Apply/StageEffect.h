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

#include <array>
#include <cstddef>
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
    std::string HeatstrokeEffectText(const ThermalRecovery& recovery, const Consequences& consequences);

    // D257: the text of one frostbitten part at `grade` (empty at 0): the
    // grade, what it takes now, and how it heals.
    std::string FrostbitePartText(BodyPart part, int grade, const ConsequenceParams& params,
        Engine::Thermal::Difficulty difficulty);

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

    // D341: the cold damage, named on its own line while the stage deals it
    // (empty when the stage deals none).
    std::string ColdDamageEffectText(Engine::Thermal::Stage stage, const ConsequenceParams& params,
        Engine::Thermal::Difficulty difficulty);

    // D325: what a tick does with one display ability of ours. Skip: the
    // form did not resolve, and nothing of it reaches the engine - not the
    // add, not the remove. Keep: it already is as wanted.
    enum class CarryAction
    {
        Skip,
        Keep,
        Add,
        Remove
    };
    CarryAction PlanCarry(bool resolved, bool has, bool want);

    // D325: how many abilities resolved (the spell and its effect both) -
    // the number the log says, not the number the code expects.
    template <std::size_t N>
    std::size_t CountResolved(const std::array<bool, N>& resolved)
    {
        std::size_t n = 0;
        for (const bool ok : resolved) {
            n += ok ? 1 : 0;
        }
        return n;
    }
}
