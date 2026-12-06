#include "Mapper/LoadArm.h"

#include <cmath>

namespace Longwinter::Mapper
{
    void BeginLoad(LoadArmGate& gate)
    {
        gate = {};
    }

    ArmAction OnLoadMessage(LoadArmGate& gate)
    {
        if (gate.armed_this_load) {
            return ArmAction::AlreadyArmed;
        }
        gate.armed_this_load = true;
        gate.source = ArmSource::Message;
        gate.ready_seconds = 0.0f;
        return ArmAction::Arm;
    }

    ArmAction OnFrame(LoadArmGate& gate, bool world_ready, float frame_seconds, float grace_seconds)
    {
        if (gate.armed_this_load) {
            return ArmAction::None;
        }
        if (!world_ready) {
            gate.ready_seconds = 0.0f;
            return ArmAction::None;
        }
        if (std::isfinite(frame_seconds) && frame_seconds > 0.0f) {
            gate.ready_seconds += frame_seconds;
        }
        if (gate.ready_seconds < grace_seconds) {
            return ArmAction::None;
        }
        gate.armed_this_load = true;
        gate.source = ArmSource::Fallback;
        gate.ready_seconds = 0.0f;
        return ArmAction::Arm;
    }
}
