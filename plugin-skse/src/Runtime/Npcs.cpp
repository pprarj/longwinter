#include "Runtime/Npcs.h"

#include "Apply/ActorAxes.h"
#include "Apply/Faint.h"
#include "Apply/FollowerConsequences.h"
#include "Apply/NpcConsequences.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/ActorRoster.h"
#include "Mapper/ActorTier.h"
#include "Mapper/Assemble.h"
#include "Mapper/Dump.h"
#include "Runtime/Config.h"
#include "Runtime/Consequences.h"
#include "Runtime/Contract.h"
#include "Runtime/Reader.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace Longwinter::Runtime::Npcs
{
    namespace
    {
        using Apply::Axis;
#include "Mapper/CampPluginIds.inc"

        enum class FallPhase { AwaitAck, Falling, Resting, Ragdoll };
        struct FollowerFall
        {
            RE::ActorHandle handle;
            const RE::TESObjectCELL* cell = nullptr;
            FallPhase phase = FallPhase::Ragdoll;
            float clock = 0.0f;
            unsigned sound_cues = 0;
            bool warmed = false;
            bool owns_graph = false;
        };
        std::unordered_map<RE::FormID, FollowerFall> g_falls;

        template <class T>
        T* CollapseForm(RE::FormID local)
        {
            auto* handler = RE::TESDataHandler::GetSingleton();
            return handler ? handler->LookupForm<T>(local, LW_CORE_PLUGIN_NAME) : nullptr;
        }

        bool EngineDown(const RE::Actor* actor)
        {
            const auto* state = actor->AsActorState();
            return state && (state->IsBleedingOut() || actor->IsInRagdollState() ||
                state->GetKnockState() != RE::KNOCK_STATE_ENUM::kNormal);
        }

        void StopFollowerFall(RE::Actor* actor, const FollowerFall& fall)
        {
            if (auto* target = actor->AsMagicTarget()) {
                auto self = actor->GetHandle();
                if (auto* request = CollapseForm<RE::SpellItem>(LW_FOLLOWER_FALL_REQUEST_SPELL)) {
                    target->DispelEffect(request, self);
                }
                if (auto* ack = CollapseForm<RE::SpellItem>(LW_COLLAPSE_ACK_SPELL)) {
                    target->DispelEffect(ack, self);
                }
            }
            if (fall.owns_graph && actor->Is3DLoaded() && !EngineDown(actor)) {
                actor->NotifyAnimationGraph("IdleForceDefaultState");
            }
        }

        void FollowerRagdoll(RE::Actor* actor, FollowerFall& fall)
        {
            StopFollowerFall(actor, fall);
            fall.owns_graph = false;
            fall.phase = FallPhase::Ragdoll;
            fall.clock = 0.0f;
            const auto* state = actor->AsActorState();
            auto* process = actor->GetActorRuntimeData().currentProcess;
            if (process && state && !state->IsSwimming() && !EngineDown(actor)) {
                const float push = Config::Get().Consequences().desmaio_empurrao;
                process->KnockExplosion(actor, actor->GetPosition(), std::isfinite(push) ? push : 0.0f);
            }
            spdlog::info("NPC cold fall id={:08X} phase=ragdoll", actor->GetFormID());
        }

        void BeginFollowerFall(RE::Actor* actor, FollowerFall& fall)
        {
            fall.handle = actor->GetHandle();
            fall.cell = actor->GetParentCell();
            const auto* state = actor->AsActorState();
            const auto& params = Config::Get().Consequences();
            auto* request = CollapseForm<RE::SpellItem>(LW_FOLLOWER_FALL_REQUEST_SPELL);
            auto* ack = CollapseForm<RE::EffectSetting>(LW_COLLAPSE_ACK_EFFECT);
            auto* caster = actor->GetMagicCaster(RE::MagicSystem::CastingSource::kInstant);
            auto* target = actor->AsMagicTarget();
            if (params.resgate_queda_animada && state && !state->IsSwimming() && !actor->IsInCombat() &&
                !EngineDown(actor) && !actor->IsChild() && request && ack && caster && target &&
                !target->HasMagicEffect(ack)) {
                caster->CastSpellImmediate(request, true, actor, 1.0f, false, 0.0f, actor);
                if (actor->NotifyAnimationGraph("IdleCowering")) {
                    fall.owns_graph = true;
                    fall.phase = FallPhase::AwaitAck;
                    spdlog::info("NPC cold fall id={:08X} phase=request", actor->GetFormID());
                    return;
                }
            }
            FollowerRagdoll(actor, fall);
        }

        void FollowerFallSound(RE::Actor* actor, float volume)
        {
            auto* audio = RE::BSAudioManager::GetSingleton();
            auto* sound = CollapseForm<RE::BGSSoundDescriptorForm>(LW_COLLAPSE_SOUND);
            RE::BSSoundHandle handle;
            if (audio && sound && audio->GetSoundHandle(handle, sound)) {
                handle.SetVolume(volume);
                handle.SetObjectToFollow(actor->Get3D());
                handle.Play();
            }
        }

        bool HoldFollowerPose(RE::Actor* actor, FollowerFall& fall)
        {
            auto* idle = RE::TESForm::LookupByID<RE::TESIdleForm>(0x000D17FB); // TG05_KnockOut
            auto* process = actor->GetActorRuntimeData().currentProcess;
            if (!idle || !process || !process->PlayIdle(actor, idle, nullptr)) {
                return false;
            }
            fall.phase = FallPhase::Resting;
            fall.owns_graph = true;
            fall.clock = 0.0f;
            spdlog::info("NPC cold fall id={:08X} phase=resting", actor->GetFormID());
            return true;
        }

        struct HelpFollowerSink final : RE::BSTEventSink<RE::TESActivateEvent>
        {
            RE::BSEventNotifyControl ProcessEvent(const RE::TESActivateEvent* event, RE::BSTEventSource<RE::TESActivateEvent>*) override
            {
                if (!event || event->actionRef.get() != RE::PlayerCharacter::GetSingleton() || !event->objectActivated) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                const auto id = event->objectActivated->GetFormID();
                if (g_falls.contains(id)) {
                    if (auto* tasks = SKSE::GetTaskInterface()) {
                        tasks->AddTask([id]() {
                            const auto it = g_falls.find(id);
                            if (it == g_falls.end()) {
                                return;
                            }
                            const auto actor = it->second.handle.get();
                            if (actor && IsColdDown(actor.get()) && it->second.warmed && !EngineDown(actor.get())) {
                                StopFollowerFall(actor.get(), it->second);
                                g_falls.erase(it);
                                RE::SendHUDMessage::ShowHUDMessage("You help your companion get up.");
                            } else if (actor && IsColdDown(actor.get())) {
                                RE::SendHUDMessage::ShowHUDMessage("Your companion is too cold to get up. Warm them by a fire.");
                            }
                        });
                    }
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        Mapper::ActorRoster& Roster()
        {
            static Mapper::ActorRoster roster;
            return roster;
        }

        constexpr RE::ActorValue ValueOf(std::size_t slot)
        {
            switch (slot) {
            case static_cast<std::size_t>(Axis::Health):
                return RE::ActorValue::kHealth;
            case static_cast<std::size_t>(Axis::Magicka):
                return RE::ActorValue::kMagickaRateMult;
            case static_cast<std::size_t>(Axis::Speed):
                return RE::ActorValue::kSpeedMult;
            case static_cast<std::size_t>(Axis::WeaponRight):
                return RE::ActorValue::kWeaponSpeedMult;
            case static_cast<std::size_t>(Axis::WeaponLeft):
                return RE::ActorValue::kLeftWeaponSpeedMultiply;
            case static_cast<std::size_t>(Axis::Bow):
                return RE::ActorValue::kBowSpeedBonus;
            case Mapper::kRefreshSlot:
                return RE::ActorValue::kCarryWeight;
            default:
                return RE::ActorValue::kNone;
            }
        }

        static_assert(std::ranges::all_of(Mapper::kFollowerAxes,
            [](Axis axis) { return ValueOf(static_cast<std::size_t>(axis)) != RE::ActorValue::kNone; }));

        bool HasValueInfo(RE::ActorValue av)
        {
            return av != RE::ActorValue::kNone && RE::ActorValueList::GetActorValueInfo(av) != nullptr;
        }

        void Mod(RE::ActorValueOwner* owner, RE::ActorValue av, float delta)
        {
            if (owner && av != RE::ActorValue::kNone && delta != 0.0f) {
                owner->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary, av, delta);
            }
        }
        // D203: see Consequences.cpp - an actor goes through AsActorValueOwner().
        void Mod(RE::Actor*, RE::ActorValue, float) = delete;

        // The roster's way back to an actor it can only name. An actor that is
        // gone, or not an actor any more, keeps its entry for another try.
        bool Remove(std::uint32_t actor_id, std::size_t slot, float delta)
        {
            RE::TESForm* form = RE::TESForm::LookupByID(actor_id);
            auto* reference = form ? form->As<RE::Actor>() : nullptr;
            const auto actor = reference ? reference->GetHandle().get() : RE::NiPointer<RE::Actor>{};
            const RE::ActorValue av = ValueOf(slot);
            if (!actor || actor->IsDeleted() || !actor->GetActorBase() || !HasValueInfo(av)) {
                return false;
            }
            RE::ActorValueOwner* owner = actor->AsActorValueOwner();
            if (!owner) {
                return false;
            }
            Mod(owner, av, delta);
            spdlog::info("NPC leave id={:08X} slot={} delta={:.4f}", actor_id, slot, delta);
            return true;
        }

        bool InHighProcess(RE::Actor* actor)
        {
            const RE::AIProcess* process = actor->GetActorRuntimeData().currentProcess;
            return process && process->InHighProcess();
        }

        // One axis through its ledger, the same rule the player's uses.
        float StepAxis(RE::ActorValueOwner* owner, Mapper::RosterEntry& entry, Axis axis, const Apply::Consequences& c,
            const Apply::ConsequenceParams& params)
        {
            const std::size_t i = static_cast<std::size_t>(axis);
            const RE::ActorValue av = ValueOf(i);
            // The engine needs an ActorValueInfo even when the target is zero.
            if (av == RE::ActorValue::kNone) {
                return 0.0f;
            }
            Apply::AxisReading reading;
            reading.base = axis == Axis::Health ? owner->GetPermanentActorValue(av) : owner->GetBaseActorValue(av);
            reading.current = owner->GetActorValue(av);
            reading.ours = entry.ledgers[i].Applied();
            const float delta =
                entry.ledgers[i].Step(Apply::AxisTarget(axis, c, reading, params), Apply::AxisMinStep(axis, reading, params));
            Mod(owner, av, delta);
            return delta;
        }

        // The follower's movement refresh, by mode: none, a pulse no save can
        // catch standing, or the player's standing alternation (test arm only).
        void RefreshSpeed(RE::ActorValueOwner* owner, Mapper::RosterEntry& entry, bool speed_moved,
            const Apply::ConsequenceParams& params)
        {
            const float nudge = std::isfinite(params.refresco_carga) ? params.refresco_carga : 0.0f;
            Apply::ModifierLedger& standing = entry.ledgers[Mapper::kRefreshSlot];
            if (params.seguidor_refresco == 2) {
                if (speed_moved) {
                    entry.refresh_high = !entry.refresh_high;
                }
                Mod(owner, RE::ActorValue::kCarryWeight, standing.Step(entry.refresh_high ? nudge : 0.0f));
                return;
            }
            Mod(owner, RE::ActorValue::kCarryWeight, standing.Zero());
            entry.refresh_high = false;
            if (params.seguidor_refresco == 1 && speed_moved && nudge != 0.0f) {
                Mod(owner, RE::ActorValue::kCarryWeight, nudge);
                Mod(owner, RE::ActorValue::kCarryWeight, -nudge);
            }
        }

        struct Outcome
        {
            float magicka_penalty = 0.0f;
            float damage_points = 0.0f;
            bool down = false;
            bool faint = false;
        };

        Outcome ApplyNpc(RE::ActorValueOwner* owner, Mapper::RosterEntry& entry, const Apply::Consequences& c,
            const Apply::ConsequenceParams& params)
        {
            // The NPC table carries one axis, and only that one is stepped:
            // nothing else the table might someday hold reaches the actor
            // without this line changing too. Every other ledger goes to
            // zero - a dismissed follower becomes an NPC with a follower's
            // modifiers still on it.
            StepAxis(owner, entry, Axis::Magicka, c, params);
            for (std::size_t i = 0; i < Mapper::kLedgerSlots; ++i) {
                if (i != static_cast<std::size_t>(Axis::Magicka)) {
                    Mod(owner, ValueOf(i), entry.ledgers[i].Zero());
                }
            }
            entry.refresh_high = false;
            return { c.magicka_regen_penalty, 0.0f, false, false };
        }

        Outcome ApplyFollower(RE::Actor* actor, RE::ActorValueOwner* owner, Mapper::RosterEntry& entry,
            const Apply::FollowerConsequences& fc, const Apply::ConsequenceParams& params)
        {
            Outcome out;
            const Apply::Consequences& c = fc.consequences;
            out.magicka_penalty = c.magicka_regen_penalty;

            const float max_health = actor->GetActorValueMax(RE::ActorValue::kHealth);
            RE::ActorState* state = actor->AsActorState();
            const bool bleeding = state && state->IsBleedingOut();

            if (fc.down && !bleeding) {
                // Down only where the game cannot let it die: an essential
                // actor at zero goes into bleedout. Everyone else stays at the
                // damage floor the table already stops at.
                const bool allowed = (params.seguidor_bleedout >= 1 && actor->IsEssential())
                                  || (params.seguidor_bleedout >= 2 && actor->IsProtected());
                if (allowed) {
                    const float health = owner->GetActorValue(RE::ActorValue::kHealth);
                    owner->DamageActorValue(RE::ActorValue::kHealth, health + 1.0f);
                    out.down = true;
                }
            } else if (!bleeding) {
                if (c.faint && !g_falls.contains(actor->GetFormID())) {
                    owner->DamageActorValue(RE::ActorValue::kStamina, owner->GetActorValue(RE::ActorValue::kStamina));
                    BeginFollowerFall(actor, g_falls[actor->GetFormID()]);
                    out.faint = true;
                }
                if (c.health_damage > 0.0f && max_health > 0.0f) {
                    out.damage_points = c.health_damage * max_health;
                    owner->DamageActorValue(RE::ActorValue::kHealth, out.damage_points);
                }
            }

            bool speed_moved = false;
            for (Axis axis : Mapper::kFollowerAxes) {
                const float delta = StepAxis(owner, entry, axis, c, params);
                speed_moved = speed_moved || (axis == Axis::Speed && delta != 0.0f);
            }
            RefreshSpeed(owner, entry, speed_moved, params);
            return out;
        }
    }

    void Update(float delta_seconds, std::uint64_t tick, Mapper::CellTemperatureState& cells)
    {
        auto& config = Config::Get();
        const auto& params = config.Consequences();
        auto& roster = Roster();
        static HelpFollowerSink help;
        static const bool registered = [] {
            if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
                events->AddEventSink<RE::TESActivateEvent>(&help);
                return true;
            }
            return false;
        }();
        (void)registered;

        if (!params.npc_ligado) {
            // Off: everything this module put on anyone comes back off, and
            // nobody is harvested.
            if (roster.Size() > 0) {
                roster.LeaveAll(Remove);
                spdlog::info("NPCS off - roster={} after taking everything back.", roster.Size());
            }
            return;
        }
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!lists) {
            return;
        }

        const auto begin = std::chrono::steady_clock::now();
        const auto& mapper = config.Mapper();
        const auto& thermal = config.Thermal();
        const bool dump = config.Debug().dump_tick;
        const bool npc_values_ready = HasValueInfo(RE::ActorValue::kHealth) && HasValueInfo(RE::ActorValue::kMagickaRateMult);
        const bool follower_values_ready = npc_values_ready &&
            HasValueInfo(RE::ActorValue::kStamina) && HasValueInfo(RE::ActorValue::kCarryWeight) &&
            std::ranges::all_of(Mapper::kFollowerAxes, [](Axis axis) { return HasValueInfo(ValueOf(static_cast<std::size_t>(axis))); });

        // Resolve each handle just before acting, and hold the reference for
        // the whole tick. Acting on one actor can change the engine's list.
        struct ListedActor
        {
            RE::FormID id;
            RE::ActorHandle handle;
        };
        std::vector<ListedActor> listed;
        lists->ForEachHighActor([&](RE::Actor* actor) {
            listed.push_back({ actor->GetFormID(), actor->GetHandle() });
            return RE::BSContainer::ForEachResult::kContinue;
        });

        int npcs = 0;
        int followers = 0;
        int refused = 0;
        int ignored = 0;
        int deferred = 0;
        for (const auto& [id, handle] : listed) {
            const auto reference = handle.get();
            RE::Actor* actor = reference.get();
            if (!actor) {
                ++deferred;
                roster.Defer(id, tick);
                if (dump) {
                    spdlog::info("NPC defer id={:08X} handle=0", id);
                }
                continue;
            }
            if (actor->IsDeleted()) {
                ++ignored;
                continue;
            }
            Mapper::ActorFacts facts;
            facts.is_player = actor->IsPlayerRef();
            facts.is_person = Mapper::IsPerson(Reader::Get().RaceKeywordIds(actor));
            facts.in_high_process = InHighProcess(actor);
            facts.is_teammate = actor->IsPlayerTeammate();
            facts.is_dead = actor->IsDead();
            facts.is_disabled = actor->IsDisabled();
            const Mapper::ActorTier tier = Mapper::Classify(facts);
            if (tier != Mapper::ActorTier::Npc && tier != Mapper::ActorTier::Follower) {
                ++ignored; // the player has its own path; creatures and the dead none
                continue;
            }
            const bool follower = tier == Mapper::ActorTier::Follower;
            RE::ActorValueOwner* owner = actor->AsActorValueOwner();
            const Mapper::ActorTickReadiness readiness{
                facts.in_high_process, actor->GetParentCell() != nullptr, actor->Is3DLoaded(),
                actor->GetActorBase() != nullptr, owner && (follower ? follower_values_ready : npc_values_ready)
            };
            if (!readiness.Ready()) {
                ++deferred;
                roster.Defer(id, tick);
                if (dump) {
                    spdlog::info("NPC defer id={:08X} high={:d} cell={:d} 3d={:d} base={:d} values={:d}",
                        id, readiness.in_high_process, readiness.has_cell, readiness.has_3d,
                        readiness.has_actor_base, readiness.has_actor_values);
                }
                continue;
            }
            // Readiness is decided before admission, thermal or consequence
            // state changes, and any actor value reads or writes.
            Mapper::RosterEntry* entry = roster.Admit(id, tier, tick, params.npc_teto_atores);
            if (!entry) {
                ++refused;
                continue;
            }
            const Mapper::Harvest harvest = Reader::Get().HarvestNpc(actor, mapper);
            const Engine::Thermal::ThermalParams tick_params =
                follower ? Consequences::TickParams(thermal, entry->state.body_temp, entry->state.exposure_debt) : thermal;
            const Mapper::Assembled assembled = Mapper::Assemble(harvest, entry->state, cells, delta_seconds, mapper, thermal);
            const Engine::Thermal::ThermalOutput output = Engine::Thermal::Tick(assembled.input, tick_params);
            entry->state = Mapper::Advance(assembled, output);
            Contract::Stage(actor->GetFormID(), Mapper::ContractReadingOf(output.body_temp, output.stage, assembled.shelter.grade));

            Apply::ConsequenceInput in;
            in.difficulty = assembled.input.difficulty;
            const float max_health = actor->GetActorValueMax(RE::ActorValue::kHealth);
            in.health_fraction = max_health > 0.0f ? owner->GetActorValue(RE::ActorValue::kHealth) / max_health : 1.0f;
            in.delta_seconds = delta_seconds;
            in.transformed = assembled.input.actor_form == Engine::Thermal::ActorForm::Lobisomem
                          || assembled.input.actor_form == Engine::Thermal::ActorForm::VampireLord;

            Outcome outcome;
            if (follower) {
                ++followers;
                outcome = ApplyFollower(actor, owner, *entry, Apply::EvaluateFollower(output, in, params, entry->consequence), params);
                if (auto fall = g_falls.find(id); fall != g_falls.end()) {
                    const float fire = harvest.campfire_distance_units;
                    fall->second.warmed = output.body_temp > -70.0f || (output.body_temp > -90.0f &&
                        fire >= 0.0f && fire <= 4.0f * Mapper::kUnitsPerMeter);
                }
            } else {
                ++npcs;
                outcome = ApplyNpc(owner, *entry, Apply::EvaluateNpc(output, in, params), params);
            }

            if (dump) {
                spdlog::info("NPC id={:08X} tier={} cell={:08X} pieces={} body={:.2f} stage={} debt={:.2f} mag_pen={:.3f} "
                             "lg_mag={:.4f} dmg={:.2f} down={:d} faint={:d} lg_speed={:.3f} hp={:.2f}",
                    actor->GetFormID(), Mapper::ToString(tier), harvest.cell.cell_id, harvest.clothing.size(), output.body_temp,
                    Mapper::ToString(output.stage), output.exposure_debt, outcome.magicka_penalty,
                    entry->ledgers[static_cast<std::size_t>(Axis::Magicka)].Applied(), outcome.damage_points, outcome.down,
                    outcome.faint, entry->ledgers[static_cast<std::size_t>(Axis::Speed)].Applied(),
                    owner->GetActorValue(RE::ActorValue::kHealth));
            }
        }

        // Walks the roster, not the list: whoever left high process is found
        // here, and nowhere else.
        roster.Sweep(tick, Remove);

        const auto end = std::chrono::steady_clock::now();
        if (dump) {
            spdlog::info("NPCS listed={} high_actors={} npcs={} followers={} refused={} ignored={} deferred={} roster={} us={:.1f}",
                listed.size(), lists->numberHighActors, npcs, followers, refused, ignored, deferred, roster.Size(),
                std::chrono::duration<double, std::micro>(end - begin).count());
        }
    }

    void Reset()
    {
        for (const auto& [id, fall] : g_falls) {
            if (const auto actor = fall.handle.get()) {
                StopFollowerFall(actor.get(), fall);
            }
        }
        g_falls.clear();
        Roster().Clear();
    }

    bool IsColdDown(const RE::Actor* actor)
    {
        if (!actor) {
            return false;
        }
        const auto it = g_falls.find(actor->GetFormID());
        return EngineDown(actor) || (it != g_falls.end() &&
            (it->second.phase == FallPhase::Falling || it->second.phase == FallPhase::Resting));
    }

    void UpdateFalls(float frame_delta)
    {
        if (g_falls.empty() || !std::isfinite(frame_delta) || frame_delta <= 0.0f) {
            return;
        }
        const auto& params = Config::Get().Consequences();
        for (auto it = g_falls.begin(); it != g_falls.end();) {
            auto& fall = it->second;
            const auto actor = fall.handle.get();
            const auto* state = actor ? actor->AsActorState() : nullptr;
            if (!actor || !state || !params.npc_ligado || !actor->Is3DLoaded() || !actor->IsPlayerTeammate() ||
                actor->IsDead() || actor->IsInCombat() || state->IsBleedingOut() || actor->GetParentCell() != fall.cell) {
                if (actor) {
                    StopFollowerFall(actor.get(), fall);
                }
                it = g_falls.erase(it);
                continue;
            }
            fall.clock += frame_delta;
            if (fall.phase == FallPhase::AwaitAck) {
                auto* ack = CollapseForm<RE::EffectSetting>(LW_COLLAPSE_ACK_EFFECT);
                auto* target = actor->AsMagicTarget();
                if (ack && target && target->HasMagicEffect(ack)) {
                    fall.phase = FallPhase::Falling;
                    fall.clock = 0.0f;
                    spdlog::info("NPC cold fall id={:08X} phase=ack", it->first);
                } else if (fall.clock >= params.resgate_queda_ack_espera) {
                    FollowerRagdoll(actor.get(), fall);
                }
            } else if (fall.phase == FallPhase::Falling) {
                const auto cues = Apply::CollapseCues(fall.clock, fall.sound_cues, params);
                if (cues.fire & Apply::kCollapseKnees) {
                    FollowerFallSound(actor.get(), params.resgate_queda_volume_joelhos);
                }
                if (cues.fire & Apply::kCollapseBody) {
                    FollowerFallSound(actor.get(), params.resgate_queda_volume_corpo);
                }
                fall.sound_cues |= cues.fire | cues.late;
                if (fall.clock >= 6.0f) {
                    StopFollowerFall(actor.get(), fall);
                    if (EngineDown(actor.get()) || !HoldFollowerPose(actor.get(), fall)) {
                        FollowerRagdoll(actor.get(), fall);
                    }
                }
            } else if (!EngineDown(actor.get()) &&
                ((fall.phase == FallPhase::Ragdoll && fall.clock > 1.0f) ||
                    (fall.phase == FallPhase::Resting && ((fall.warmed && fall.clock > 8.0f) || fall.clock > 30.0f)))) {
                if (fall.phase == FallPhase::Ragdoll && !state->IsSwimming() && !fall.warmed &&
                    HoldFollowerPose(actor.get(), fall)) {
                    ++it;
                    continue;
                }
                StopFollowerFall(actor.get(), fall);
                spdlog::info("NPC cold fall id={:08X} phase=recovered", it->first);
                it = g_falls.erase(it);
                continue;
            }
            ++it;
        }
    }
}
