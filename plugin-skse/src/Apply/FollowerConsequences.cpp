#include "Apply/FollowerConsequences.h"

namespace Longwinter::Apply
{
    FollowerConsequences EvaluateFollower(const Engine::Thermal::ThermalOutput& output,
        const ConsequenceInput& input,
        const ConsequenceParams& params,
        ConsequenceState& state)
    {
        FollowerConsequences out;
        out.consequences = Evaluate(output, input, params, state);
        out.down = out.consequences.kill;
        out.consequences.kill = false;
        out.consequences.frostbite_health_penalty = 0.0f;
        out.consequences.cast_time_offset = 0.0f;
        return out;
    }
}
