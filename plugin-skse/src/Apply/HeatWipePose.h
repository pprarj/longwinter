#pragma once

#include <DirectXMath.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace Longwinter::Apply::HeatWipe
{
    enum Joint { Spine, Spine1, Spine2, Neck, Head, Clavicle, UpperArm, Forearm, Hand, JointCount };
    using Quaternion = DirectX::XMFLOAT4;
    struct JointTransform
    {
        DirectX::XMFLOAT4 position, orientation, scale;
    };
    static_assert(sizeof(JointTransform) == 48);

    struct Result
    {
        Quaternion upper, forearm, hand;
        DirectX::XMFLOAT3 forearm_axis;
        float twist = 0.0f;
        float weight = 0.0f;
    };

    inline constexpr float kContactStart = 1.23f;
    inline constexpr float kContactEnd = 1.80f;
    inline constexpr float kDuration = 2.57f;

    namespace Detail
    {
        using namespace DirectX;

        struct Calibration
        {
            XMFLOAT3 sweep_axis, front, elbow, finger_axis, palm;
            std::array<XMFLOAT3, 18> brow;
        };
#include "HeatWipeCalibration.inc"

        // DirectXMath's quaternion multiply takes the first rotation on the right.
        inline XMVECTOR Compose(FXMVECTOR a, FXMVECTOR b) noexcept { return XMQuaternionMultiply(b, a); }
        inline float Dot(FXMVECTOR a, FXMVECTOR b) noexcept { return XMVectorGetX(XMVector3Dot(a, b)); }
        inline float Length(FXMVECTOR a) noexcept { return XMVectorGetX(XMVector3Length(a)); }

        inline float Ease(float t) noexcept
        {
            t = std::clamp(t, 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }

        inline XMVECTOR Turn(FXMVECTOR from, FXMVECTOR to) noexcept
        {
            const XMVECTOR a = XMVector3Normalize(from), b = XMVector3Normalize(to);
            const float dot = Dot(a, b);
            if (dot < -0.9999f) {
                return XMQuaternionRotationNormal(XMVector3Normalize(XMVector3Orthogonal(a)), std::numbers::pi_v<float>);
            }
            return XMQuaternionNormalize(XMVectorSetW(XMVector3Cross(a, b), 1.0f + dot));
        }

        struct WorldJoint
        {
            XMVECTOR position, orientation;
            float scale;
        };
    }

    inline float Weight(float seconds) noexcept
    {
        return Detail::Ease((seconds - 0.58f) / (kContactStart - 0.58f)) *
            (1.0f - Detail::Ease((seconds - kContactEnd) / (kDuration - kContactEnd)));
    }

    // The input skeleton is relative to COM. Only the returned arm rotations
    // are applied; its current parent pose, bone lengths and scales stay live.
    inline bool Solve(const std::array<JointTransform, JointCount>& local, bool female, float seconds,
        Result& result) noexcept
    {
        using namespace DirectX;
        using namespace Detail;
        constexpr int parents[] = { -1, Spine, Spine1, Spine2, Neck, Spine2, Clavicle, UpperArm, Forearm };
        WorldJoint world[JointCount];
        result.weight = Weight(seconds);
        if (!(result.weight > 0.0f)) {
            return false;
        }
        for (int i = 0; i < JointCount; ++i) {
            const auto orientation = XMLoadFloat4(&local[i].orientation);
            const auto position = XMLoadFloat4(&local[i].position);
            const auto scale = XMLoadFloat4(&local[i].scale);
            if (XMVector3IsNaN(position) || XMVector3IsInfinite(position) || XMVector4IsNaN(orientation) ||
                XMVector4IsInfinite(orientation) || XMVectorGetX(XMVector4LengthSq(orientation)) < 0.5f ||
                XMVector3IsNaN(scale) || XMVector3IsInfinite(scale) ||
                !(local[i].scale.x > 0.2f && local[i].scale.x < 5.0f) ||
                std::abs(local[i].scale.x - local[i].scale.y) > .02f ||
                std::abs(local[i].scale.x - local[i].scale.z) > .02f) {
                return false;
            }
            const int parent = parents[i];
            world[i] = { position, XMQuaternionNormalize(orientation), local[i].scale.x };
            if (parent >= 0) {
                const auto& p = world[parent];
                world[i].position = XMVectorAdd(p.position, XMVector3Rotate(XMVectorScale(position, p.scale), p.orientation));
                world[i].orientation = Compose(p.orientation, world[i].orientation);
                world[i].scale *= p.scale;
            }
        }

        const auto& data = female ? kFemaleBrow : kMaleBrow;
        const auto& head = world[Head];
        const float progress = std::clamp((seconds - kContactStart) / (kContactEnd - kContactStart), 0.0f, 1.0f);
        const float sample = progress * static_cast<float>(data.brow.size() - 1);
        const auto index = static_cast<std::size_t>(sample);
        const auto next = (std::min)(index + 1, data.brow.size() - 1);
        const auto brow = XMVectorLerp(XMLoadFloat3(&data.brow[index]), XMLoadFloat3(&data.brow[next]), sample - index);
        const auto stroke_axis = XMVector3Rotate(XMLoadFloat3(&data.sweep_axis), head.orientation);
        const auto front = XMVector3Rotate(XMLoadFloat3(&data.front), head.orientation);
        const float sway = std::sin(std::numbers::pi_v<float> * result.weight);
        const float clearance = (female ? 2.0f : 1.75f) + 3.2f * sway * sway;
        const auto aim = XMVectorAdd(head.position, XMVector3Rotate(XMVectorScale(brow, head.scale), head.orientation));
        const auto wrist_goal = XMVectorAdd(aim, XMVectorSubtract(XMVectorScale(front, clearance), XMVectorScale(stroke_axis, 5.0f)));
        const auto elbow_goal = XMVectorAdd(head.position, XMVector3Rotate(XMLoadFloat3(&data.elbow), head.orientation));

        const auto start = world[UpperArm].position;
        const auto reach = XMVectorSubtract(wrist_goal, start);
        const float reach_length = Length(reach);
        const auto original_upper = XMVectorSubtract(world[Forearm].position, start);
        const auto original_forearm = XMVectorSubtract(world[Hand].position, world[Forearm].position);
        const float upper_length = Length(original_upper), fore_length = Length(original_forearm);
        if (!(reach_length > 1.0f && upper_length > 1.0f && fore_length > 1.0f)) {
            return false;
        }
        const auto direction = XMVectorScale(reach, 1.0f / reach_length);
        const auto toward_elbow = XMVectorSubtract(elbow_goal, start);
        const auto perpendicular = XMVectorSubtract(toward_elbow, XMVectorScale(direction, Dot(direction, toward_elbow)));
        if (Length(perpendicular) < 0.01f) {
            return false;
        }
        const float length = std::clamp(reach_length, std::abs(upper_length - fore_length) + 0.10f,
            upper_length + fore_length - 0.10f);
        const float along = (upper_length * upper_length - fore_length * fore_length + length * length) / (2.0f * length);
        const float height = std::sqrt((std::max)(0.0f, upper_length * upper_length - along * along));
        const auto new_upper = XMVectorAdd(XMVectorScale(direction, along), XMVectorScale(XMVector3Normalize(perpendicular), height));
        const auto new_forearm = XMVectorSubtract(XMVectorScale(direction, length), new_upper);
        const auto fore_axis = XMVectorScale(new_forearm, 1.0f / fore_length);
        const auto upper_turn = Turn(original_upper, new_upper);
        const auto fore_turn = Turn(XMVector3Rotate(original_forearm, upper_turn), new_forearm);
        const auto arm_turn = Compose(fore_turn, upper_turn);
        const auto upper_world = Compose(upper_turn, world[UpperArm].orientation);
        const auto fore_world = Compose(arm_turn, world[Forearm].orientation);
        const auto hand_world = Compose(arm_turn, world[Hand].orientation);

        auto desired_axis = stroke_axis;
        const float angle = std::acos(std::clamp(Dot(fore_axis, stroke_axis), -1.0f, 1.0f));
        const float cap = XMConvertToRadians(27.0f);
        if (angle > cap) {
            desired_axis = XMVector3Rotate(fore_axis, XMQuaternionSlerp(XMQuaternionIdentity(),
                Turn(fore_axis, stroke_axis), cap / angle));
        }
        const auto hand_swing = Turn(XMVector3Rotate(XMLoadFloat3(&data.finger_axis), hand_world), desired_axis);
        const auto palm = XMVector3Rotate(XMLoadFloat3(&data.palm), Compose(hand_swing, hand_world));
        const auto desired_palm = XMVector3Normalize(XMVectorSubtract(front, XMVectorScale(desired_axis, Dot(front, desired_axis))));
        const float turn = std::atan2(Dot(desired_axis, XMVector3Cross(palm, desired_palm)), Dot(palm, desired_palm));
        const auto hand_turn = Compose(XMQuaternionRotationNormal(desired_axis, turn), hand_swing);
        const float twist = std::remainder(2.0f * std::atan2(Dot(hand_turn, fore_axis), XMVectorGetW(hand_turn)),
            2.0f * std::numbers::pi_v<float>);
        const auto fore_roll = Compose(XMQuaternionRotationNormal(fore_axis, twist * .34f), fore_world);

        XMStoreFloat4(&result.upper, Compose(XMQuaternionConjugate(world[Clavicle].orientation), upper_world));
        XMStoreFloat4(&result.forearm, Compose(XMQuaternionConjugate(upper_world), fore_roll));
        XMStoreFloat4(&result.hand, Compose(XMQuaternionConjugate(fore_roll), Compose(hand_turn, hand_world)));
        XMStoreFloat3(&result.forearm_axis, XMVector3Rotate(fore_axis, XMQuaternionConjugate(fore_roll)));
        result.twist = twist;
        return !XMVector4IsNaN(XMLoadFloat4(&result.hand));
    }
}
