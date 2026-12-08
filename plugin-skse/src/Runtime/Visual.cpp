#include "Runtime/Visual.h"

#include <atomic>
#include <chrono>
#include <string_view>

#include "Apply/Visual.h"
#include "Mapper/Dump.h"
#include "Mapper/MapperParams.h"
#include "Runtime/Camp.h"
#include "Runtime/Config.h"
#include "Runtime/HeatIdle.h"
#include "Runtime/Hud.h"
#include "Runtime/Rescue.h"
#include "RE/S/State.h"

namespace Longwinter::Runtime::Visual
{
    namespace
    {
        constexpr unsigned kHeatMovementInput = 1;
        constexpr unsigned kHeatActionInput = 2;
        // A form named in the .ini, resolved once per name: the lookup runs
        // again only when the .ini points it somewhere else.
        template <class T>
        struct Resolved
        {
            Apply::FormRef ref;
            T* form = nullptr;
            bool tried = false;

            T* Get(const Apply::FormRef& wanted, const char* what)
            {
                if (tried && ref == wanted) {
                    return form;
                }
                ref = wanted;
                tried = true;
                form = nullptr;
                if (auto* handler = RE::TESDataHandler::GetSingleton()) {
                    form = handler->LookupForm<T>(wanted.local_id, wanted.plugin);
                }
                if (form) {
                    spdlog::info("VISUAL form {} = {}|{:06X} -> {:08X}", what, wanted.plugin, wanted.local_id, form->GetFormID());
                } else {
                    spdlog::warn("VISUAL form {} = {}|{:06X} not found - that effect is skipped.", what, wanted.plugin,
                        wanted.local_id);
                }
                return form;
            }
        };

        struct State
        {
            double clock = 0.0; // real seconds of ticks since the load
            Apply::MessageGate gate;
            Apply::ShakeTimer shake;
            Apply::ColdSignTimer cold_sign;
            Apply::WarmHandsRest hand_rest;
            const char* cold_sign_last_skip = nullptr; // a skip is logged when it changes, not every tick
            RE::FormID cold_sign_last_fire = 0;
            // D221: real seconds since the last tick in combat.
            float since_combat = 1.0e9f;
            // D227: the stillness and the grace, frame by frame on real time,
            // and the gesture a step breaks.
            Apply::ColdSignQuiet quiet;
            Apply::ColdSignGesture gesture;
            std::chrono::steady_clock::time_point last_frame{};
            bool has_frame = false;
            RE::TESObjectCELL* frame_cell = nullptr;
            RE::NiPoint3 frame_position{};
            bool heat_idle_stage = false;
            Apply::HeatGestureCadence heat_cadence;
            std::atomic_uint heat_idle_input{0};

            // The tint on the screen right now, as this module put it there.
            RE::TESImageSpaceModifier* tint = nullptr;
            Apply::ScreenTarget tint_target;

            Resolved<RE::TESImageSpaceModifier> cold;
            Resolved<RE::TESImageSpaceModifier> hot;
            Resolved<RE::TESImageSpaceModifier> fade;
            Resolved<RE::TESIdleForm> drink;
            // D291: the animation object of the drink, and its model while the mug stands in.
            Resolved<RE::TESObjectANIO> drink_object;
            std::string drink_object_model;
            bool mug_in = false;
            double mug_until = 0.0;
            // D311: 0 none, 1 the hands going down, 2 the idle playing.
            int drink_step = 0;
            float drink_clock = 0.0f;
            Resolved<RE::TESIdleForm> cold_idle;
            Resolved<RE::TESIdleForm> cold_idle_fire; // D306
            Resolved<RE::TESIdleForm> cold_idle_stop;
            std::optional<Mapper::HandWarmingFire> warming_hands;
            bool warm_hands_idle_seen = false;
            std::chrono::steady_clock::time_point next_spectral_prompt{};
            bool spectral_prompt = false;
            Apply::WarmHandsActivatePress activate_press;
            Resolved<RE::BGSSoundDescriptorForm> ice; // D266
        };

        State& S()
        {
            static State state;
            return state;
        }

        // Conserto rodada 10 C (D345), a probe: every tag the player's graph
        // sends while the drink plays, with the seconds since the idle, so the
        // round tells when the drink's object comes and goes. At most
        // kDrinkTagLines lines per drink; the sink leaves when the drink ends.
        class DrinkGraphSink final : public RE::BSTEventSink<RE::BSAnimationGraphEvent>
        {
        public:
            static constexpr int kDrinkTagLines = 40;
            std::atomic<int> lines{ 0 };
            std::atomic<bool> on{ false };
            std::chrono::steady_clock::time_point since{};

            RE::BSEventNotifyControl ProcessEvent(const RE::BSAnimationGraphEvent* a_event,
                RE::BSTEventSource<RE::BSAnimationGraphEvent>*) override
            {
                if (!a_event || !on.load()) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                const int n = lines.fetch_add(1);
                if (n < kDrinkTagLines) {
                    const float t = std::chrono::duration<float>(std::chrono::steady_clock::now() - since).count();
                    spdlog::info("VISUAL drink anim tag={} payload={} t={:.2f}", a_event->tag.c_str(), a_event->payload.c_str(), t);
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        DrinkGraphSink& DrinkSink()
        {
            static DrinkGraphSink sink;
            return sink;
        }

        void DrinkProbe(RE::PlayerCharacter* player, bool start)
        {
            auto& sink = DrinkSink();
            if (!player) {
                return;
            }
            if (start) {
                sink.lines = 0;
                sink.since = std::chrono::steady_clock::now();
                sink.on = true;
                const bool added = player->AddAnimationGraphEventSink(&sink);
                spdlog::info("VISUAL drink probe on graph_sink={:d}", added);
            } else if (sink.on.exchange(false)) {
                player->RemoveAnimationGraphEventSink(&sink);
                spdlog::info("VISUAL drink probe off tags={}", sink.lines.load());
            }
        }

        std::uint32_t IdOf(const RE::TESForm* form)
        {
            return form ? form->GetFormID() : 0;
        }

        void Message(const Engine::Thermal::ThermalOutput& output, const Apply::VisualParams& params)
        {
            auto& s = S();
            const Apply::MessageTrend trend = Apply::TrendOf(output.stage, output.stage_direction);
            const char* stage = Mapper::ToString(output.stage);
            if (!params.mensagem_ligada) {
                spdlog::info("VISUAL msg stage={} dir={} shown=0 reason=off", stage, Apply::ToString(trend));
                return;
            }
            const auto verdict = s.gate.Decide(output.stage, s.clock, params.mensagem_intervalo_segundos);
            if (verdict == Apply::MessageGate::Verdict::Held) {
                spdlog::info("VISUAL msg stage={} dir={} shown=0 reason=held interval={:.0f}", stage, Apply::ToString(trend),
                    params.mensagem_intervalo_segundos);
                return;
            }
            const std::string text = Apply::MessageText(output.stage, trend, params);
            RE::SendHUDMessage::ShowHUDMessage(text.c_str());
            spdlog::info("VISUAL msg stage={} dir={} shown=1 reason=change color={:d} text=\"{}\"", stage, Apply::ToString(trend),
                params.mensagem_cor, text);
        }

        void StopTint(const char* why)
        {
            auto& s = S();
            if (!s.tint) {
                return;
            }
            RE::ImageSpaceModifierInstanceForm::Stop(s.tint);
            spdlog::info("VISUAL imod off={:08X} reason={}", IdOf(s.tint), why);
            s.tint = nullptr;
            s.tint_target = {};
        }

        // D266: one base-game sound of ice on the player, at the volume asked.
        // BSAudioManager::GetSoundHandle / BSSoundHandle (RE/B/BSAudioManager.h:45,
        // RE/B/BSSoundHandle.h:43-47, commonlib-scout 2026-11-25).
        void PlayIce(const Apply::VisualParams& params, const char* stage)
        {
            auto& s = S();
            RE::BGSSoundDescriptorForm* sound = s.ice.Get(params.som_gelo, "som_gelo");
            auto* audio = RE::BSAudioManager::GetSingleton();
            if (!sound || !audio) {
                spdlog::info("VISUAL ice sound=0 ok=0 skip=noform stage={}", stage);
                return;
            }
            const float volume = std::clamp(params.som_gelo_volume, 0.0f, 1.0f);
            RE::BSSoundHandle handle;
            bool ok = audio->GetSoundHandle(handle, sound);
            if (ok) {
                handle.SetVolume(volume);
                if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                    if (auto* node = player->Get3D()) {
                        handle.SetObjectToFollow(node);
                    }
                }
                ok = handle.Play();
            }
            spdlog::info("VISUAL ice sound={:08X} volume={:.2f} stage={} ok={:d}", IdOf(sound), volume, stage, ok);
        }

        void Tint(const Engine::Thermal::ThermalOutput& output, const Apply::VisualParams& params)
        {
            auto& s = S();
            const Apply::ScreenTarget target = params.tela_ligada ? Apply::ScreenFor(output.stage, params) : Apply::ScreenTarget{};
            RE::TESImageSpaceModifier* wanted = nullptr;
            if (target.side == Apply::VisualSide::Cold) {
                wanted = s.cold.Get(params.tela_frio, "tela_frio");
            } else if (target.side == Apply::VisualSide::Hot) {
                wanted = s.hot.Get(params.tela_calor, "tela_calor");
            }
            if (wanted == s.tint && target == s.tint_target) {
                return;
            }
            // No strength setter on a running modifier: a new strength is a
            // stop and a new trigger.
            const Apply::ScreenTarget before = s.tint_target; // D266
            StopTint(params.tela_ligada ? "stage" : "off");
            if (!wanted) {
                return;
            }
            // Held as applied even when the trigger returns nothing, so a
            // refused trigger is logged once and not retried every tick.
            const bool ok = RE::ImageSpaceModifierInstanceForm::Trigger(wanted, target.strength, nullptr) != nullptr;
            s.tint = wanted;
            s.tint_target = target;
            spdlog::info("VISUAL imod on={:08X} side={} level={} strength={:.2f} stage={} ok={:d}", IdOf(wanted),
                Apply::ToString(target.side), target.level, target.strength, Mapper::ToString(output.stage), ok);
            if (Apply::IceSoundOn(before, target, params)) {
                PlayIce(params, Mapper::ToString(output.stage));
            }
        }

        void Shake(RE::PlayerCharacter* player, const Engine::Thermal::ThermalOutput& output, float delta_seconds,
            const Apply::VisualParams& params)
        {
            auto& s = S();
            const bool active = params.tremor_ligado && Apply::ShakesIn(output.stage);
            if (!s.shake.Advance(active, delta_seconds, params.tremor_intervalo_segundos)) {
                return;
            }
            RE::ShakeCamera(params.tremor_forca, player->GetPosition(), params.tremor_duracao_segundos);
            spdlog::info("VISUAL shake strength={:.2f} duration={:.2f} stage={}", params.tremor_forca, params.tremor_duracao_segundos,
                Mapper::ToString(output.stage));
        }

        constexpr const char* kRefused = "refused";

        // D221: a living actor hostile to the player, or fighting the player,
        // within `meters`. High process only: anyone near enough to matter is
        // in it.
        bool EnemyNear(RE::PlayerCharacter* player, float meters)
        {
            auto* lists = RE::ProcessLists::GetSingleton();
            if (!player || !lists || !(meters > 0.0f)) {
                return false;
            }
            const RE::NiPoint3 origin = player->GetPosition();
            const float reach = meters * Mapper::kUnitsPerMeter;
            bool found = false;
            lists->ForEachHighActor([&](RE::Actor* actor) {
                if (!actor || actor == player || actor->IsDead() || actor->IsPlayerTeammate()) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                if (origin.GetDistance(actor->GetPosition()) > reach) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const auto target = actor->GetActorRuntimeData().currentCombatTarget.get();
                const bool fighting_player = actor->IsInCombat() && target.get() == player;
                if (fighting_player || actor->IsHostileToActor(player)) {
                    found = true;
                    return RE::BSContainer::ForEachResult::kStop;
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
            return found;
        }

        // D209: why the body cannot take the idle now, or nullptr when it can.
        // The idle plays only on a body standing still with nothing in its
        // hands; anything else waits for the next tick.
        const char* IdleBlocker(RE::PlayerCharacter* player, bool check_moving, const Apply::ColdSignQuiet* quiet = nullptr,
            const Apply::VisualParams* params = nullptr, bool allow_movement = false)
        {
            RE::AIProcess* process = player ? player->GetActorRuntimeData().currentProcess : nullptr;
            const RE::ActorState* state = player ? player->AsActorState() : nullptr;
            if (!player || !process || !state) {
                return "noactor";
            }
            if (player->IsDead()) {
                return "dead";
            }
            if (player->IsOnMount()) {
                return "mounted";
            }
            if (state->IsSwimming()) {
                return "swimming";
            }
            if (state->IsSitting() || state->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal) {
                return "sitting";
            }
            if (player->IsInKillMove()) {
                return "killmove";
            }
            if (!check_moving) {
                return nullptr;
            }
            if (state->IsWeaponDrawn()) {
                return "weapon";
            }
            if (player->IsSneaking()) {
                return "sneaking";
            }
            if (!allow_movement && player->IsMoving()) {
                return "moving";
            }
            // D221: hands empty - a lit torch stays in the left hand with the
            // weapon sheathed, and the idle would play through it.
            if (const RE::TESForm* left = player->GetEquippedObject(true); left && left->GetFormType() == RE::FormType::Light) {
                return "torch";
            }
            // D221: still for a moment first, so the idle does not catch the
            // step the player is about to take. D227: on real time, frame by
            // frame, and past the grace after a door, a load or a menu.
            if (params && quiet) {
                if (quiet->Still() < params->sinal_frio_parado_segundos) {
                    return "settling";
                }
                if (quiet->Calm() < params->sinal_frio_carencia_segundos) {
                    return "grace";
                }
            }
            if (Rescue::Active()) {
                return "rescue";
            }
            return nullptr;
        }

        void LogColdSign(RE::TESIdleForm* idle, bool ok, const char* skip, Apply::ColdSignReason reason,
            const Apply::ColdSignInput& in, const std::optional<Mapper::HandWarmingFire>& fire)
        {
            auto& s = S();
            const auto fire_id = fire ? fire->ref : 0;
            if (ok || skip != s.cold_sign_last_skip || fire_id != s.cold_sign_last_fire) {
                spdlog::info("VISUAL coldsign idle={:08X} ok={:d} skip={} reason={} stage={} wet={:.3f} ambient={:.2f} still={:.2f} calm={:.2f} fire={:08X} fire_base={:08X} fire_real_m={:.2f} fire_gate={}",
                    IdOf(idle), ok, ok ? "-" : skip, Apply::ToString(reason), Mapper::ToString(in.stage),
                    in.wetness, in.place_ambient, s.quiet.Still(), s.quiet.Calm(),
                    fire_id, fire ? fire->base : 0, fire ? fire->real_distance_units / Mapper::kUnitsPerMeter : -1.0f,
                    Mapper::HandWarmingInReach(fire) ? "in_reach" : fire ? "out_of_reach" : "none");
            }
            s.cold_sign_last_skip = skip;
            s.cold_sign_last_fire = fire_id;
        }

        const RE::TESIdleForm* CurrentIdle(RE::PlayerCharacter* player)
        {
            const auto* process = player->GetActorRuntimeData().currentProcess;
            return process && process->high ? process->high->currentProcessIdle : nullptr;
        }

        std::optional<Camp::SpectralBedSight> CrosshairRay()
        {
            const auto* camera = RE::PlayerCamera::GetSingleton();
            const auto* screen = RE::BSGraphics::State::GetSingleton();
            if (!camera || !camera->cameraRoot || !screen || !screen->screenWidth || !screen->screenHeight ||
                (!camera->IsInFirstPerson() && !camera->IsInThirdPerson())) {
                return std::nullopt;
            }
            for (const auto& child : camera->cameraRoot->GetChildren()) {
                if (auto* view = netimmerse_cast<RE::NiCamera*>(child.get())) {
                    RE::NiPoint3 origin{}, direction{};
                    if (view->WindowPointToRay(static_cast<int>(screen->screenWidth / 2), static_cast<int>(screen->screenHeight / 2),
                            origin, direction, static_cast<float>(screen->screenWidth), static_cast<float>(screen->screenHeight))) {
                        return Camp::SpectralBedSight{ origin, direction };
                    }
                    break;
                }
            }
            return std::nullopt;
        }

        float AimDownComponent()
        {
            const auto ray = CrosshairRay();
            const float length = ray ? ray->direction.Length() : 0.0f;
            return length > 0.0f ? ray->direction.z / length : 0.0f;
        }

        bool SpectralInputAvailable()
        {
            const auto* map = RE::ControlMap::GetSingleton();
            auto* ui = RE::UI::GetSingleton();
            return map && map->IsActivateControlsEnabled() && ui && !ui->GameIsPaused() &&
                ui->IsMenuOpen(RE::HUDMenu::MENU_NAME) && !WorldMenuOpen() && !Rescue::Active() &&
                Camp::HasConjuredShelter(Mapper::ConjuredShelter::Maior);
        }

        RE::BSFixedString ActivationBinding(RE::ControlMap& map)
        {
            auto* input = RE::BSInputDeviceManager::GetSingleton();
            const auto* events = RE::UserEvents::GetSingleton();
            const auto device = input && input->IsGamepadEnabled() ? RE::INPUT_DEVICE::kGamepad : RE::INPUT_DEVICE::kKeyboard;
            RE::BSFixedString binding;
            if (events && (map.GetButtonNameFromUserEvent(events->activate, device, binding) ||
                (device == RE::INPUT_DEVICE::kKeyboard &&
                 map.GetButtonNameFromUserEvent(events->activate, RE::INPUT_DEVICE::kMouse, binding)))) {
                return binding;
            }
            return {};
        }

        void UpdateSpectralPrompt(RE::PlayerCharacter* player, std::chrono::steady_clock::time_point now, bool interrupted)
        {
            auto& s = S();
            if (s.warming_hands) {
                s.spectral_prompt = false;
                return;
            }
            if (!interrupted && now < s.next_spectral_prompt) {
                return;
            }
            s.next_spectral_prompt = now + std::chrono::milliseconds(100);
            const auto ray = !interrupted && SpectralInputAvailable() ? CrosshairRay() : std::nullopt;
            const char* label = ray ? Camp::SpectralBedPrompt(player, *ray) : nullptr;
            if (label) {
                auto* map = RE::ControlMap::GetSingleton();
                const auto binding = map ? ActivationBinding(*map) : RE::BSFixedString{};
                Hud::UpdateContextPrompt(true, binding.empty() ? std::string_view{} : std::string_view(binding.c_str()), label);
            } else if (s.spectral_prompt) {
                Hud::UpdateContextPrompt(false);
            }
            s.spectral_prompt = label != nullptr;
        }

        void UpdateWarmHandsPrompt(RE::PlayerCharacter* player)
        {
            const auto* crosshair = RE::CrosshairPickData::GetSingleton();
            const auto target = crosshair ? crosshair->GetActiveTarget().get() : RE::NiPointer<RE::TESObjectREFR>{};
            const bool aimed_at_target = !crosshair || (target && target.get() != player);
            auto* map = RE::ControlMap::GetSingleton();
            auto* ui = RE::UI::GetSingleton();
            if (!map || !map->IsActivateControlsEnabled() || !ui || !ui->IsMenuOpen(RE::HUDMenu::MENU_NAME) ||
                !Apply::WarmHandsPromptVisible(S().warming_hands.has_value(), aimed_at_target, AimDownComponent())) {
                Hud::UpdateContextPrompt(false);
                return;
            }
            const auto binding = ActivationBinding(*map);
            Hud::UpdateContextPrompt(true, !binding.empty() ? std::string_view(binding.c_str()) : std::string_view{});
        }

        void ColdSign(RE::PlayerCharacter* player, float delta_seconds, const Apply::ColdSignInput& in,
            const Apply::VisualParams& params, std::span<const Mapper::NearbyHeat> nearby_heat)
        {
            auto& s = S();
            const auto fire = Mapper::FindHandWarmingFire(nearby_heat, s.warming_hands ? s.warming_hands->ref : 0);
            const float dt = delta_seconds > 0.0f ? delta_seconds : 0.0f;
            s.since_combat = in.in_combat ? 0.0f : (std::min)(s.since_combat + dt, 1.0e9f);
            Apply::ColdSignInput full = in;
            full.near_heat = Mapper::HandWarmingInReach(fire);
            full.since_combat_seconds = s.since_combat;
            const auto arms_reason = Apply::ColdSignWanted(full, params);
            const bool arms_due = s.cold_sign.Advance(Apply::ColdSignFires(arms_reason), dt, params.sinal_frio_intervalo_segundos);
            const auto hands_reason = Apply::WarmHandsWanted(full, params);
            const bool heat_takes_priority = s.heat_idle_stage && params.sinal_calor_ligado && HeatIdle::BootEnabled();
            if (s.warming_hands) {
                if (fire) {
                    s.warming_hands = fire;
                }
                if (full.stage == Engine::Thermal::Stage::Desmaio || Rescue::Active()) {
                    StopWarmingHands(player, "rescue");
                } else if (!params.sinal_frio_ligado || !full.near_heat) {
                    StopWarmingHands(player, !full.near_heat ? "heat_lost" : "off");
                } else if (in.in_combat || EnemyNear(player, params.sinal_frio_perigo_metros)) {
                    StopWarmingHands(player, in.in_combat ? "combat" : "danger");
                }
                return;
            }
            if (heat_takes_priority || HeatIdle::Active()) {
                return;
            }
            const bool fire_idle = Apply::ColdSignAtFire(full, hands_reason);
            if (!fire_idle && !arms_due) {
                if (hands_reason == Apply::ColdSignReason::Combat || hands_reason == Apply::ColdSignReason::Danger) {
                    LogColdSign(s.cold_idle_fire.form, false, Apply::ToString(hands_reason), hands_reason, in, fire);
                } else if (full.near_heat && params.sinal_frio_ligado && full.stage >= Engine::Thermal::Stage::Quente &&
                    full.stage < Engine::Thermal::Stage::Desmaio) {
                    LogColdSign(s.cold_idle_fire.form, false, "hot_stage", Apply::ColdSignReason::Fire, in, fire);
                } else if (!Apply::ColdSignFires(arms_reason)) {
                    s.cold_sign_last_skip = nullptr;
                }
                return;
            }
            const auto reason = fire_idle ? hands_reason : arms_reason;
            auto* idle = fire_idle ? s.cold_idle_fire.Get(params.sinal_frio_idle_fogo, "sinal_frio_idle_fogo")
                                  : s.cold_idle.Get(params.sinal_frio_idle, "sinal_frio_idle");
            const char* skip = fire_idle && player->IsInMidair() ? "airborne"
                : idle ? IdleBlocker(player, true, fire_idle ? nullptr : &s.quiet, fire_idle ? nullptr : &params)
                                    : "noform";
            if (!skip && fire_idle) {
                if (s.quiet.Calm() < params.sinal_frio_carencia_segundos) {
                    skip = "grace";
                } else if (!s.hand_rest.Due(s.quiet.Still(), params)) {
                    skip = s.hand_rest.Used() ? "pause_used" : "hands_settling";
                }
            }
            if (!skip && EnemyNear(player, params.sinal_frio_perigo_metros)) {
                LogColdSign(idle, false, "danger", Apply::ColdSignReason::Danger, in, fire);
                return;
            }
            if (skip) {
                LogColdSign(idle, false, skip, reason, in, fire);
                return;
            }
            RE::AIProcess* process = player->GetActorRuntimeData().currentProcess;
            // A hands request consumes this pause even if the graph refuses it.
            // The arms retain their own retry and cadence.
            if (fire_idle) {
                s.hand_rest.Attempted();
            }
            const bool ok = process->PlayIdle(player, idle, nullptr);
            if (ok) {
                if (!fire_idle) {
                    s.cold_sign.Played();
                    s.gesture.Started();
                }
                if (fire_idle) {
                    s.gesture.Clear();
                    s.warming_hands = fire;
                    s.warm_hands_idle_seen = CurrentIdle(player) == idle;
                }
            }
            LogColdSign(idle, ok, ok ? nullptr : kRefused, reason, in, fire);
        }

        // D227: the animation event that ends an idle and hands the body back
        // to the default state - the one scripts send to break an idle.
        constexpr const char* kColdSignBreakEvent = "IdleForceDefaultState";

        struct WarmHandsActivateHook
        {
            static bool CanProcess(RE::ActivateHandler* handler, RE::InputEvent* event)
            {
                const auto* button = event ? event->AsButtonEvent() : nullptr;
                const auto* events = RE::UserEvents::GetSingleton();
                if (button && events && button->GetUserEvent() == events->activate) {
                    auto& s = S();
                    const bool stopped = button->IsDown() &&
                        (Camp::QueueBedRestMenu() || StopWarmingHands(RE::PlayerCharacter::GetSingleton(), "activate"));
                    const auto device = static_cast<std::uint32_t>(button->GetDevice());
                    if (s.activate_press.Consume(device, button->GetIDCode(), button->IsDown(), button->IsPressed(), stopped)) {
                        return false;
                    }
                    const bool accepted = original(handler, event);
                    if (button->IsDown() && SpectralInputAvailable()) {
                        const auto ray = accepted ? CrosshairRay() : std::nullopt;
                        if (ray && Camp::QueueSpectralBedActivation(RE::PlayerCharacter::GetSingleton(), *ray)) {
                            s.activate_press.Consume(device, button->GetIDCode(), true, true, true);
                            return false;
                        }
                        if (!ray) {
                            spdlog::info("MAGIC spectral bed press verdict={}", accepted ? "camera_unavailable" : "engine_refused");
                        }
                    }
                    return accepted;
                }
                return original(handler, event);
            }

            static inline REL::Relocation<decltype(CanProcess)> original;
        };

        // D227: a menu that covers the world while the game keeps running
        // (the pausing ones stop the frames, and the gap counts already).
        // D291: the ethereal mug prop (meshes\\longwinter\\etherealmug).
        constexpr const char* kMugModel = "longwinter\\etherealmug\\lw_ethereal_mug_prop.nif";

        void MugBack(const char* why)
        {
            auto& s = S();
            if (!s.mug_in) {
                return;
            }
            s.mug_in = false;
            if (RE::TESObjectANIO* object = s.drink_object.form) {
                object->SetModel(s.drink_object_model.c_str());
                spdlog::info("VISUAL mug back object={:08X} model={} why={}", IdOf(object), s.drink_object_model, why);
            }
        }

        void StartDrinkIdle(RE::PlayerCharacter* player, RE::AIProcess* process, RE::TESIdleForm* idle);

        void PlayDrink()
        {
            auto& s = S();
            const auto& params = Config::Get().Visual();
            if (!params.beber_ligado) {
                spdlog::info("VISUAL drink idle=0 ok=0 skip=off");
                return;
            }
            auto* player = RE::PlayerCharacter::GetSingleton();
            RE::TESIdleForm* idle = s.drink.Get(params.beber_idle, "beber_idle");
            const char* skip = nullptr;
            RE::AIProcess* process = player ? player->GetActorRuntimeData().currentProcess : nullptr;
            const RE::ActorState* state = player ? player->AsActorState() : nullptr;
            if (!player || !process || !state) {
                skip = "noactor";
            } else if (!idle) {
                skip = "noform";
            } else if (player->IsDead()) {
                skip = "dead";
            } else if (player->IsOnMount()) {
                skip = "mounted";
            } else if (state->IsSwimming()) {
                skip = "swimming";
            } else if (state->IsSitting()) {
                skip = "sitting";
            } else if (player->IsInKillMove()) {
                skip = "killmove";
            }
            if (skip) {
                spdlog::info("VISUAL drink idle={:08X} ok=0 skip={}", IdOf(idle), skip);
                return;
            }
            // D311: hands out (a weapon, or the spell just cast) go down first.
            const bool hands_out = state->GetWeaponState() != RE::WEAPON_STATE::kSheathed;
            const Apply::DrinkPlan plan = Apply::PlanDrink(hands_out, player->IsInCombat());
            if (plan == Apply::DrinkPlan::Skip) {
                spdlog::info("VISUAL drink idle={:08X} ok=0 skip={}", IdOf(idle), Apply::ToString(plan));
                return;
            }
            if (plan == Apply::DrinkPlan::SheatheFirst) {
                player->DrawWeaponMagicHands(false);
                s.drink_step = 1;
                s.drink_clock = 0.0f;
                spdlog::info("VISUAL drink sheathe state={} wait={:.1f}", static_cast<int>(state->GetWeaponState()),
                    params.beber_guardar_segundos);
                return;
            }
            StartDrinkIdle(player, process, idle);
        }

        void StartDrinkIdle(RE::PlayerCharacter* player, RE::AIProcess* process, RE::TESIdleForm* idle)
        {
            auto& s = S();
            const auto& params = Config::Get().Visual();
            // D291: the mug stands in for the bottle of the animation object.
            if (params.beber_caneca) {
                if (RE::TESObjectANIO* object = s.drink_object.Get(params.beber_objeto, "beber_objeto")) {
                    if (!s.mug_in) {
                        const char* model = object->GetModel();
                        s.drink_object_model = model ? model : "";
                        object->SetModel(kMugModel);
                        s.mug_in = true;
                    }
                    s.mug_until = s.clock + (std::max)(0.0f, params.beber_caneca_segundos);
                    spdlog::info("VISUAL mug object={:08X} model={} back_to={} for={:.1f}", IdOf(object), kMugModel,
                        s.drink_object_model, params.beber_caneca_segundos);
                }
            }
            // PlayIdle returning true means the request was taken, not that
            // the animation showed - that is for the eye.
            if (s.drink_step != 2) {
                DrinkProbe(player, true); // D345
            }
            const bool ok = process->PlayIdle(player, idle, nullptr);
            s.drink_step = ok ? 2 : 0;
            if (!ok) {
                DrinkProbe(player, false);
            }
            s.drink_clock = 0.0f;
            spdlog::info("VISUAL drink idle={:08X} ok={:d} skip=- stop_after={:.2f}", IdOf(idle), ok, params.beber_idle_segundos);
        }

        // D311: per frame - the hands going down, then the idle let go.
        void DrinkFrame(RE::PlayerCharacter* player, float dt)
        {
            auto& s = S();
            if (s.drink_step == 0) {
                return;
            }
            const auto& params = Config::Get().Visual();
            s.drink_clock += dt > 0.0f ? dt : 0.0f;
            if (s.drink_step == 1) {
                const RE::ActorState* state = player->AsActorState();
                RE::AIProcess* process = player->GetActorRuntimeData().currentProcess;
                RE::TESIdleForm* idle = s.drink.Get(params.beber_idle, "beber_idle");
                if (state && process && idle && state->GetWeaponState() == RE::WEAPON_STATE::kSheathed) {
                    spdlog::info("VISUAL drink sheathed after={:.2f}", s.drink_clock);
                    StartDrinkIdle(player, process, idle);
                } else if (s.drink_clock > (std::max)(0.0f, params.beber_guardar_segundos)) {
                    s.drink_step = 0;
                    spdlog::info("VISUAL drink idle={:08X} ok=0 skip=sheathe_timeout state={}", IdOf(idle),
                        state ? static_cast<int>(state->GetWeaponState()) : -1);
                }
                return;
            }
            if (s.drink_clock >= (std::max)(0.0f, params.beber_idle_segundos)) {
                s.drink_step = 0;
                const bool ok = player->NotifyAnimationGraph("IdleStop");
                spdlog::info("VISUAL drink stop event=IdleStop ok={:d} after={:.2f}", ok, s.drink_clock);
                DrinkProbe(player, false); // D345
            }
        }
    }

    void OnTick(RE::PlayerCharacter* player, const Engine::Thermal::ThermalOutput& output, float delta_seconds,
        const Apply::ColdSignInput& cold, std::span<const Mapper::NearbyHeat> nearby_heat)
    {
        auto& s = S();
        const auto& params = Config::Get().Visual();
        using Engine::Thermal::Stage;
        s.heat_idle_stage = output.stage >= Stage::Quente && output.stage < Stage::Desmaio;
        if (!s.heat_idle_stage || (!params.sinal_calor_ligado && !params.sinal_calor_movimento_ligado)) {
            StopHeatIdle("temperature or setting");
        }
        s.clock += delta_seconds > 0.0f ? delta_seconds : 0.0f;
        if (s.mug_in && s.clock >= s.mug_until) {
            MugBack("time");
        }
        if (output.stage_changed) {
            Message(output, params);
        }
        Tint(output, params);
        if (player) {
            Shake(player, output, delta_seconds, params);
            ColdSign(player, delta_seconds, cold, params, nearby_heat);
        }
    }

    bool WorldMenuOpen()
    {
        static constexpr std::string_view kMenus[] = { "Dialogue Menu", "Crafting Menu", "BarterMenu", "ContainerMenu",
            "GiftMenu", "Lockpicking Menu", "Book Menu", "Training Menu", "Sleep/Wait Menu", "Loading Menu", "Fader Menu",
            "MapMenu", "InventoryMenu", "MagicMenu", "Journal Menu", "TweenMenu", "StatsMenu", "RaceSex Menu" };
        auto* ui = RE::UI::GetSingleton();
        if (!ui) {
            return false;
        }
        for (const auto name : kMenus) {
            if (ui->IsMenuOpen(name)) {
                return true;
            }
        }
        return false;
    }


    void OnFrame(RE::PlayerCharacter* player)
    {
        auto& s = S();
        if (!player) {
            return;
        }
        const auto& params = Config::Get().Visual();
        const auto now = std::chrono::steady_clock::now();
        const float dt = s.has_frame ? std::chrono::duration<float>(now - s.last_frame).count() : 0.0f;
        const bool first_frame = !s.has_frame;
        s.last_frame = now;
        s.has_frame = true;
        RE::TESObjectCELL* cell = player->GetParentCell();
        const auto position = player->GetPosition();
        const auto displacement = position - s.frame_position;
        const bool cell_changed = cell != s.frame_cell;
        const bool teleported = !first_frame && position.GetDistance(s.frame_position) > 6.0f * Mapper::kUnitsPerMeter;
        const bool menu_open = WorldMenuOpen();
        const bool interrupted = first_frame || cell_changed || teleported || menu_open;
        s.frame_cell = cell;
        s.frame_position = position;
        const RE::PlayerControls* controls = RE::PlayerControls::GetSingleton();
        const bool wants_move = controls && Apply::MoveIntent(controls->data.moveInputVec.x, controls->data.moveInputVec.y);
        const bool moving = player->IsMoving() || wants_move || (controls && controls->data.autoMove);
        s.quiet.Frame(dt, moving, interrupted);
        const bool moved = !first_frame && moving && std::hypot(displacement.x, displacement.y) > 0.1f;
        s.hand_rest.Observe(moved, cell_changed || teleported);
        DrinkFrame(player, dt);

        // D227: a step breaks the gesture - the idle lets go and the player walks.
        const auto* actor_state = player->AsActorState();
        const unsigned heat_input = s.heat_idle_input.exchange(0, std::memory_order_relaxed);
        const bool idle_enabled = HeatIdle::BootEnabled(false) && params.sinal_calor_ligado;
        const bool wipe_enabled = HeatIdle::BootEnabled(true) && params.sinal_calor_movimento_ligado;
        if (s.heat_idle_stage && (idle_enabled || wipe_enabled)) {
            using Mode = Apply::HeatGestureMode;
            const auto* camera = RE::PlayerCamera::GetSingleton();
            const bool active = HeatIdle::Active();
            if (!interrupted && dt <= 0.75f) {
                s.heat_cadence.Advance(dt);
            }
            const Apply::HeatGestureLocomotion locomotion{
                .stationary_enabled = idle_enabled,
                .moving_enabled = wipe_enabled,
                .moving = moving,
                .walking_or_running = actor_state && (actor_state->IsWalking() || actor_state->IsRunning()),
                .sprinting = actor_state && actor_state->IsSprinting(),
                .displaced = std::hypot(displacement.x, displacement.y) > 6.0f * dt,
                .input = heat_input != 0
            };
            if ((heat_input & kHeatActionInput) || interrupted || dt > 0.75f ||
                !camera || !camera->IsInThirdPerson() || !actor_state || player->IsInCombat() ||
                player->IsInMidair() || player->IsAttacking() || player->IsBlocking() || player->IsInRagdollState() ||
                actor_state->IsStaggered() || actor_state->IsBleedingOut() ||
                actor_state->GetWeaponState() != RE::WEAPON_STATE::kSheathed ||
                s.drink_step != 0 || s.warming_hands || s.gesture.Armed() || IdleBlocker(player, true, nullptr, nullptr, true)) {
                StopHeatIdle(heat_input ? "player input" : "player state");
            } else if (active) {
                const auto mode = HeatIdle::Moving() ? Mode::Moving : Mode::Stationary;
                if (!Apply::HeatGestureContinues(mode, locomotion)) {
                    StopHeatIdle(locomotion.sprinting ? "sprint" : "locomotion changed or setting");
                } else if (!HeatIdle::Matches(player)) {
                    StopHeatIdle("graph changed");
                } else {
                    HeatIdle::Advance(dt);
                }
            } else {
                const auto mode = Apply::HeatGestureCandidate(locomotion);
                const float interval = params.sinal_calor_intervalo_segundos;
                if (s.heat_cadence.Ready(mode, dt, interval)) {
                    const bool accepted = HeatIdle::Begin(player, mode == Mode::Moving);
                    s.heat_cadence.Attempted(accepted);
                    spdlog::info("VISUAL heat cadence mode={} accepted={:d} next_in_s={:.1f}",
                        mode == Mode::Moving ? "locomotion" : "stationary", accepted,
                        accepted ? interval : Apply::HeatGestureCadence::kRetrySeconds);
                }
            }
        } else {
            s.heat_cadence.InterruptEligibility();
            if (HeatIdle::Active()) {
                StopHeatIdle("temperature or setting");
            }
        }
        const bool leave_gesture = wants_move || interrupted || player->IsInCombat() ||
            (actor_state && (actor_state->IsSwimming() || actor_state->IsWeaponDrawn()));
        if (s.warming_hands) {
            const auto* current = CurrentIdle(player);
            s.warm_hands_idle_seen |= current && current == s.cold_idle_fire.form;
            const bool superseded = s.warm_hands_idle_seen && current && current != s.cold_idle_fire.form;
            const char* stop = Apply::WarmHandsFrameStop({ cell_changed, teleported, menu_open,
                first_frame || dt > Apply::kColdSignFrameGapSeconds, moving, player->IsInMidair(), player->IsInCombat(), superseded });
            if (!stop) {
                stop = IdleBlocker(player, true);
            }
            if (stop) {
                StopWarmingHands(player, stop);
            } else {
                UpdateWarmHandsPrompt(player);
            }
        } else if (s.gesture.Frame(dt, leave_gesture, params.sinal_frio_gesto_segundos)) {
            if (player->IsMoving()) {
                spdlog::info("VISUAL coldsign step released=1 event=- (already walking)");
            } else {
                const bool ok = player->NotifyAnimationGraph(kColdSignBreakEvent);
                spdlog::info("VISUAL coldsign step released=0 event={} ok={:d}", kColdSignBreakEvent, ok);
            }
        }
        UpdateSpectralPrompt(player, now, interrupted);
    }

    void InstallWarmHandsControl()
    {
        REL::Relocation<std::uintptr_t> vtable{ RE::VTABLE_ActivateHandler[0] };
        WarmHandsActivateHook::original = vtable.write_vfunc(0x01, WarmHandsActivateHook::CanProcess);
        spdlog::info("VISUAL warm hands ActivateHandler registered");
    }

    bool StopWarmingHands(RE::PlayerCharacter* player, const char* reason)
    {
        auto& s = S();
        if (!s.warming_hands) {
            return false;
        }
        const auto fire = *s.warming_hands;
        s.warming_hands.reset();
        s.warm_hands_idle_seen = false;
        Hud::UpdateContextPrompt(false);
        if (player) {
            auto* process = player->GetActorRuntimeData().currentProcess;
            const auto* current = CurrentIdle(player);
            if (current && current != s.cold_idle_fire.form) {
                spdlog::info("VISUAL warm hands stop reason={} fire={:08X} superseded_idle={:08X}", reason, fire.ref, current->GetFormID());
                return false;
            }
            const Apply::FormRef stop_ref{ "Skyrim.esm", 0x10D9EE };
            auto* stop = s.cold_idle_stop.Get(stop_ref, "warm_hands_stop");
            const bool idle = process && stop && process->PlayIdle(player, stop, nullptr);
            if (!idle && process && current == s.cold_idle_fire.form) {
                process->StopCurrentIdle(player, true);
            }
            const bool event = !idle && player->NotifyAnimationGraph("IdleStop");
            const bool fallback = !idle && !event && player->NotifyAnimationGraph(kColdSignBreakEvent);
            spdlog::info("VISUAL warm hands stop reason={} fire={:08X} fire_real_m={:.2f} idle={:d} event={:d} fallback={:d}",
                reason, fire.ref, fire.real_distance_units / Mapper::kUnitsPerMeter, idle, event, fallback);
            return current != nullptr || idle || event || fallback;
        }
        return false;
    }

    void OnFaint()
    {
        StopWarmingHands(RE::PlayerCharacter::GetSingleton(), "rescue");
        StopHeatIdle("faint");
        auto& s = S();
        const auto& params = Config::Get().Visual();
        if (!params.desmaio_fade) {
            spdlog::info("VISUAL fade imod=0 ok=0 skip=off");
            return;
        }
        RE::TESImageSpaceModifier* imod = s.fade.Get(params.desmaio_imod, "desmaio_imod");
        if (!imod) {
            spdlog::info("VISUAL fade imod=0 ok=0 skip=noform");
            return;
        }
        const bool ok = RE::ImageSpaceModifierInstanceForm::Trigger(imod, 1.0f, nullptr) != nullptr;
        spdlog::info("VISUAL fade imod={:08X} ok={:d} skip=-", IdOf(imod), ok);
    }

    void QueueDrink()
    {
        if (const auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([]() { PlayDrink(); });
        }
    }

    void Reset(const char* reason)
    {
        auto& s = S();
        StopHeatIdle(reason);
        s.heat_idle_stage = false;
        s.heat_cadence = {};
        s.heat_idle_input.store(0, std::memory_order_relaxed);
        StopWarmingHands(RE::PlayerCharacter::GetSingleton(), reason);
        s.activate_press.Clear();
        s.spectral_prompt = false;
        s.next_spectral_prompt = {};
        Hud::UpdateContextPrompt(false);
        MugBack(reason);
        s.drink_step = 0;
        DrinkProbe(RE::PlayerCharacter::GetSingleton(), false); // D345
        StopTint(reason);
        s.clock = 0.0;
        s.gate.Clear();
        s.shake.Clear();
        s.cold_sign.Clear();
        s.hand_rest.Observe(false, true);
        s.cold_sign_last_skip = nullptr;
        s.cold_sign_last_fire = 0;
        s.since_combat = 1.0e9f;
        s.quiet.Interrupt();
        s.gesture.Clear();
        s.has_frame = false;
        s.frame_cell = nullptr;
    }

    void OnHeatIdleInput(const RE::BSFixedString& event)
    {
        if (!HeatIdle::BootEnabled()) {
            return;
        }
        const auto* events = RE::UserEvents::GetSingleton();
        if (!events) {
            return;
        }
        if (event == events->forward || event == events->back || event == events->strafeLeft ||
            event == events->strafeRight || event == events->autoMove) {
            if (!HeatIdle::Moving()) {
                HeatIdle::InterruptForInput();
            }
            S().heat_idle_input.fetch_or(kHeatMovementInput, std::memory_order_relaxed);
        } else if (event == events->jump || event == events->leftAttack || event == events->rightAttack || event == events->dualAttack ||
            event == events->readyWeapon || event == events->shout || event == events->activate ||
            event == events->sprint || event == events->sneak || event == events->togglePOV) {
            HeatIdle::InterruptForInput();
            S().heat_idle_input.fetch_or(kHeatActionInput, std::memory_order_relaxed);
        }
    }

    void StopHeatIdle(const char* reason)
    {
        S().heat_cadence.InterruptEligibility();
        HeatIdle::Stop(reason);
    }
}
