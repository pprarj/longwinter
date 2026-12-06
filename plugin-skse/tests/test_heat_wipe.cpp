#include "TestFramework.h"

#include "Apply/HeatWipePose.h"
#include "Apply/Visual.h"
#include "Mapper/Ini.h"
#include "Mapper/SettingsCatalog.h"

namespace Wipe = Longwinter::Apply::HeatWipe;
namespace A = Longwinter::Apply;
namespace M = Longwinter::Mapper;
using namespace DirectX;

namespace
{
    std::array<Wipe::JointTransform, Wipe::JointCount> StandingRig()
    {
        constexpr XMFLOAT4 identity{ 0, 0, 0, 1 };
        constexpr XMFLOAT4 scale{ 1, 1, 1, 0 };
        return {{
            { { 0, 0, 0, 0 }, identity, scale },
            { { 0, 2, 8, 0 }, identity, scale },
            { { 0, 2, 10, 0 }, identity, scale },
            { { 0, 1, 14, 0 }, identity, scale },
            { { 0, 3, 8, 0 }, identity, scale },
            { { 5, 0, 8, 0 }, identity, scale },
            { { 9, 0, 0, 0 }, identity, scale },
            { { 0, 0, -22, 0 }, identity, scale },
            { { 0, 0, -16, 0 }, identity, scale }
        }};
    }

    XMVECTOR Wrist(const std::array<Wipe::JointTransform, Wipe::JointCount>& rig, const Wipe::Result& pose)
    {
        const auto upper = XMLoadFloat4(&pose.upper);
        const auto forearm = Wipe::Detail::Compose(upper, XMLoadFloat4(&pose.forearm));
        const auto elbow = XMVectorAdd(XMVectorSet(14, 4, 26, 0), XMVector3Rotate(XMLoadFloat4(&rig[Wipe::Forearm].position), upper));
        return XMVectorAdd(elbow, XMVector3Rotate(XMLoadFloat4(&rig[Wipe::Hand].position), forearm));
    }
}

LW_TEST(HeatWipe_TracksBrowFromDifferentArmPhases)
{
    auto rig = StandingRig();
    constexpr float contact = (Wipe::kContactStart + Wipe::kContactEnd) * 0.5f;
    for (bool female : { false, true }) {
        const auto& geometry = female ? Wipe::Detail::kFemaleBrow : Wipe::Detail::kMaleBrow;
        const auto expected = XMVectorAdd(XMVectorSet(0, 8, 40, 0), XMVectorAdd(
            XMVectorLerp(XMLoadFloat3(&geometry.brow[8]), XMLoadFloat3(&geometry.brow[9]), .5f),
            XMVectorSubtract(XMVectorScale(XMLoadFloat3(&geometry.front), female ? 2.f : 1.75f),
                XMVectorScale(XMLoadFloat3(&geometry.sweep_axis), 5.f))));
        for (float arm_phase : { -.55f, .0f, .65f }) {
            XMStoreFloat4(&rig[Wipe::UpperArm].orientation, XMQuaternionRotationRollPitchYaw(arm_phase, .15f, -.2f));
            XMStoreFloat4(&rig[Wipe::Forearm].orientation, XMQuaternionRotationRollPitchYaw(-arm_phase, .20f, .10f));
            Wipe::Result solved;
            LW_CHECK(Wipe::Solve(rig, female, contact, solved));
            LW_CHECK(Wipe::Detail::Length(XMVectorSubtract(Wrist(rig, solved), expected)) < .001f);
        }
    }
}

LW_TEST(HeatWipe_WeightReturnsToTheNativePoseAndInvalidGeometryIsSkipped)
{
    LW_CHECK_EQ(Wipe::Weight(0.0f), 0.f);
    LW_CHECK_EQ(Wipe::Weight(Wipe::kContactStart), 1.f);
    LW_CHECK_EQ(Wipe::Weight(Wipe::kContactEnd), 1.f);
    LW_CHECK_EQ(Wipe::Weight(Wipe::kDuration), 0.f);
    auto rig = StandingRig();
    Wipe::Result pose;
    LW_CHECK(!Wipe::Solve(rig, false, 0.2f, pose));
    rig[Wipe::Forearm].position = { 0, 0, 0, 0 };
    LW_CHECK(!Wipe::Solve(rig, true, 1.3f, pose));
}

LW_TEST(HeatPreview_Q_ReplaysBothModesOnTheSameInterval)
{
    using Mode = A::HeatGestureMode;
    for (float interval : { 30.0f, 60.0f }) {
        A::HeatGestureCadence clock;
        for (int frame = 1; frame <= 12; ++frame) {
            clock.Advance(0.25f);
            LW_CHECK_EQ(clock.Ready(Mode::Stationary, 0.25f, interval), frame == 12);
        }
        clock.Attempted(true);
        for (int frame = 1; frame <= static_cast<int>(4 * interval); ++frame) {
            clock.Advance(0.25f);
            // The first clip is still playing for about four seconds.
            if (frame > 16) {
                LW_CHECK_EQ(clock.Ready(Mode::Moving, 0.25f, interval), frame == static_cast<int>(4 * interval));
            }
        }
        clock.Attempted(true);
        for (int frame = 1; frame <= static_cast<int>(4 * interval); ++frame) {
            clock.Advance(0.25f);
            if (frame == 6) {
                clock.InterruptEligibility(); // the interrupted clip does not give back the interval
            }
            if (frame > 6) {
                LW_CHECK_EQ(clock.Ready(Mode::Stationary, 0.25f, interval), frame == static_cast<int>(4 * interval));
            }
        }
    }
}

LW_TEST(HeatPreview_Q_ModalitiesNeedThreeContinuousSecondsAndShareRefusals)
{
    using Mode = A::HeatGestureMode;
    A::HeatGestureCadence clock;
    for (int frame = 0; frame < 8; ++frame) {
        clock.Advance(0.25f);
        LW_CHECK(!clock.Ready(Mode::Stationary, 0.25f, 30.0f));
    }
    for (int frame = 1; frame <= 12; ++frame) {
        clock.Advance(0.25f);
        LW_CHECK_EQ(clock.Ready(Mode::Moving, 0.25f, 30.0f), frame == 12);
    }
    clock.Attempted(false);
    for (int frame = 1; frame <= 40; ++frame) {
        clock.Advance(0.25f);
        LW_CHECK_EQ(clock.Ready(Mode::Stationary, 0.25f, 30.0f), frame == 40);
    }
}

LW_TEST(HeatPreview_Q_TheIntervalIsConfigurableThroughTheVisualCatalog)
{
    A::VisualParams visual;
    M::MapperParams mapper;
    Longwinter::Engine::Thermal::ThermalParams thermal;
    A::ConsequenceParams consequences;
    M::DebugFlags debug;
    const auto* setting = M::FindSetting("Visual", "fSinalCalorIntervaloSeg");
    LW_CHECK(setting && setting->def == "30" && setting->min == 10.0f && setting->max == 120.0f);
    LW_CHECK_EQ(visual.sinal_calor_intervalo_segundos, 30.0f);
    const auto accepted = M::ApplyIni(M::Ini::Parse("[Visual]\nfSinalCalorIntervaloSeg=20\n"), mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(accepted.applied, 1);
    LW_CHECK_EQ(visual.sinal_calor_intervalo_segundos, 20.0f);
    for (const char* text : { "[Visual]\nfSinalCalorIntervaloSeg=9\n", "[Visual]\nfSinalCalorIntervaloSeg=121\n" }) {
        const auto rejected = M::ApplyIni(M::Ini::Parse(text), mapper, thermal, consequences, debug, visual);
        LW_CHECK_EQ(rejected.rejected, 1);
        LW_CHECK_EQ(visual.sinal_calor_intervalo_segundos, 20.0f);
    }
    A::HeatGestureCadence clock;
    clock.Attempted(true);
    clock.Advance(20.0f);
    LW_CHECK(!clock.Ready(A::HeatGestureMode::Moving, 3.0f, 30.0f));
    LW_CHECK(clock.Ready(A::HeatGestureMode::Moving, 0.0f, visual.sinal_calor_intervalo_segundos));
}

LW_TEST(HeatPreview_Q_MovingGestureFinishesAcrossAnOrdinaryStop)
{
    using Mode = A::HeatGestureMode;
    A::HeatGestureLocomotion gait{ .moving_enabled = true };
    LW_CHECK(A::HeatGestureCandidate(gait) == Mode::None);
    gait.moving = true;
    gait.walking_or_running = true;
    LW_CHECK(A::HeatGestureCandidate(gait) == Mode::None); // input without displacement
    gait.displaced = true;
    LW_CHECK(A::HeatGestureCandidate(gait) == Mode::Moving);

    const auto walking = gait;
    gait.stationary_enabled = true;
    gait.moving = false;
    gait.walking_or_running = false;
    gait.displaced = false;
    LW_CHECK(A::HeatGestureCandidate(gait) == Mode::Stationary);
    LW_CHECK(A::HeatGestureContinues(Mode::Moving, gait)); // 1.33 s in the author log
    LW_CHECK(A::HeatGestureContinues(Mode::Moving, walking));
    LW_CHECK(!A::HeatGestureContinues(Mode::Stationary, walking));
    auto rig = StandingRig();
    Wipe::Result pose;
    LW_CHECK(Wipe::Solve(rig, true, 1.33f, pose));
    LW_CHECK(Wipe::Weight(1.33f) > 0.0f);
    LW_CHECK_EQ(Wipe::Weight(Wipe::kDuration), 0.0f);

    gait.sprinting = true;
    LW_CHECK(!A::HeatGestureContinues(Mode::Moving, gait));
    gait.sprinting = false;
    gait.moving_enabled = false;
    LW_CHECK(!A::HeatGestureContinues(Mode::Moving, gait));
}
