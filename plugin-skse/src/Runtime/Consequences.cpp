#include "Runtime/Consequences.h"
#include "Apply/Intro.h"
#include "Runtime/Intro.h"

#include "Apply/ActorAxes.h"
#include "Apply/Frostbite.h"
#include "Apply/ModifierLedger.h"
#include "Apply/StageEffect.h"
#include "Mapper/Assemble.h"
#include "Mapper/Body.h"
#include "Mapper/Dump.h"
#include "Runtime/Config.h"
#include "Runtime/Rescue.h"
#include "Runtime/StageEffect.h"
#include "Runtime/Visual.h"

#include <array>
#include <atomic>
#include <cmath>
#include <format>
#include <random>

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
            case Axis::OneHanded:
                return RE::ActorValue::kOneHanded;
            case Axis::TwoHanded:
                return RE::ActorValue::kTwoHanded;
            case Axis::Archery:
                return RE::ActorValue::kArchery;
            case Axis::Block:
                return RE::ActorValue::kBlock;
            case Axis::Alteration:
                return RE::ActorValue::kAlteration;
            case Axis::Conjuration:
                return RE::ActorValue::kConjuration;
            case Axis::Destruction:
                return RE::ActorValue::kDestruction;
            case Axis::Illusion:
                return RE::ActorValue::kIllusion;
            case Axis::Restoration:
                return RE::ActorValue::kRestoration;
            case Axis::Lockpicking:
                return RE::ActorValue::kLockpicking;
            case Axis::Pickpocket:
                return RE::ActorValue::kPickpocket;
            case Axis::Sneak:
                return RE::ActorValue::kSneak;
            case Axis::Speech:
                return RE::ActorValue::kSpeech;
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
            LW_GLOB_LEDGER_ONE_HANDED,
            LW_GLOB_LEDGER_TWO_HANDED,
            LW_GLOB_LEDGER_ARCHERY,
            LW_GLOB_LEDGER_BLOCK,
            LW_GLOB_LEDGER_ALTERATION,
            LW_GLOB_LEDGER_CONJURATION,
            LW_GLOB_LEDGER_DESTRUCTION,
            LW_GLOB_LEDGER_ILLUSION,
            LW_GLOB_LEDGER_RESTORATION,
            LW_GLOB_LEDGER_LOCKPICKING,
            LW_GLOB_LEDGER_PICKPOCKET,
            LW_GLOB_LEDGER_SNEAK,
            LW_GLOB_LEDGER_SPEECH,
        };

        // D257: each part's grade and heal clock, in Apply::BodyPart order.
        constexpr std::array<std::uint32_t, Apply::kBodyPartCount> kFrostGradeGlobals = {
            LW_GLOB_FROST_GRADE_HEAD, LW_GLOB_FROST_GRADE_BODY, LW_GLOB_FROST_GRADE_HANDS, LW_GLOB_FROST_GRADE_FEET
        };
        constexpr std::array<std::uint32_t, Apply::kBodyPartCount> kFrostHealGlobals = {
            LW_GLOB_FROST_HEAL_HEAD, LW_GLOB_FROST_HEAL_BODY, LW_GLOB_FROST_HEAL_HANDS, LW_GLOB_FROST_HEAL_FEET
        };

        struct State
        {
            bool ready = false;
            RE::TESGlobal* cast_mult = nullptr;
            RE::TESGlobal* cast_offset = nullptr;
            RE::TESGlobal* debt = nullptr;
            RE::TESGlobal* frostbite = nullptr;
            RE::TESGlobal* cold_elapsed = nullptr;
            RE::TESGlobal* heat_left = nullptr;
            Apply::ThermalRecovery recovery;
            RE::TESGlobal* refresh_global = nullptr;
            // D183: the thermal state in the save. Its own readiness: an old
            // plugin without these records keeps the consequences working.
            RE::TESGlobal* body = nullptr;
            RE::TESGlobal* wetness = nullptr;
            RE::TESGlobal* rain = nullptr;
            RE::TESGlobal* water = nullptr; // D337: optional, an older plugin has none
            Apply::DamageWarningState damage_warning; // D341
            bool thermal_ready = false;
            std::array<RE::TESGlobal*, kAxisCount> ledger_global{};

            std::array<Apply::ModifierLedger, kAxisCount> ledgers;
            Apply::ModifierLedger refresh; // the carry weight nudge that refreshes speed
            bool refresh_high = false;
            bool combat_suspended = false; // D205: last logged state of the fight hold
            Apply::ConsequenceState consequence;

            // Written by the event sinks, taken by the tick.
            std::atomic<int> pending_cure = static_cast<int>(Apply::FrostbiteCure::Nenhuma);

            // D257: frostbite by body part, and the globals that carry it.
            std::array<RE::TESGlobal*, Apply::kBodyPartCount> frost_grade{};
            std::array<RE::TESGlobal*, Apply::kBodyPartCount> frost_heal{};
            bool frost_ready = false;
            Apply::FrostbiteState frost;
            std::mt19937 rng{ std::random_device{}() };
            std::string last_debuff; // D256: the DEBUFF line is written when it changes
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
        // D203: an Actor* converts to ActorValueOwner* by the compile-time
        // base offset, which is not where the base lives on 1.6.629+ (the
        // accessor picks 0xB0 or 0xB8 at run time). Passing an actor here is
        // a compile error: go through AsActorValueOwner().
        void Mod(RE::Actor*, RE::ActorValue, float) = delete;

        // Every ledger's total to its global: what a save made now must carry.
        void PersistFrost()
        {
            auto& s = S();
            if (!s.frost_ready) {
                return;
            }
            for (std::size_t i = 0; i < Apply::kBodyPartCount; ++i) {
                SetGlobal(s.frost_grade[i], static_cast<float>(s.frost.grade[i]));
                SetGlobal(s.frost_heal[i], s.frost.heal_left[i]);
            }
        }

        // D257: one FROST line per event.
        void LogFrost(const Apply::FrostEvent& e, const char* cure)
        {
            spdlog::info("FROST part={} kind={} grade={}->{} roll={:.3f} chance={:.3f} cure={}", Apply::ToString(e.part),
                Apply::ToString(e.kind), e.before, e.after, e.roll, e.chance, cure);
        }

        float Roll()
        {
            std::uniform_real_distribution<float> u(0.0f, 1.0f);
            return u(S().rng);
        }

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
        void ZeroAll(RE::Actor*) = delete; // D203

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
            // D219: health can sit below zero (a drain past an outside drop of
            // the maximum); health + max + 1 then went NEGATIVE and the damage
            // healed instead of killing. Never less than max + 1.
            owner->DamageActorValue(RE::ActorValue::kHealth, Apply::KillDamage(health, max));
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
        s.consequence.wake_hold = (std::max)(s.consequence.wake_hold, hold);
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
        s.cold_elapsed = global(LW_GLOB_TERMINAL_COLD_ELAPSED);
        s.heat_left = global(LW_GLOB_HEATSTROKE_LEFT);
        if (!s.cold_elapsed || !s.heat_left) {
            spdlog::warn("Consequences: thermal injury recovery globals unavailable.");
        }
        s.refresh_global = global(LW_GLOB_LEDGER_SPEED_REFRESH);
        bool all = s.cast_mult && s.cast_offset && s.debt && s.frostbite && s.refresh_global;
        for (std::size_t i = 0; i < kAxisCount; ++i) {
            s.ledger_global[i] = global(kLedgerGlobals[i]);
            all = all && s.ledger_global[i];
        }
        s.ready = all;
        s.body = global(LW_GLOB_STATE_BODY_TEMP);
        s.wetness = global(LW_GLOB_STATE_WETNESS);
        s.rain = global(LW_GLOB_STATE_RAIN_SECONDS);
        s.water = global(LW_GLOB_STATE_WATER_SHARE);
        s.thermal_ready = s.body && s.wetness && s.rain;
        s.frost_ready = true;
        for (std::size_t i = 0; i < Apply::kBodyPartCount; ++i) {
            s.frost_grade[i] = global(kFrostGradeGlobals[i]);
            s.frost_heal[i] = global(kFrostHealGlobals[i]);
            s.frost_ready = s.frost_ready && s.frost_grade[i] && s.frost_heal[i];
        }
        spdlog::info("Consequences: frostbite globals {} (grade head={:08X}).", s.frost_ready ? "ready" : "MISSING - frostbite not saved",
            s.frost_grade[0] ? s.frost_grade[0]->GetFormID() : 0);
        spdlog::info("Consequences: thermal state body={:08X} wetness={:08X} rain={:08X} - {}.", s.body ? s.body->GetFormID() : 0,
            s.wetness ? s.wetness->GetFormID() : 0, s.rain ? s.rain->GetFormID() : 0, s.thermal_ready ? "ready" : "NOT SAVED");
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
        s.recovery = {};
        if (new_game) {
            SetGlobal(s.cold_elapsed, 0.0f);
            SetGlobal(s.heat_left, 0.0f);
        }
        s.damage_warning = {};
        s.pending_cure = static_cast<int>(Apply::FrostbiteCure::Nenhuma);
        // D183: the thermal state first - it does not depend on the ledgers.
        if (s.thermal_ready) {
            if (new_game) {
                SetGlobal(s.body, 0.0f);
                SetGlobal(s.wetness, 0.0f);
                SetGlobal(s.rain, 0.0f);
                if (s.water) {
                    SetGlobal(s.water, 0.0f);
                }
            }
            const auto& mapper = Config::Get().Mapper();
            const Mapper::RestoredThermal thermal = Mapper::RestoreThermal(s.body->value, s.wetness->value, s.rain->value,
                mapper.chuva_amena_minutos * 60.0f, s.water ? s.water->value : 0.0f);
            out.body_temp = thermal.body_temp;
            out.wetness = thermal.wetness;
            out.rain_seconds = thermal.rain_seconds;
            out.water_share = thermal.water_share;
            spdlog::info("PERSIST water_share={:.3f} global={:08X}", out.water_share, s.water ? s.water->GetFormID() : 0u);
            spdlog::info("PERSIST thermal new_game={:d} saved_body={:.3f} saved_wetness={:.3f} saved_rain={:.1f} -> body={:.3f} wetness={:.3f} rain={:.1f}",
                new_game, s.body->value, s.wetness->value, s.rain->value, out.body_temp, out.wetness, out.rain_seconds);
        } else {
            spdlog::warn("PERSIST thermal not restored: the plugin has no thermal globals.");
        }
        // D257: frostbite by body part, from its globals (zero on a new game).
        if (s.frost_ready) {
            std::array<float, Apply::kBodyPartCount> grades{};
            std::array<float, Apply::kBodyPartCount> heal{};
            for (std::size_t i = 0; i < Apply::kBodyPartCount; ++i) {
                if (new_game) {
                    SetGlobal(s.frost_grade[i], 0.0f);
                    SetGlobal(s.frost_heal[i], 0.0f);
                }
                grades[i] = s.frost_grade[i]->value;
                heal[i] = s.frost_heal[i]->value;
            }
            s.frost = Apply::RestoreFrostbite(grades, heal, Config::Get().Consequences());
            spdlog::info("FROST restore new_game={:d} grades={},{},{},{} heal={:.0f},{:.0f},{:.0f},{:.0f}", new_game, s.frost.grade[0],
                s.frost.grade[1], s.frost.grade[2], s.frost.grade[3], s.frost.heal_left[0], s.frost.heal_left[1], s.frost.heal_left[2],
                s.frost.heal_left[3]);
        } else {
            s.frost = {};
        }
        s.last_debuff.clear();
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
        bool speed_reapplied = false;
        // D203: the run-time base, never the implicit conversion.
        RE::ActorValueOwner* const owner = player->AsActorValueOwner();
        const auto restore = [player, owner, &speed_reapplied](Apply::ModifierLedger& ledger, RE::TESGlobal* global, RE::ActorValue av,
                                 const char* name, Apply::ModifierPersistence persistence) {
            const float saved = global->value;
            const float read = player->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kTemporary, av);
            const Apply::RestoreBranch branch = Apply::ClassifyRestore(saved, read, persistence);
            ledger.Adopt(Apply::RestoredTotal(branch, saved));
            // D201: the actor lost ours - write the saved total back now.
            const float reapplied = Apply::ReappliedOnRestore(branch, saved);
            Mod(owner, av, reapplied);
            if (av == RE::ActorValue::kSpeedMult && reapplied != 0.0f) {
                speed_reapplied = true;
            }
            if (branch == Apply::RestoreBranch::NotPersisted) {
                const float after = player->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kTemporary, av);
                spdlog::warn("LEDGER restore axis={} saved={:.4f} read={:.4f} branch={} persistence={} reapplied={:.4f} after={:.4f} - the actor lost the modifier the save recorded; written back.",
                    name, saved, read, Apply::ToString(branch), Apply::ToString(persistence), reapplied, after);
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
        // D201: the engine recomputes movement speed only when carried
        // weight changes - a speed written back flips the nudge, as a tick does.
        const auto& cparams = Config::Get().Consequences();
        if (speed_reapplied && cparams.refrescar_velocidade) {
            s.refresh_high = !s.refresh_high;
            const float nudge = std::isfinite(cparams.refresco_carga) ? cparams.refresco_carga : 0.0f;
            Mod(owner, RE::ActorValue::kCarryWeight, s.refresh.Step(s.refresh_high ? nudge : 0.0f));
            spdlog::info("LEDGER restore speed refresh high={:d}", s.refresh_high);
        }
        PersistLedgers();

        const float debt = s.debt->value;
        out.exposure_debt = std::isfinite(debt) && debt > 0.0f ? debt : 0.0f;
        out.frostbite_marker = s.frostbite->value != 0.0f;
        spdlog::info("PERSIST restore debt={:.3f} frostbite={:d}", out.exposure_debt, out.frostbite_marker);
        s.recovery = Apply::RestoreThermalRecovery(out.frostbite_marker, s.cold_elapsed ? s.cold_elapsed->value : 0.0f,
            s.heat_left ? s.heat_left->value : 0.0f);
        spdlog::info("INJURY restore cold={:d} cold_elapsed={:.2f} heat_left={:.2f}",
            out.frostbite_marker, s.recovery.cold_elapsed, s.recovery.heat_left);
        RegisterCastTime();
        return out;
    }

    void PersistThermal(float body_temp, float wetness, float rain_seconds, float water_share)
    {
        auto& s = S();
        if (!s.thermal_ready) {
            return;
        }
        SetGlobal(s.body, body_temp);
        SetGlobal(s.wetness, wetness);
        SetGlobal(s.rain, rain_seconds);
        if (s.water) {
            SetGlobal(s.water, water_share);
        }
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
        Apply::FrostbiteCure cure = queued;
        if (slept) {
            spdlog::info("CURE trigger=sleep");
            cure = Apply::FrostbiteCure::Cama;
        }
        // D257: the three cures of D083 heal every frostbitten part too.
        if (cure != Apply::FrostbiteCure::Nenhuma) {
            S().recovery.cold_elapsed = 0.0f;
            for (const auto& e : Apply::CureFrostbite(S().frost, cure)) {
                LogFrost(e, ToString(cure));
            }
            PersistFrost();
        }
        return cure;
    }

    std::string Apply(RE::PlayerCharacter* player,
        const Engine::Thermal::ThermalInput& input,
        Engine::Thermal::ThermalOutput& output,
        float delta_seconds,
        const std::array<bool, 4>& covered,
        Apply::RecoverySample recovery)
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

        const float max_health = player->GetActorValueMax(RE::ActorValue::kHealth);
        const float health = owner->GetActorValue(RE::ActorValue::kHealth);

        Apply::ConsequenceInput in;
        in.difficulty = input.difficulty;
        in.health_fraction = max_health > 0.0f ? health / max_health : 1.0f;
        in.delta_seconds = delta_seconds;
        in.transformed = input.actor_form == Engine::Thermal::ActorForm::Lobisomem
                      || input.actor_form == Engine::Thermal::ActorForm::VampireLord;
        in.rescue_before_death = params.resgate_ligado && params.resgate_desmaio_antes_da_morte;
        in.in_combat = player->IsInCombat();
        in.in_water = input.is_swimming;
        const bool rescuing = Rescue::Active();
        const bool injuries_ready = s.cold_elapsed && s.heat_left;
        const bool can_recover = params.ligado && injuries_ready && input.actor_form == Engine::Thermal::ActorForm::None &&
            !rescuing && !player->IsInRagdollState() && !player->IsDead();
        if (!can_recover) {
            recovery.seconds = 0.0f;
        }
        recovery.resting_in_heat_regime = recovery.resting_in_heat_regime && !in.in_combat &&
            Apply::EffectiveHeatRegime(input.difficulty, params) != Engine::Thermal::HeatRegime::Ignorado;
        const bool had_cold = output.frostbite_marker;
        const bool had_heat = s.recovery.heat_left > 0.0f;
        Apply::AdvanceThermalRecovery(s.recovery, output, recovery);
        in.cold_recovery_seconds = s.recovery.cold_elapsed;
        if (had_cold && !output.frostbite_marker) {
            spdlog::info("INJURY cold recovered");
        }
        if (had_heat && s.recovery.heat_left <= 0.0f) {
            spdlog::info("INJURY heatstroke recovered");
        }
        // The tick carries this final marker forward as well.
        SetGlobal(s.debt, output.exposure_debt);
        SetGlobal(s.frostbite, output.frostbite_marker ? 1.0f : 0.0f);
        SetGlobal(s.cold_elapsed, s.recovery.cold_elapsed);
        // D257: a vampire never takes frostbite; a transformation freezes the
        // draw and the healing, and keeps the penalties.
        const bool vampire = input.actor_form == Engine::Thermal::ActorForm::VampiroComum
                          || input.actor_form == Engine::Thermal::ActorForm::VampireLord;
        if (params.ligado) {
            Apply::FrostbiteInput fin;
            fin.body_temp = output.body_temp;
            fin.delta_seconds = delta_seconds;
            fin.covered = covered;
            fin.immune = vampire;
            fin.frozen = in.transformed;
            for (auto& roll : fin.rolls) {
                roll = Roll();
            }
            for (const auto& e : Apply::StepFrostbite(s.frost, fin, params)) {
                LogFrost(e, "none");
            }
        }
        in.frostbite_grades = s.frost.grade;
        Apply::Consequences c = Apply::Evaluate(output, in, params, s.consequence);
        // D205: one line when the fight starts holding the penalties back, one
        // when it lets them go.
        if (c.combat_suspended != s.combat_suspended) {
            s.combat_suspended = c.combat_suspended;
            spdlog::info("COMBAT suspend={:d} stage={} body={:.2f} slowness_now={:.3f} - {}", c.combat_suspended,
                Mapper::ToString(output.stage), output.body_temp, Apply::ThermalSlowness(output.body_temp, params),
                c.combat_suspended ? "penalties held back for the fight" : "the fight is over, penalties back at the value of the moment");
        }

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
                if (injuries_ready && !killed && !rescuing && Apply::RecordHeatFaint(s.recovery, output.stage, c)) {
                    spdlog::info("INJURY heatstroke acquired heat_left={:.0f}", s.recovery.heat_left);
                }
                // D257: a cold faint draws frostbite once more.
                if (!killed && output.stage == Engine::Thermal::Stage::Morte) {
                    const float roll = Roll();
                    const float pick = Roll();
                    const auto events = Apply::RescueFrostbite(s.frost, covered, vampire, roll, pick, params);
                    for (const auto& e : events) {
                        LogFrost(e, "none");
                    }
                    if (events.empty()) {
                        spdlog::info("FROST kind=rescue hit=0 roll={:.3f} chance={:.3f} immune={:d}", roll,
                            params.ulceracao_chance_resgate, vampire);
                    }
                }
            }
            if (!killed && c.health_damage > 0.0f && max_health > 0.0f) {
                damage_points = c.health_damage * max_health;
                owner->DamageActorValue(RE::ActorValue::kHealth, damage_points);
            }
        }
        SetGlobal(s.heat_left, s.recovery.heat_left);
        c.heatstroke_stamina_penalty = Apply::HeatstrokePenalty(s.recovery, c, input.difficulty);
        // D341: the cold starts to wound - say so, by the hints' form.
        {
            const auto& intro = Config::Get().Visual().inicio;
            if (Intro::Refused() || !intro.ligado || !intro.avisos) {
                s.damage_warning = {};
            } else if (Apply::StepDamageWarning(s.damage_warning, damage_points > 0.0f, input.delta_seconds, intro)) {
                Intro::ShowWarning(intro.texto_dano, "cold_wound");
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
            const bool linear_recovery = axis == Axis::Health ||
                (axis == Axis::Stamina && (had_heat || s.recovery.heat_left > 0.0f));
            const float step = linear_recovery ? 0.0f : Apply::AxisMinStep(axis, reading, params);
            const float delta = s.ledgers[i].Step(Apply::AxisTarget(axis, c, reading, params), step);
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

        // D257: frostbitten hands add to the casting delay.
        SetGlobal(s.cast_offset, c.cast_time_offset + c.frostbite.cast_seconds);
        SetGlobal(s.cast_mult, 1.0f);
        PersistLedgers();
        PersistFrost();

        // D256, D257: what the stage and frostbite take, when it changes.
        {
            const auto& k = c.stage_skills;
            const auto& f = c.frostbite;
            const auto applied = [&s](Axis axis) { return s.ledgers[static_cast<std::size_t>(axis)].Applied(); };
            std::string line = std::format(
                "stage={} heal_regen={:.2f} skills combat={:.0f} magic={:.0f} thievery={:.0f} sneak={:.0f} speech={:.0f}"
                " frost grades={},{},{},{} regen={:.2f} combat={:.0f} magic={:.0f} thievery={:.0f} sneak={:.0f} speech={:.0f}"
                " speed={:.2f} bow={:.2f} cast={:.2f}"
                " applied one_handed={:.0f} destruction={:.0f} lockpicking={:.0f} sneak={:.0f} speech={:.0f}",
                Mapper::ToString(output.stage), c.health_regen_penalty, k.combat, k.magic, k.thievery, k.sneak, k.speech,
                s.frost.grade[0], s.frost.grade[1], s.frost.grade[2], s.frost.grade[3], f.regen, f.skills.combat, f.skills.magic,
                f.skills.thievery, f.skills.sneak, f.skills.speech, f.speed, f.bow, f.cast_seconds, applied(Axis::OneHanded),
                applied(Axis::Destruction), applied(Axis::Lockpicking), applied(Axis::Sneak), applied(Axis::Speech));
            if (line != s.last_debuff) {
                spdlog::info("DEBUFF {}", line);
                s.last_debuff = std::move(line);
            }
        }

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
                Apply::FrostbitePartText(Apply::BodyPart::Cabeca, s.frost.grade[0], params, input.difficulty),
                Apply::FrostbitePartText(Apply::BodyPart::Corpo, s.frost.grade[1], params, input.difficulty),
                Apply::FrostbitePartText(Apply::BodyPart::Maos, s.frost.grade[2], params, input.difficulty),
                Apply::FrostbitePartText(Apply::BodyPart::Pes, s.frost.grade[3], params, input.difficulty),
                Apply::ColdDamageEffectText(output.stage, params, input.difficulty),
                Apply::HeatstrokeEffectText(s.recovery, c),
            });
        } else {
            StageEffect::Clear(player);
        }

        const auto& L = s.ledgers;
        return std::format(
            " cq_on=1 cq_combat={:d} cq_regime={} cq_dmg={:.3f} cq_kill={:d} cq_faint={:d} cq_frost_pen={:.3f} cq_mag_pen={:.3f} cq_cast_off={:.3f}"
            " cq_vol_mov={:.3f} cq_vol_atk={:.3f} cq_vol_bow={:.3f} cq_debt_band={} cq_recovery={:.3f} cq_transformed={:d} cq_wake_hold={:.1f}"
            " lg_health={:.3f} lg_magicka={:.3f} lg_stamina={:.3f} lg_speed={:.3f} lg_wpn_r={:.4f} lg_wpn_l={:.4f} lg_bow={:.4f}"
            " lg_heal_rate={:.3f} lg_refresh={:.3f}"
            " av_hp={:.2f} av_hp_max={:.2f} av_hp_perm={:.2f} av_magrate_mult={:.2f} av_speed={:.2f} av_speed_base={:.2f}"
            " av_wpn_r={:.4f} av_wpn_l={:.4f} av_bow={:.4f} glob_cast_off={:.3f} glob_cast_mult={:.3f}"
            " injury_env={:.2f} injury_air={:.2f} injury_dt={:.3f} injury_rest={:d} cold_elapsed={:.2f}"
            " heat_left={:.2f} heatstroke_stamina={:.3f} cq_stamina_pen={:.3f}",
            c.combat_suspended, ToString(c.heat_regime), damage_points, c.kill, c.faint, c.frostbite_health_penalty, c.magicka_regen_penalty,
            c.cast_time_offset, c.volume.movimento, c.volume.velocidade_ataque_corpo_a_corpo, c.volume.tempo_de_puxar_arco,
            ToString(c.debt_band), Apply::RecoveryFactor(output.exposure_debt, params), in.transformed, s.consequence.wake_hold,
            // In Apply::Axis order (the labels were one axis off since Stamina
            // came in: "lg_speed" printed Stamina and "lg_wpn_r" the speed).
            L[0].Applied(), L[1].Applied(), L[2].Applied(), L[3].Applied(), L[4].Applied(), L[5].Applied(), L[6].Applied(),
            L[7].Applied(),
            s.refresh.Applied(), owner->GetActorValue(RE::ActorValue::kHealth), player->GetActorValueMax(RE::ActorValue::kHealth),
            readings[0].base, owner->GetActorValue(RE::ActorValue::kMagickaRateMult), owner->GetActorValue(RE::ActorValue::kSpeedMult),
            readings[static_cast<std::size_t>(Axis::Speed)].base, owner->GetActorValue(RE::ActorValue::kWeaponSpeedMult),
            owner->GetActorValue(RE::ActorValue::kLeftWeaponSpeedMultiply), owner->GetActorValue(RE::ActorValue::kBowSpeedBonus),
            s.cast_offset->value, s.cast_mult->value, recovery.environment, recovery.local_air, recovery.seconds,
            recovery.resting_in_heat_regime, s.recovery.cold_elapsed, s.recovery.heat_left, c.heatstroke_stamina_penalty,
            c.stamina_regen_penalty);
    }
}
