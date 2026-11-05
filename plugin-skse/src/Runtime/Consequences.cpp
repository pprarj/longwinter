#include "Runtime/Consequences.h"

#include "Apply/ActorAxes.h"
#include "Apply/ModifierLedger.h"
#include "Apply/StageEffect.h"
#include "Mapper/Body.h"
#include "Runtime/Config.h"
#include "Runtime/Rescue.h"
#include "Runtime/StageEffect.h"
#include "Runtime/Visual.h"

#include <array>
#include <atomic>
#include <cmath>
#include <format>

namespace Longwinter::Runtime::Consequences
{
    namespace
    {
#include "Mapper/CampPluginIds.inc"

        using Apply::Axis;
        using Apply::kAxisCount;

        // The vanilla shrine blessing's cure effect: every Altar*Spell carries
        // it (18 spells, base game, DLC and CC), and nothing else does. Potions,
        // food, ingredients and the werewolf/vampire transformation cures use
        // a different effect.
        constexpr RE::FormID kShrineCureEffect = 0x000FBFF5;

        constexpr const char* kCastTimeScript = "LongwinterCastTime";
        constexpr const char* kCastTimeFunction = "Register";

        RE::ActorValue ValueOf(Axis axis)
        {
            switch (axis) {
            case Axis::Health:
                return RE::ActorValue::kHealth;
            case Axis::Magicka:
                return RE::ActorValue::kMagickaRateMult;
            case Axis::Stamina:
                return RE::ActorValue::kStaminaRateMult;
            case Axis::Speed:
                return RE::ActorValue::kSpeedMult;
            case Axis::WeaponRight:
                return RE::ActorValue::kWeaponSpeedMult;
            case Axis::WeaponLeft:
                return RE::ActorValue::kLeftWeaponSpeedMultiply;
            case Axis::Bow:
                return RE::ActorValue::kBowSpeedBonus;
            case Axis::HealRate:
                return RE::ActorValue::kHealRateMult;
            default:
                return RE::ActorValue::kNone;
            }
        }

        constexpr std::array<std::uint32_t, kAxisCount> kLedgerGlobals = {
            LW_GLOB_LEDGER_HEALTH,
            LW_GLOB_LEDGER_MAGICKA,
            LW_GLOB_LEDGER_STAMINA,
            LW_GLOB_LEDGER_SPEED,
            LW_GLOB_LEDGER_WEAPON_RIGHT,
            LW_GLOB_LEDGER_WEAPON_LEFT,
            LW_GLOB_LEDGER_BOW,
            LW_GLOB_LEDGER_HEAL_RATE,
        };

        struct State
        {
            bool ready = false;
            RE::TESGlobal* cast_mult = nullptr;
            RE::TESGlobal* cast_offset = nullptr;
            RE::TESGlobal* debt = nullptr;
            RE::TESGlobal* frostbite = nullptr;
            RE::TESGlobal* refresh_global = nullptr;
            std::array<RE::TESGlobal*, kAxisCount> ledger_global{};

            std::array<Apply::ModifierLedger, kAxisCount> ledgers;
            Apply::ModifierLedger refresh; // the carry weight nudge that refreshes speed
            bool refresh_high = false;
            Apply::ConsequenceState consequence;

            // Written by the event sinks, taken by the tick.
            std::atomic<int> pending_cure = static_cast<int>(Apply::FrostbiteCure::Nenhuma);
        };

        State& S()
        {
            static State state;
            return state;
        }

        const char* ToString(Apply::FrostbiteCure cure)
        {
            switch (cure) {
            case Apply::FrostbiteCure::Cama:
                return "Cama";
            case Apply::FrostbiteCure::Templo:
                return "Templo";
            case Apply::FrostbiteCure::Pocao:
                return "Pocao";
            default:
                return "Nenhuma";
            }
        }

        const char* ToString(Apply::DebtBand band)
        {
            switch (band) {
            case Apply::DebtBand::Leve:
                return "Leve";
            case Apply::DebtBand::Pesada:
                return "Pesada";
            default:
                return "Nenhuma";
            }
        }

        const char* ToString(Engine::Thermal::HeatRegime regime)
        {
            switch (regime) {
            case Engine::Thermal::HeatRegime::Ignorado:
                return "Ignorado";
            case Engine::Thermal::HeatRegime::Letal:
                return "Letal";
            default:
                return "SoDesmaio";
            }
        }

        void SetGlobal(RE::TESGlobal* global, float value)
        {
            if (global) {
                global->value = std::isfinite(value) ? value : 0.0f;
            }
        }

        void Mod(RE::ActorValueOwner* owner, RE::ActorValue av, float delta)
        {
            if (owner && delta != 0.0f) {
                owner->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary, av, delta);
            }
        }

        // Every ledger's total to its global: what a save made now must carry.
        void PersistLedgers()
        {
            auto& s = S();
            for (std::size_t i = 0; i < kAxisCount; ++i) {
                SetGlobal(s.ledger_global[i], s.ledgers[i].Applied());
            }
            SetGlobal(s.refresh_global, s.refresh.Applied());
        }

        void ZeroAll(RE::ActorValueOwner* owner)
        {
            auto& s = S();
            for (std::size_t i = 0; i < kAxisCount; ++i) {
                Mod(owner, ValueOf(static_cast<Axis>(i)), s.ledgers[i].Zero());
            }
            Mod(owner, RE::ActorValue::kCarryWeight, s.refresh.Zero());
            s.refresh_high = false;
            SetGlobal(s.cast_offset, 0.0f);
            PersistLedgers();
        }

        bool HasCureDiseaseEffect(RE::MagicItem* item)
        {
            if (!item) {
                return false;
            }
            for (RE::Effect* effect : item->effects) {
                if (effect && effect->baseEffect
                    && effect->baseEffect->GetArchetype() == RE::EffectArchetypes::ArchetypeID::kCureDisease) {
                    return true;
                }
            }
            return false;
        }

        void Queue(Apply::FrostbiteCure cure)
        {
            S().pending_cure = static_cast<int>(cure);
        }

        bool IsPlayer(const RE::NiPointer<RE::TESObjectREFR>& ref)
        {
            return ref && ref.get() == RE::PlayerCharacter::GetSingleton();
        }

        // Potion: the player consumed an ingestible that is neither food nor
        // poison and carries a cure disease effect. Food and ingredients also
        // cure disease in the base game, and are logged and ignored here.
        class EquipSink final : public RE::BSTEventSink<RE::TESEquipEvent>
        {
        public:
            static EquipSink* GetSingleton()
            {
                static EquipSink sink;
                return &sink;
            }

            RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent* a_event, RE::BSTEventSource<RE::TESEquipEvent>*) override
            {
                if (!a_event || !a_event->equipped || !IsPlayer(a_event->actor)) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                RE::TESForm* form = RE::TESForm::LookupByID(a_event->baseObject);
                if (!form) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                if (auto* alchemy = form->As<RE::AlchemyItem>()) {
                    if (!HasCureDiseaseEffect(alchemy)) {
                        return RE::BSEventNotifyControl::kContinue;
                    }
                    if (alchemy->IsFood() || alchemy->IsPoison()) {
                        spdlog::info("CURE trigger=food form={:08X} ignored", a_event->baseObject);
                        return RE::BSEventNotifyControl::kContinue;
                    }
                    spdlog::info("CURE trigger=potion form={:08X}", a_event->baseObject);
                    Queue(Apply::FrostbiteCure::Pocao);
                } else if (auto* ingredient = form->As<RE::IngredientItem>()) {
                    if (HasCureDiseaseEffect(ingredient)) {
                        spdlog::info("CURE trigger=ingredient form={:08X} ignored", a_event->baseObject);
                    }
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        // Temple: the shrine blessing's cure effect landing on the player.
        // Every other cure disease effect is logged, so a potion or a
        // transformation shows up here too - and is not a temple.
        class MagicEffectSink final : public RE::BSTEventSink<RE::TESMagicEffectApplyEvent>
        {
        public:
            static MagicEffectSink* GetSingleton()
            {
                static MagicEffectSink sink;
                return &sink;
            }

            RE::BSEventNotifyControl ProcessEvent(const RE::TESMagicEffectApplyEvent* a_event,
                RE::BSTEventSource<RE::TESMagicEffectApplyEvent>*) override
            {
                if (!a_event || !IsPlayer(a_event->target)) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                if (a_event->magicEffect == kShrineCureEffect) {
                    spdlog::info("CURE trigger=shrine mgef={:08X}", a_event->magicEffect);
                    Queue(Apply::FrostbiteCure::Templo);
                    return RE::BSEventNotifyControl::kContinue;
                }
                auto* effect = RE::TESForm::LookupByID<RE::EffectSetting>(a_event->magicEffect);
                if (effect && effect->GetArchetype() == RE::EffectArchetypes::ArchetypeID::kCureDisease) {
                    spdlog::info("CURE trigger=cure_effect mgef={:08X} not_shrine", a_event->magicEffect);
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        // The script answers with a code; the log line is the positive
        // control that the channel registration landed.
        class RegisterCallback final : public RE::BSScript::IStackCallbackFunctor
        {
        public:
            void operator()(RE::BSScript::Variable a_result) override
            {
                const int code = a_result.IsInt() ? a_result.GetSInt() : -99;
                const char* meaning = code == 1 ? "registered, Longwinter_Core.esp listed"
                    : code == 0                 ? "Lodestone refused the pair"
                    : code == -1                ? "Lodestone not installed"
                    : code == -2                ? "Lodestone older than 1.9.0"
                    : code == -3                ? "registered, but Longwinter_Core.esp not among the contributors"
                                                : "no answer from the script";
                if (code == 1) {
                    spdlog::info("CASTTIME register code={} - {}.", code, meaning);
                } else {
                    spdlog::warn("CASTTIME register code={} - {}. Heat will not slow casting.", code, meaning);
                }
            }

            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
        };

        void RegisterCastTime()
        {
            auto& s = S();
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm || !s.cast_mult || !s.cast_offset) {
                spdlog::warn("CASTTIME dispatch skipped vm={:d} mult={:d} offset={:d}.", vm != nullptr, s.cast_mult != nullptr,
                    s.cast_offset != nullptr);
                return;
            }
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback = RE::make_smart<RegisterCallback>();
            auto* args = RE::MakeFunctionArguments(static_cast<RE::TESGlobal*>(s.cast_mult), static_cast<RE::TESGlobal*>(s.cast_offset));
            const bool queued = vm->DispatchStaticCall(kCastTimeScript, kCastTimeFunction, args, callback);
            spdlog::info("CASTTIME dispatch {}.{} queued={:d}", kCastTimeScript, kCastTimeFunction, queued);
        }

        void Kill(RE::PlayerCharacter* player, RE::ActorValueOwner* owner, const char* why)
        {
            if (player->IsDead()) {
                return;
            }
            if (RE::PlayerCharacter::IsGodMode()) {
                spdlog::info("KILL skipped reason={} god_mode=1", why);
                return;
            }
            if (RE::MagicTarget* target = player->AsMagicTarget(); target && target->IsInvulnerable()) {
                spdlog::info("KILL skipped reason={} invulnerable=1", why);
                return;
            }
            // The same path as any other damage: health reaches zero and the
            // game runs its own death.
            const float health = owner->GetActorValue(RE::ActorValue::kHealth);
            const float max = player->GetActorValueMax(RE::ActorValue::kHealth);
            owner->DamageActorValue(RE::ActorValue::kHealth, health + max + 1.0f);
            spdlog::info("KILL reason={} health_before={:.2f} max={:.2f} dead_after={:d}", why, health, max, player->IsDead());
        }

        // D162: with the rescue on, the rescue lays the body down by
        // animation (Rescue::Begin); the ragdoll knock stays for the faint
        // without a rescue.
        void Faint(RE::PlayerCharacter* player, RE::ActorValueOwner* owner, float push, bool knock, const char* why)
        {
            const float stamina = owner->GetActorValue(RE::ActorValue::kStamina);
            owner->DamageActorValue(RE::ActorValue::kStamina, stamina);
            RE::AIProcess* process = player->GetActorRuntimeData().currentProcess;
            const bool knocked = knock && process != nullptr;
            if (knocked) {
                process->KnockExplosion(player, player->GetPosition(), std::isfinite(push) ? push : 0.0f);
            }
            spdlog::info("FAINT reason={} stamina_before={:.2f} knocked={:d} push={:.2f}", why, stamina, knocked, push);
            Visual::OnFaint();
        }
    }

    void HoldFaint(float seconds)
    {
        auto& s = S();
        const float hold = std::isfinite(seconds) ? (std::max)(0.0f, seconds) : 0.0f;
        s.consequence.faint_cooldown = (std::max)(s.consequence.faint_cooldown, hold);
    }

    void Initialize()
    {
        auto& s = S();
        s.ready = false;
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler) {
            spdlog::error("Consequences: TESDataHandler unavailable - consequences disabled.");
            return;
        }
        const auto global = [handler](std::uint32_t local) {
            return handler->LookupForm<RE::TESGlobal>(local, LW_CORE_PLUGIN_NAME);
        };
        s.cast_mult = global(LW_GLOB_CASTTIME_MULT);
        s.cast_offset = global(LW_GLOB_CASTTIME_OFFSET);
        s.debt = global(LW_GLOB_STATE_DEBT);
        s.frostbite = global(LW_GLOB_STATE_FROSTBITE);
        s.refresh_global = global(LW_GLOB_LEDGER_SPEED_REFRESH);
        bool all = s.cast_mult && s.cast_offset && s.debt && s.frostbite && s.refresh_global;
        for (std::size_t i = 0; i < kAxisCount; ++i) {
            s.ledger_global[i] = global(kLedgerGlobals[i]);
            all = all && s.ledger_global[i];
        }
        s.ready = all;
        spdlog::info("Consequences: cast_mult={:08X} cast_offset={:08X} debt={:08X} frostbite={:08X} - {}.",
            s.cast_mult ? s.cast_mult->GetFormID() : 0, s.cast_offset ? s.cast_offset->GetFormID() : 0,
            s.debt ? s.debt->GetFormID() : 0, s.frostbite ? s.frostbite->GetFormID() : 0, s.ready ? "ready" : "DISABLED");

        if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
            events->AddEventSink<RE::TESEquipEvent>(EquipSink::GetSingleton());
            events->AddEventSink<RE::TESMagicEffectApplyEvent>(MagicEffectSink::GetSingleton());
            spdlog::info("Consequences: TESEquipEvent and TESMagicEffectApplyEvent sinks registered.");
        }
    }

    Restored OnGameLoaded(bool new_game)
    {
        auto& s = S();
        Restored out;
        s.consequence = {};
        s.pending_cure = static_cast<int>(Apply::FrostbiteCure::Nenhuma);
        if (!s.ready) {
            return out;
        }
        SetGlobal(s.cast_mult, 1.0f); // identity: only the offset moves

        auto* player = RE::PlayerCharacter::GetSingleton();
        if (new_game || !player) {
            // A new character carries none of our modifiers, whatever the
            // globals held in memory from an earlier save.
            for (auto& ledger : s.ledgers) {
                ledger.Forget();
            }
            s.refresh.Forget();
            s.refresh_high = false;
            SetGlobal(s.debt, 0.0f);
            SetGlobal(s.frostbite, 0.0f);
            SetGlobal(s.cast_offset, 0.0f);
            PersistLedgers();
            spdlog::info("PERSIST start new_game={:d} player={:d} - clean.", new_game, player != nullptr);
            RegisterCastTime();
            return out;
        }

        // Each ledger against the modifier the actor carries in the same
        // slot. Only the reading that contradicts the saved state is a warning.
        const auto restore = [player](Apply::ModifierLedger& ledger, RE::TESGlobal* global, RE::ActorValue av, const char* name,
                                 Apply::ModifierPersistence persistence) {
            const float saved = global->value;
            const float read = player->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kTemporary, av);
            const Apply::RestoreBranch branch = Apply::ClassifyRestore(saved, read, persistence);
            ledger.Adopt(Apply::RestoredTotal(branch, saved));
            if (branch == Apply::RestoreBranch::NotPersisted) {
                spdlog::warn("LEDGER restore axis={} saved={:.4f} read={:.4f} branch={} persistence={} - the actor lost the modifier the save recorded.",
                    name, saved, read, Apply::ToString(branch), Apply::ToString(persistence));
            } else {
                spdlog::info("LEDGER restore axis={} saved={:.4f} read={:.4f} branch={} persistence={}", name, saved, read,
                    Apply::ToString(branch), Apply::ToString(persistence));
            }
        };
        for (std::size_t i = 0; i < kAxisCount; ++i) {
            const Axis axis = static_cast<Axis>(i);
            restore(s.ledgers[i], s.ledger_global[i], ValueOf(axis), Apply::ToString(axis), Apply::AxisPersistence(axis));
        }
        // Carry weight is not one of the penalty axes, and it was measured
        // with them: the save keeps it.
        restore(s.refresh, s.refresh_global, RE::ActorValue::kCarryWeight, "speed_refresh", Apply::ModifierPersistence::Persists);
        s.refresh_high = s.refresh.Applied() != 0.0f;

        const float debt = s.debt->value;
        out.exposure_debt = std::isfinite(debt) && debt > 0.0f ? debt : 0.0f;
        out.frostbite_marker = s.frostbite->value != 0.0f;
        spdlog::info("PERSIST restore debt={:.3f} frostbite={:d}", out.exposure_debt, out.frostbite_marker);
        RegisterCastTime();
        return out;
    }

    Engine::Thermal::ThermalParams TickParams(const Engine::Thermal::ThermalParams& params, float prev_body_temp, float prev_debt)
    {
        const auto& consequences = Config::Get().Consequences();
        if (!consequences.ligado) {
            return params;
        }
        return Apply::DebtSlowedParams(params, prev_body_temp, prev_debt, consequences);
    }

    Apply::FrostbiteCure TakeCure(bool slept)
    {
        const auto queued = static_cast<Apply::FrostbiteCure>(S().pending_cure.exchange(static_cast<int>(Apply::FrostbiteCure::Nenhuma)));
        if (slept) {
            spdlog::info("CURE trigger=sleep");
            return Apply::FrostbiteCure::Cama;
        }
        return queued;
    }

    std::string Apply(RE::PlayerCharacter* player,
        const Engine::Thermal::ThermalInput& input,
        const Engine::Thermal::ThermalOutput& output,
        float delta_seconds)
    {
        auto& s = S();
        if (!s.ready || !player) {
            return " cq_ready=0";
        }
        RE::ActorValueOwner* owner = player->AsActorValueOwner();
        if (!owner) {
            return " cq_ready=0";
        }
        const auto& params = Config::Get().Consequences();

        // Always persisted: the core's own history, on or off.
        SetGlobal(s.debt, output.exposure_debt);
        SetGlobal(s.frostbite, output.frostbite_marker ? 1.0f : 0.0f);

        const float max_health = player->GetActorValueMax(RE::ActorValue::kHealth);
        const float health = owner->GetActorValue(RE::ActorValue::kHealth);

        Apply::ConsequenceInput in;
        in.difficulty = input.difficulty;
        in.health_fraction = max_health > 0.0f ? health / max_health : 1.0f;
        in.delta_seconds = delta_seconds;
        in.transformed = input.actor_form == Engine::Thermal::ActorForm::Lobisomem
                      || input.actor_form == Engine::Thermal::ActorForm::VampireLord;
        in.rescue_before_death = params.resgate_ligado && params.resgate_desmaio_antes_da_morte;
        const Apply::Consequences c = Apply::Evaluate(output, in, params, s.consequence);

        if (!params.ligado) {
            ZeroAll(owner);
            StageEffect::Clear(player);
            return std::format(" cq_on=0 cq_debt_band={} lg_speed={:.3f}", ToString(c.debt_band), s.ledgers[static_cast<std::size_t>(Axis::Speed)].Applied());
        }

        // --- Events ---
        float damage_points = 0.0f;
        const char* why = output.stage == Engine::Thermal::Stage::Morte ? "Morte" : "Desmaio";
        bool killed = false;
        if (c.kill) {
            Kill(player, owner, why);
            killed = true;
        } else {
            if (c.faint) {
                Faint(player, owner, params.desmaio_empurrao, !params.resgate_ligado, why);
                // D158: the fall opens the rescue - read the world, draw the
                // outcome, and run it under a black screen. Death (B) is the
                // outcome of a failed rescue where the level makes it lethal.
                if (params.resgate_ligado && !Rescue::Active()) {
                    const Apply::FaintSide side =
                        output.stage == Engine::Thermal::Stage::Morte ? Apply::FaintSide::Frio : Apply::FaintSide::Calor;
                    const Apply::FaintDecision d = Rescue::Begin(player, side, c.faint_lethal, input.wetness, why);
                    if (d.outcome == Apply::FaintOutcome::Morte) {
                        Kill(player, owner, "Resgate");
                        killed = true;
                    }
                }
            }
            if (!killed && c.health_damage > 0.0f && max_health > 0.0f) {
                damage_points = c.health_damage * max_health;
                owner->DamageActorValue(RE::ActorValue::kHealth, damage_points);
            }
        }

        // --- Continuous, each through its own ledger ---
        std::array<Apply::AxisReading, kAxisCount> readings{};
        bool speed_moved = false;
        for (std::size_t i = 0; i < kAxisCount; ++i) {
            const Axis axis = static_cast<Axis>(i);
            const RE::ActorValue av = ValueOf(axis);
            Apply::AxisReading& reading = readings[i];
            reading.base = axis == Axis::Health ? owner->GetPermanentActorValue(av) : owner->GetBaseActorValue(av);
            reading.current = owner->GetActorValue(av);
            reading.ours = s.ledgers[i].Applied();
            const float delta = s.ledgers[i].Step(Apply::AxisTarget(axis, c, reading, params), Apply::AxisMinStep(axis, reading, params));
            Mod(owner, av, delta);
            speed_moved = speed_moved || (axis == Axis::Speed && delta != 0.0f);
        }
        // The engine recomputes movement speed only when carried weight
        // changes: every speed change flips a tiny carry weight nudge.
        if (params.refrescar_velocidade) {
            if (speed_moved) {
                s.refresh_high = !s.refresh_high;
            }
            const float nudge = std::isfinite(params.refresco_carga) ? params.refresco_carga : 0.0f;
            Mod(owner, RE::ActorValue::kCarryWeight, s.refresh.Step(s.refresh_high ? nudge : 0.0f));
        } else {
            Mod(owner, RE::ActorValue::kCarryWeight, s.refresh.Zero());
            s.refresh_high = false;
        }

        SetGlobal(s.cast_offset, c.cast_time_offset);
        SetGlobal(s.cast_mult, 1.0f);
        PersistLedgers();

        // D170: what the stage does, shown in Active Effects. Display only.
        // D177: frostbite, wet clothing and exposure debt beside it, each
        // while it lasts, under the same switch.
        if (Config::Get().Visual().efeito_estagio_ligado && !killed) {
            StageEffect::Show(player, output.stage, Apply::StageEffectText(output.stage, c, params, input.difficulty));
            const auto& config = Config::Get();
            const auto wet_level = static_cast<Apply::WetLevel>(Mapper::WetnessLevelOf(input.wetness, config.Mapper()));
            StageEffect::ShowConditions(player, {
                Apply::FrostbiteEffectText(c),
                Apply::WetEffectText(wet_level, input.wetness, input.wet_weight, config.Thermal()),
                Apply::DebtEffectText(output.exposure_debt, params),
            });
        } else {
            StageEffect::Clear(player);
        }

        const auto& L = s.ledgers;
        return std::format(
            " cq_on=1 cq_regime={} cq_dmg={:.3f} cq_kill={:d} cq_faint={:d} cq_frost_pen={:.3f} cq_mag_pen={:.3f} cq_cast_off={:.3f}"
            " cq_vol_mov={:.3f} cq_vol_atk={:.3f} cq_vol_bow={:.3f} cq_debt_band={} cq_recovery={:.3f} cq_transformed={:d}"
            " lg_health={:.3f} lg_magicka={:.3f} lg_stamina={:.3f} lg_speed={:.3f} lg_wpn_r={:.4f} lg_wpn_l={:.4f} lg_bow={:.4f}"
            " lg_heal_rate={:.3f} lg_refresh={:.3f}"
            " av_hp={:.2f} av_hp_max={:.2f} av_hp_perm={:.2f} av_magrate_mult={:.2f} av_speed={:.2f} av_speed_base={:.2f}"
            " av_wpn_r={:.4f} av_wpn_l={:.4f} av_bow={:.4f} glob_cast_off={:.3f} glob_cast_mult={:.3f}",
            ToString(c.heat_regime), damage_points, c.kill, c.faint, c.frostbite_health_penalty, c.magicka_regen_penalty,
            c.cast_time_offset, c.volume.movimento, c.volume.velocidade_ataque_corpo_a_corpo, c.volume.tempo_de_puxar_arco,
            ToString(c.debt_band), Apply::RecoveryFactor(output.exposure_debt, params), in.transformed,
            // In Apply::Axis order (the labels were one axis off since Stamina
            // came in: "lg_speed" printed Stamina and "lg_wpn_r" the speed).
            L[0].Applied(), L[1].Applied(), L[2].Applied(), L[3].Applied(), L[4].Applied(), L[5].Applied(), L[6].Applied(),
            L[7].Applied(),
            s.refresh.Applied(), owner->GetActorValue(RE::ActorValue::kHealth), player->GetActorValueMax(RE::ActorValue::kHealth),
            readings[0].base, owner->GetActorValue(RE::ActorValue::kMagickaRateMult), owner->GetActorValue(RE::ActorValue::kSpeedMult),
            readings[static_cast<std::size_t>(Axis::Speed)].base, owner->GetActorValue(RE::ActorValue::kWeaponSpeedMult),
            owner->GetActorValue(RE::ActorValue::kLeftWeaponSpeedMultiply), owner->GetActorValue(RE::ActorValue::kBowSpeedBonus),
            s.cast_offset->value, s.cast_mult->value);
    }
}
