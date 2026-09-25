#include "Apply/NpcConsequences.h"

namespace Longwinter::Apply
{
    Consequences EvaluateNpc(const Engine::Thermal::ThermalOutput& output,
        const ConsequenceInput& input,
        const ConsequenceParams& params)
    {
        // The player's evaluation is the source of the one number we keep;
        // its own faint clock is thrown away with everything else it says.
        ConsequenceState scratch;
        const Consequences full = Evaluate(output, input, params, scratch);

        // Built up from empty: a new consequence reaches the NPC only by
        // being copied here, never by being added to the player's table.
        Consequences npc;
        npc.magicka_regen_penalty = full.magicka_regen_penalty;
        npc.heat_regime = full.heat_regime;
        return npc;
    }
}
