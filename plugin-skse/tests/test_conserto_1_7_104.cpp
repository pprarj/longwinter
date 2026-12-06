// test_conserto_1_7_104.cpp
// Longwinter - the cycle arms once per load, with or without the load
// message (Fase 11, conserto 1.7.104).

#include "TestFramework.h"

#include "Mapper/LoadArm.h"

#include <limits>

namespace
{
    namespace M = Longwinter::Mapper;

    // Runs `frames` ready frames of `dt` seconds and counts the arms.
    int ReadyFrames(M::LoadArmGate& gate, int frames, float dt)
    {
        int arms = 0;
        for (int i = 0; i < frames; ++i) {
            arms += M::OnFrame(gate, true, dt) == M::ArmAction::Arm ? 1 : 0;
        }
        return arms;
    }
}

LW_TEST(conserto_1_7_104_message_before_fallback_arms_once)
{
    M::LoadArmGate gate;
    M::BeginLoad(gate);
    LW_CHECK(M::OnLoadMessage(gate) == M::ArmAction::Arm);
    LW_CHECK(gate.source == M::ArmSource::Message);
    LW_CHECK_EQ(ReadyFrames(gate, 600, 1.0f / 60.0f), 0);
}

LW_TEST(conserto_1_7_104_message_after_fallback_does_not_repeat)
{
    M::LoadArmGate gate;
    M::BeginLoad(gate);
    LW_CHECK_EQ(ReadyFrames(gate, 180, 1.0f / 60.0f), 1);
    LW_CHECK(gate.source == M::ArmSource::Fallback);
    LW_CHECK(M::OnLoadMessage(gate) == M::ArmAction::AlreadyArmed);
    LW_CHECK(M::OnLoadMessage(gate) == M::ArmAction::AlreadyArmed);
    LW_CHECK(gate.source == M::ArmSource::Fallback);
}

LW_TEST(conserto_1_7_104_message_absent_fallback_arms_after_grace)
{
    M::LoadArmGate gate;
    M::BeginLoad(gate);
    // Not ready (loading screen, main menu, no cell): nothing, however long.
    for (int i = 0; i < 1000; ++i) {
        LW_CHECK(M::OnFrame(gate, false, 0.1f) == M::ArmAction::None);
    }
    // Ready, but under the grace: nothing yet.
    LW_CHECK_EQ(ReadyFrames(gate, 10, 0.1f), 0);
    // A not-ready frame restarts the grace.
    LW_CHECK(M::OnFrame(gate, false, 0.1f) == M::ArmAction::None);
    LW_CHECK_EQ(ReadyFrames(gate, 19, 0.1f), 0);
    LW_CHECK_EQ(ReadyFrames(gate, 2, 0.1f), 1);
    LW_CHECK(gate.armed_this_load);
    // Exactly one arm for the rest of the load.
    LW_CHECK_EQ(ReadyFrames(gate, 1000, 0.1f), 0);
}

LW_TEST(conserto_1_7_104_bad_frame_time_does_not_count)
{
    M::LoadArmGate gate;
    M::BeginLoad(gate);
    LW_CHECK(M::OnFrame(gate, true, -5.0f) == M::ArmAction::None);
    LW_CHECK(M::OnFrame(gate, true, std::numeric_limits<float>::quiet_NaN()) == M::ArmAction::None);
    LW_CHECK(M::OnFrame(gate, true, std::numeric_limits<float>::infinity()) == M::ArmAction::None);
    LW_CHECK(!gate.armed_this_load);
}

LW_TEST(conserto_1_7_104_two_loads_in_a_row)
{
    M::LoadArmGate gate;
    // First load: no message, the fallback arms.
    M::BeginLoad(gate);
    LW_CHECK_EQ(ReadyFrames(gate, 30, 0.1f), 1);
    // Second load (kPreLoadGame or the main menu): the fallback is valid again.
    M::BeginLoad(gate);
    LW_CHECK(!gate.armed_this_load);
    LW_CHECK_EQ(ReadyFrames(gate, 30, 0.1f), 1);
    // Third load: the message arrives first, the fallback stays out.
    M::BeginLoad(gate);
    LW_CHECK(M::OnLoadMessage(gate) == M::ArmAction::Arm);
    LW_CHECK_EQ(ReadyFrames(gate, 30, 0.1f), 0);
    // Fourth load: a repeated message in the same load is skipped.
    M::BeginLoad(gate);
    LW_CHECK(M::OnLoadMessage(gate) == M::ArmAction::Arm);
    LW_CHECK(M::OnLoadMessage(gate) == M::ArmAction::AlreadyArmed);
}
