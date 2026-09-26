#include "Runtime/Visual.h"

#include "Apply/Visual.h"
#include "Mapper/Dump.h"
#include "Runtime/Config.h"

namespace Longwinter::Runtime::Visual
{
    namespace
    {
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

            // The tint on the screen right now, as this module put it there.
            RE::TESImageSpaceModifier* tint = nullptr;
            Apply::ScreenTarget tint_target;

            Resolved<RE::TESImageSpaceModifier> cold;
            Resolved<RE::TESImageSpaceModifier> hot;
            Resolved<RE::TESImageSpaceModifier> fade;
            Resolved<RE::TESIdleForm> drink;
        };

        State& S()
        {
            static State state;
            return state;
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
            // PlayIdle returning true means the request was taken, not that
            // the animation showed - that is for the eye.
            const bool ok = process->PlayIdle(player, idle, nullptr);
            spdlog::info("VISUAL drink idle={:08X} ok={:d} skip=-", IdOf(idle), ok);
        }
    }

    void OnTick(RE::PlayerCharacter* player, const Engine::Thermal::ThermalOutput& output, float delta_seconds)
    {
        auto& s = S();
        const auto& params = Config::Get().Visual();
        s.clock += delta_seconds > 0.0f ? delta_seconds : 0.0f;
        if (output.stage_changed) {
            Message(output, params);
        }
        Tint(output, params);
        if (player) {
            Shake(player, output, delta_seconds, params);
        }
    }

    void OnFaint()
    {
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
        StopTint(reason);
        s.clock = 0.0;
        s.gate.Clear();
        s.shake.Clear();
    }
}
