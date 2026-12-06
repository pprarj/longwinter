#include "Runtime/HeatIdle.h"

#include "Apply/HeatPreview.h"
#include "Apply/HeatWipePose.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <memory>
#include <string_view>
#include <thread>

namespace Longwinter::Runtime::HeatIdle
{
    namespace
    {
        struct Bone { std::string_view name, parent; };
        using PackedRotation = std::array<std::int16_t, 4>;
        using Rotation = std::array<float, 4>;
#include "HeatIdleMotion.inc"

        constexpr float kDuration = static_cast<float>(kFrames) / kSampleRate;
        constexpr float kBlendSeconds = 0.20f;
        constexpr int kPoseTrack = 2;
        constexpr int kTransformBytes = 48;
        constexpr int kRotationOffset = 16;
        constexpr int kGenerateSlot = 0x17;
        // Indices into the existing kBones binding table.
        constexpr std::array kArmJoints{ 0, 1, 2, 9, 10, 6, 7, 8, 12 };
        constexpr std::array kForearmTwists{ 17, 18 };
        constexpr std::size_t kFirstRightFinger = 36;
        static_assert(kArmJoints.size() == Apply::HeatWipe::JointCount);

        // Skyrim 1.6.1170's generator output. The first pointer addresses a
        // master header, track headers, then each track's contiguous data.
        struct Master { std::int32_t bytes, count; std::byte padding[8]; };
        struct Track
        {
            std::int16_t capacity, count, offset, stride;
            float weight;
            std::uint8_t flags, type;
            std::byte padding[2];
        };
        static_assert(sizeof(Master) == 16 && sizeof(Track) == 16 && sizeof(Rotation) == 16);

        struct Playback
        {
            RE::BSTSmartPointer<RE::BShkbAnimationGraph> graph;
            RE::BSAnimationGraphManager* manager = nullptr;
            RE::hkbCharacter* character = nullptr;
            RE::hkbBehaviorGraph* behavior = nullptr;
            RE::hkbGenerator* root = nullptr;
            RE::NiAVObject* view = nullptr;
            std::array<int, std::size(kBones)> mapping{};
            RE::FormID cell = 0;
            std::uint32_t id = 0;
            bool female = false;
            bool moving = false;
            std::atomic<float> time{0.0f};
            std::atomic<unsigned> writes{0};
            std::atomic<unsigned> shared_graph_writes{0};
            std::atomic<std::size_t> writer_thread{0};
        };

        using GenerateFn = void (*)(RE::hkbGenerator*, const RE::hkbContext&,
            const RE::hkbGeneratorOutput**, RE::hkbGeneratorOutput&, float);
        struct Hook { std::uintptr_t table; GenerateFn previous; };
        std::array<Hook, 8> hooks{};
        std::atomic_size_t hook_count{0};
        Apply::HeatPreviewBoot stationary_boot, moving_boot;
        Apply::HeatPreviewPublication<Playback> poses;
        std::unique_ptr<Playback> playing;
        std::unique_ptr<Playback> retiring;
        std::uint32_t next_clip = 0;
        std::atomic_bool input_interrupted{false};
        std::atomic_bool moving_clip{false};

        Rotation Blend(const Rotation& from, const Rotation& to, float weight)
        {
            float dot = 0.0f;
            for (std::size_t i = 0; i < from.size(); ++i) {
                dot += from[i] * to[i];
            }
            Rotation blended;
            float length_squared = 0.0f;
            for (std::size_t i = 0; i < blended.size(); ++i) {
                blended[i] = std::lerp(from[i], dot < 0.0f ? -to[i] : to[i], weight);
                length_squared += blended[i] * blended[i];
            }
            if (!std::isfinite(length_squared) || length_squared < 0.0001f) {
                return from;
            }
            const float inverse_length = 1.0f / std::sqrt(length_squared);
            for (float& component : blended) {
                component *= inverse_length;
            }
            return blended;
        }

        Rotation Unpack(const PackedRotation& packed)
        {
            Rotation rotation;
            for (std::size_t i = 0; i < rotation.size(); ++i) {
                rotation[i] = static_cast<float>(packed[i]) / 32767.0f;
            }
            return rotation;
        }

        bool WriteMovingPose(const Playback& clip, std::byte* transforms, float time) noexcept
        {
            using namespace DirectX;
            namespace Wipe = Apply::HeatWipe;
            const auto bone = [&](std::size_t i) { return transforms + clip.mapping[i] * kTransformBytes; };
            std::array<Wipe::JointTransform, Wipe::JointCount> joints;
            for (std::size_t i = 0; i < joints.size(); ++i) {
                std::memcpy(&joints[i], bone(kArmJoints[i]), sizeof(joints[i]));
            }
            Wipe::Result solved;
            if (!Wipe::Solve(joints, clip.female, time, solved)) {
                return false;
            }

            const auto put = [&](std::size_t index, const Rotation& target) {
                auto* destination = bone(index) + kRotationOffset;
                Rotation live;
                std::memcpy(&live, destination, sizeof(live));
                const Rotation blended = Blend(live, target, solved.weight);
                std::memcpy(destination, &blended, sizeof(blended));
            };
            const auto put_joint = [&](Wipe::Joint joint, const Wipe::Quaternion& value) {
                put(kArmJoints[joint], { value.x, value.y, value.z, value.w });
            };
            put_joint(Wipe::UpperArm, solved.upper);
            put_joint(Wipe::Forearm, solved.forearm);
            put_joint(Wipe::Hand, solved.hand);

            const auto twist_axis = XMLoadFloat3(&solved.forearm_axis);
            constexpr float kTwistShares[] = { .15f, .34f };
            for (std::size_t i = 0; i < kForearmTwists.size(); ++i) {
                const auto index = kForearmTwists[i];
                Wipe::Quaternion live, target;
                std::memcpy(&live, bone(index) + kRotationOffset, sizeof(live));
                const auto twist = XMQuaternionRotationNormal(twist_axis, solved.twist * kTwistShares[i]);
                XMStoreFloat4(&target, XMQuaternionMultiply(XMLoadFloat4(&live), twist));
                put(index, { target.x, target.y, target.z, target.w });
            }
            // The authored right-hand shape at the brow, shared with the
            // stationary gesture. Blend it into the active locomotion pose.
            const auto& gesture = clip.female ? kFemale : kMale;
            constexpr std::size_t kBrowFrame = 85;
            for (std::size_t i = kFirstRightFinger; i < std::size(kBones); ++i) {
                put(i, Unpack(gesture[kBrowFrame][i]));
            }
            return true;
        }

        bool WritePose(Playback& clip, RE::hkbGeneratorOutput& output) noexcept
        {
            const float time = clip.time.load(std::memory_order_relaxed);
            const float fade = std::clamp((std::min)(time, kDuration - time) / kBlendSeconds, 0.0f, 1.0f);
            if (fade == 0.0f) {
                return false;
            }
            std::byte* block = nullptr;
            std::memcpy(&block, &output, sizeof(block));
            if (!block) {
                return false;
            }
            const auto& master = *reinterpret_cast<const Master*>(block);
            if (master.count <= kPoseTrack || master.count > 64 || master.bytes > 1024 * 1024) {
                return false;
            }
            const int headers_end = 16 + master.count * 16;
            if (master.bytes < headers_end) {
                return false;
            }
            const auto& pose = reinterpret_cast<const Track*>(block + 16)[kPoseTrack];
            if (pose.type != 1 || pose.stride != kTransformBytes || (pose.flags & 7) || pose.count <= 0 ||
                pose.count > 512 || pose.capacity < pose.count || pose.offset < headers_end ||
                pose.offset + pose.count * kTransformBytes > master.bytes ||
                std::ranges::any_of(clip.mapping, [&](int index) { return index < 0 || index >= pose.count; })) {
                return false;
            }

            if (clip.moving) {
                return WriteMovingPose(clip, block + pose.offset, time);
            }

            const float sample = (std::min)(time * kSampleRate, static_cast<float>(kFrames - 1));
            const auto frame = static_cast<std::size_t>(sample);
            const auto next = (std::min)(frame + 1, kFrames - 1);
            const auto& motion = clip.female ? kFemale : kMale;
            for (std::size_t i = 0; i < clip.mapping.size(); ++i) {
                auto* rotation = block + pose.offset + clip.mapping[i] * kTransformBytes + kRotationOffset;
                Rotation live;
                std::memcpy(&live, rotation, sizeof(live));
                const Rotation gesture = Blend(Unpack(motion[frame][i]), Unpack(motion[next][i]), sample - frame);
                const Rotation result = Blend(live, gesture, fade);
                std::memcpy(rotation, &result, sizeof(result));
            }
            return true;
        }

        template <std::size_t Index>
        void Generate(RE::hkbGenerator* root, const RE::hkbContext& context,
            const RE::hkbGeneratorOutput** children, RE::hkbGeneratorOutput& output, float offset)
        {
            (void)hook_count.load(std::memory_order_acquire);
            hooks[Index].previous(root, context, children, output, offset);
            poses.Read([&](Playback& clip) noexcept {
                if (input_interrupted.load(std::memory_order_relaxed) || root != clip.root || !context.character ||
                    context.character->behaviorGraph.get() != clip.behavior) {
                    return;
                }
                const bool direct = context.character == clip.character;
                if (WritePose(clip, output)) {
                    if (clip.writes.fetch_add(1, std::memory_order_relaxed) == 0) {
                        clip.writer_thread.store(std::hash<std::thread::id>{}(std::this_thread::get_id()), std::memory_order_relaxed);
                    }
                    if (!direct) {
                        clip.shared_graph_writes.fetch_add(1, std::memory_order_relaxed);
                    }
                }
            });
        }

        template <std::size_t... Index>
        constexpr auto Thunks(std::index_sequence<Index...>)
        {
            return std::array<GenerateFn, sizeof...(Index)>{ &Generate<Index>... };
        }

        bool Attach(std::uintptr_t table)
        {
            if (!BootEnabled() || !table) {
                return false;
            }
            static constexpr auto thunks = Thunks(std::make_index_sequence<hooks.size()>{});
            const std::size_t count = hook_count.load(std::memory_order_acquire);
            for (std::size_t i = 0; i < count; ++i) {
                if (hooks[i].table == table) {
                    return true;
                }
            }
            if (count == hooks.size()) {
                return false;
            }
            const auto slot = table + kGenerateSlot * sizeof(void*);
            const auto previous = *reinterpret_cast<const GenerateFn*>(slot);
            if (!previous) {
                return false;
            }
            hooks[count] = { table, previous };
            hook_count.store(count + 1, std::memory_order_release);
            REL::safe_write(slot, reinterpret_cast<std::uintptr_t>(thunks[count]));
            spdlog::info("VISUAL heat idle Generate hook_installed=1 vtable={:#x} slot={} index={}", table, kGenerateSlot, count);
            return true;
        }

        RE::hkbGenerator* FindActiveRoot(RE::hkbBehaviorGraph& behavior)
        {
            auto* original = behavior.rootGenerator.get();
            const auto* nodes = behavior.activeNodes;
            if (!original || !nodes || nodes->size() > 32768) {
                return nullptr;
            }
            RE::hkbNode* match = nullptr;
            for (const auto& node : *nodes) {
                if (node.nodeTemplate != original) {
                    continue;
                }
                auto* live = node.nodeClone ? node.nodeClone : node.nodeTemplate;
                if (match && match != live) {
                    return nullptr;
                }
                match = live;
            }
            for (auto* type = match ? match->GetClassType() : nullptr; type; type = type->parent) {
                if (type->name && std::string_view(type->name) == "hkbGenerator") {
                    return static_cast<RE::hkbGenerator*>(match);
                }
            }
            return nullptr;
        }

        bool MapBones(const RE::hkaSkeleton& skeleton, Playback& clip)
        {
            const int count = skeleton.bones.size();
            if (count <= 0 || count > 512 || skeleton.parentIndices.size() != count) {
                return false;
            }
            for (std::size_t i = 0; i < std::size(kBones); ++i) {
                int index = 0;
                for (; index < count; ++index) {
                    const auto* name = skeleton.bones[index].name.c_str();
                    if (name && kBones[i].name == name) {
                        break;
                    }
                }
                if (index == count) {
                    return false;
                }
                const int parent = skeleton.parentIndices[index];
                if (parent < 0 || parent >= count) {
                    return false;
                }
                const auto* parent_name = skeleton.bones[parent].name.c_str();
                if (!parent_name || kBones[i].parent != parent_name) {
                    return false;
                }
                clip.mapping[i] = index;
            }
            return true;
        }
    }

    void ConfigureBoot(bool stationary, bool moving)
    {
        const bool supported = REL::Module::get().version() == SKSE::RUNTIME_SSE_1_6_1170;
        stationary_boot.Configure(stationary, supported);
        moving_boot.Configure(moving, supported);
        spdlog::info("VISUAL heat idle boot requested={:d} supported={:d} opt_in={:d} hook_installed={:d}",
            stationary, supported, stationary_boot.Enabled(), hook_count.load(std::memory_order_relaxed) != 0);
        spdlog::info("VISUAL heat wipe locomotion requested={:d} opt_in={:d}", moving, moving_boot.Enabled());
    }

    bool BootEnabled()
    {
        return BootEnabled(false) || BootEnabled(true);
    }

    bool BootEnabled(bool moving)
    {
        return moving ? moving_boot.Enabled() : stationary_boot.Enabled();
    }

    bool Active()
    {
        return poses.Active();
    }

    bool Moving()
    {
        return moving_clip.load(std::memory_order_relaxed) && poses.Active();
    }

    bool Begin(RE::PlayerCharacter* player, bool moving)
    {
        CollectRetired();
        if (!BootEnabled(moving) || playing || retiring || !player) {
            return false;
        }
        RE::BSTSmartPointer<RE::BSAnimationGraphManager> manager;
        auto* view = player->Get3D(false);
        const auto* cell = player->GetParentCell();
        if (!view || !cell || !player->GetAnimationGraphManager(manager) || !manager) {
            return false;
        }
        const auto* base = player->GetActorBase();
        auto clip = std::make_unique<Playback>();
        clip->view = view;
        clip->cell = cell->GetFormID();
        clip->manager = manager.get();
        clip->female = base && base->GetSex() == RE::SEX::kFemale;
        clip->moving = moving;

        std::uintptr_t table = 0;
        {
            RE::BSSpinLockGuard guard(manager->GetRuntimeData().updateLock);
            for (const auto& graph : manager->graphs) {
                if (!graph || graph->holder != player) {
                    continue;
                }
                auto* ancestor = static_cast<RE::NiAVObject*>(graph->rootNode);
                for (; ancestor && ancestor != view; ancestor = ancestor->parent) {
                }
                if (!ancestor) {
                    continue;
                }
                clip->character = &graph->characterInstance;
                clip->behavior = clip->character->behaviorGraph.get();
                const auto* setup = clip->character->setup.get();
                const auto* skeleton = setup ? setup->animationSkeleton.get() : nullptr;
                if (!clip->behavior || !skeleton || !MapBones(*skeleton, *clip)) {
                    continue;
                }
                clip->root = FindActiveRoot(*clip->behavior);
                if (clip->root) {
                    table = *reinterpret_cast<const std::uintptr_t*>(clip->root);
                    clip->graph = graph;
                    break;
                }
            }
        }
        if (!clip->graph || !Attach(table)) {
            spdlog::warn("VISUAL heat idle skipped: compatible third-person Generate target not found");
            return false;
        }
        clip->id = ++next_clip;
        spdlog::info("VISUAL heat idle start clip={} project={} female={:d} cell={:08X} graph={} root={} character={} mode={}",
            clip->id, clip->graph->projectName.c_str(), clip->female, clip->cell,
            static_cast<const void*>(clip->graph.get()), static_cast<const void*>(clip->root), static_cast<const void*>(clip->character),
            moving ? "locomotion" : "stationary");
        playing = std::move(clip);
        moving_clip.store(moving, std::memory_order_relaxed);
        input_interrupted.store(false, std::memory_order_relaxed);
        poses.Publish(*playing);
        return true;
    }

    bool Matches(RE::PlayerCharacter* player)
    {
        const auto* cell = player->GetParentCell();
        RE::BSTSmartPointer<RE::BSAnimationGraphManager> manager;
        return playing && cell && cell->GetFormID() == playing->cell && playing->view == player->Get3D(false) &&
            player->GetAnimationGraphManager(manager) && manager.get() == playing->manager;
    }

    void Advance(float seconds)
    {
        if (auto* clip = playing.get()) {
            const float time = clip->time.load(std::memory_order_relaxed) + seconds;
            if (time >= (clip->moving ? Apply::HeatWipe::kDuration : kDuration)) {
                Stop("completed");
            } else {
                clip->time.store(time, std::memory_order_relaxed);
            }
        }
    }

    void InterruptForInput()
    {
        if (poses.Active()) {
            input_interrupted.store(true, std::memory_order_relaxed);
        }
    }

    void Stop(const char* reason)
    {
        if (playing) {
            input_interrupted.store(true, std::memory_order_relaxed);
            poses.Withdraw();
            retiring = std::move(playing);
            spdlog::info("VISUAL heat idle stop clip={} reason={} cell={:08X} seconds={:.2f} pose_frames={} readers_pending={}",
                retiring->id, reason, retiring->cell, retiring->time.load(std::memory_order_relaxed),
                retiring->writes.load(std::memory_order_relaxed), poses.Readers());
        }
        CollectRetired();
    }

    void CollectRetired()
    {
        if (!retiring || poses.Readers()) {
            return;
        }
        const auto id = retiring->id;
        const auto writes = retiring->writes.load(std::memory_order_relaxed);
        const auto shared = retiring->shared_graph_writes.load(std::memory_order_relaxed);
        const auto writer = retiring->writer_thread.load(std::memory_order_relaxed);
        retiring.reset();
        spdlog::info("VISUAL heat idle retired clip={} graph_released=1 pose_frames={} shared_graph_frames={} writer={:#x} hooks={}",
            id, writes, shared, writer, hook_count.load(std::memory_order_relaxed));
    }
}
