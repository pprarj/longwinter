#include "Runtime/Rest.h"
#include "Runtime/Camp.h"

#include <algorithm>
#include <atomic>
#include <cmath>

namespace Longwinter::Runtime::Rest
{
    namespace
    {
#include "Mapper/CampPluginIds.inc"

        struct Forms
        {
            bool ready = false;
            RE::SpellItem* spell = nullptr;
            RE::EffectSetting* effect = nullptr;
            std::atomic<bool> pending_sleep = false;
            // So o SONO entrega o teto; a espera dispara o mesmo
            // TESSleepStopEvent. -1 = nenhum inicio visto, 0 = espera, 1 = sono.
            std::atomic<int> started_kind = -1;
            std::atomic<RE::FormID> started_bed = 0;
            std::atomic<RE::FormID> rested_bed = 0;
        };

        Forms& F()
        {
            static Forms forms;
            return forms;
        }

        // A instancia viva do NOSSO efeito, pela magia que a criou. A lista e
        // do jogo e nao se guarda entre tiques (no VR e snapshot).
        RE::ActiveEffect* FindEffect(RE::PlayerCharacter* player)
        {
            RE::MagicTarget* target = player->AsMagicTarget();
            if (!target) {
                return nullptr;
            }
            RE::BSSimpleList<RE::ActiveEffect*>* list = target->GetActiveEffectList();
            if (!list) {
                return nullptr;
            }
            for (RE::ActiveEffect* effect : *list) {
                if (!effect || effect->spell != F().spell) {
                    continue;
                }
                if (effect->flags.any(RE::ActiveEffect::Flag::kDispelled)) {
                    continue;
                }
                return effect;
            }
            return nullptr;
        }

        // Conjura com a duracao ja escrita na forma: a instancia nasce com ela,
        // e nao com o piso de 1 s do record. So a nossa magia usa a forma.
        bool Cast(RE::PlayerCharacter* player, float seconds)
        {
            auto& forms = F();
            if (forms.spell->effects.empty() || !forms.spell->effects[0]) {
                return false;
            }
            RE::MagicCaster* caster = player->GetMagicCaster(RE::MagicSystem::CastingSource::kInstant);
            if (!caster) {
                return false;
            }
            const float rounded = std::ceil(seconds);
            forms.spell->effects[0]->effectItem.duration = static_cast<std::uint32_t>((std::max)(1.0f, rounded));
            caster->CastSpellImmediate(forms.spell, false, player, 1.0f, false, 0.0f, player);
            return true;
        }

        // Os sinais que o header oferece para separar sono de espera
        // (Dev\Referencia\commonlib-assinaturas-fase-3b.md). Todos vao ao log
        // no inicio e no fim: o que decide esta em SleepKind, e o log mostra se
        // outro sinal discordou.
        struct SleepSignals
        {
            bool menu_open = false;
            bool menu_sleeping = false;
            bool flag_sleeping = false;
            int sit_state = -1;
            int hours = -1;
        };

        SleepSignals ReadSleepSignals()
        {
            SleepSignals out;
            if (RE::UI* ui = RE::UI::GetSingleton()) {
                if (RE::GPtr<RE::SleepWaitMenu> menu = ui->GetMenu<RE::SleepWaitMenu>()) {
                    out.menu_open = true;
                    out.menu_sleeping = menu->GetRuntimeData().isSleeping;
                }
            }
            if (RE::PlayerCharacter* player = RE::PlayerCharacter::GetSingleton()) {
                out.flag_sleeping = player->GetPlayerFlags().sleeping;
                // D203: ActorState through its run-time base, not the implicit this.
                const RE::ActorState* state = player->AsActorState();
                out.sit_state = state ? static_cast<int>(state->GetSitSleepState()) : -1;
                out.hours = player->GetInfoRuntimeData().hoursToSleep;
            }
            return out;
        }

        // Com o menu aberto, o proprio menu diz o modo; sem ele (caminho que
        // nao passa pelo menu), a flag do jogador.
        int SleepKind(const SleepSignals& a_signals)
        {
            if (a_signals.menu_open) {
                return a_signals.menu_sleeping ? 1 : 0;
            }
            return a_signals.flag_sleeping ? 1 : 0;
        }

        void LogSleepSignals(const char* a_when, const SleepSignals& a_signals, int a_kind)
        {
            spdlog::info("REST sleep {} kind={} menu_open={:d} menu_sleeping={:d} flag_sleeping={:d} sit_state={} hours={}", a_when,
                a_kind == 1 ? "sleep" : (a_kind == 0 ? "wait" : "unknown"), a_signals.menu_open, a_signals.menu_sleeping,
                a_signals.flag_sleeping, a_signals.sit_state, a_signals.hours);
        }

        class SleepStartSink final : public RE::BSTEventSink<RE::TESSleepStartEvent>
        {
        public:
            static SleepStartSink* GetSingleton()
            {
                static SleepStartSink sink;
                return &sink;
            }

            // O corpo do evento nao existe no header; so o momento importa.
            RE::BSEventNotifyControl ProcessEvent(const RE::TESSleepStartEvent*, RE::BSTEventSource<RE::TESSleepStartEvent>*) override
            {
                const SleepSignals signals = ReadSleepSignals();
                const int kind = SleepKind(signals);
                const auto* player = RE::PlayerCharacter::GetSingleton();
                const auto bed = kind == 1 && player ? player->GetOccupiedFurniture().get() : RE::NiPointer<RE::TESObjectREFR>{};
                F().started_bed = bed ? bed->GetFormID() : 0;
                F().started_kind = kind;
                if (signals.hours == 0 && kind == 1) {
                    spdlog::warn("REST hoursToSleep=0 at sleep start - engine may clear it after menu close");
                }
                LogSleepSignals("start", signals, kind);
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        class SleepStopSink final : public RE::BSTEventSink<RE::TESSleepStopEvent>
        {
        public:
            static SleepStopSink* GetSingleton()
            {
                static SleepStopSink sink;
                return &sink;
            }

            RE::BSEventNotifyControl ProcessEvent(const RE::TESSleepStopEvent* a_event, RE::BSTEventSource<RE::TESSleepStopEvent>*) override
            {
                if (a_event) {
                    // O tique seguinte aplica: la ele ja sabe se o jogador esta
                    // no acampamento (a leitura e a do fim do sono).
                    // O modo sai do INICIO, e o fim o consome: uma espera sem
                    // inicio visto nao herda o sono anterior. O sono dispara o
                    // fim duas vezes; o segundo cai nos sinais do fim, e so
                    // pode armar, nunca desarmar.
                    const SleepSignals signals = ReadSleepSignals();
                    const int started = F().started_kind.exchange(-1);
                    const auto bed = F().started_bed.exchange(0);
                    const int kind = started >= 0 ? started : SleepKind(signals);
                    if (kind == 1) {
                        if (started == 1 && bed && !a_event->interrupted) {
                            F().rested_bed = bed;
                        }
                        F().pending_sleep = true;
                    }
                    spdlog::info("REST sleep stop interrupted={:d}", a_event->interrupted);
                    LogSleepSignals("stop", signals, kind);
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void Initialize()
    {
        auto& forms = F();
        forms.ready = false;
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler) {
            spdlog::error("Rest: TESDataHandler unavailable - rest disabled.");
            return;
        }
        forms.spell = handler->LookupForm<RE::SpellItem>(LW_REST_SPELL, LW_CORE_PLUGIN_NAME);
        forms.effect = handler->LookupForm<RE::EffectSetting>(LW_REST_EFFECT, LW_CORE_PLUGIN_NAME);
        forms.ready = forms.spell && forms.effect;
        spdlog::info("Rest: spell={:08X} effect={:08X} - {}.", forms.spell ? forms.spell->GetFormID() : 0,
            forms.effect ? forms.effect->GetFormID() : 0, forms.ready ? "ready" : "DISABLED");

        if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
            events->AddEventSink<RE::TESSleepStartEvent>(SleepStartSink::GetSingleton());
            events->AddEventSink<RE::TESSleepStopEvent>(SleepStopSink::GetSingleton());
            spdlog::info("Rest: TESSleepStartEvent and TESSleepStopEvent sinks registered.");
        }
    }

    void Reset()
    {
        F().pending_sleep = false;
        F().started_kind = -1;
        F().started_bed = 0;
        F().rested_bed = 0;
    }

    Result Update(RE::PlayerCharacter* player, const Mapper::Harvest& harvest, float dt, const Mapper::MapperParams& params)
    {
        Result result;
        auto& forms = F();
        if (!forms.ready || !player) {
            return result;
        }

        if (const RE::Calendar* calendar = RE::Calendar::GetSingleton()) {
            result.timescale = calendar->GetTimescale();
        }
        const float camp_radius = params.acampamento_raio_metros * Mapper::kUnitsPerMeter;
        const bool campfire = harvest.campfire_distance_units >= 0.0f && harvest.campfire_distance_units <= camp_radius;
        result.camp = Mapper::ResolveCampComfort(harvest.camp_pieces, harvest.conjured, campfire, params);
        result.cap = Mapper::RestCapSeconds(result.camp.comfort, params, result.timescale);

        RE::ActiveEffect* effect = FindEffect(player);
        if (effect) {
            result.had_effect = true;
            result.elapsed = effect->elapsedSeconds;
            result.read = (std::max)(0.0f, effect->duration - effect->elapsedSeconds);
        }
        result.slept = forms.pending_sleep.exchange(false);
        const auto rested_bed = result.slept ? forms.rested_bed.exchange(0) : 0;
        const bool seasoned = result.slept && result.camp.physical_tent && harvest.perk.seasoned_rest > 0.0f &&
            result.cap > 0.0f && Camp::IsOwnPhysicalBed(rested_bed);
        if (seasoned) {
            result.cap = Mapper::RestCapSeconds(result.camp.comfort, params, result.timescale, harvest.perk.seasoned_rest);
        }

        float now = result.read;
        if (result.camp.in_camp) {
            // O jogo ja descontou o tique do efeito: `read + dt` e o valor antes
            // desse desconto, que e o que o StepRest espera (Mapper/Rest.h).
            float before = effect ? result.read + dt : 0.0f;
            if (result.slept) {
                before = Mapper::RestOnSleep(before, true, result.cap);
            }
            const float target = Mapper::StepRest(before, true, result.cap, dt, params);
            if (effect) {
                effect->duration = effect->elapsedSeconds + target;
                result.written = target;
                now = target;
            } else if (target > 0.0f) {
                result.cast = Cast(player, target);
                if (result.cast) {
                    result.written = target;
                    now = target;
                }
                spdlog::info("REST cast ok={:d} seconds={:.2f} comfort={:.1f} cap={:.2f}", result.cast, target,
                    result.camp.comfort, result.cap);
            }
        }
        if (result.slept) {
            spdlog::info("REST sleep applied in_camp={:d} read={:.2f} now={:.2f} cap={:.2f} seasoned={:d} bed={:08X}",
                result.camp.in_camp, result.read, now, result.cap, seasoned, rested_bed);
        }
        result.remaining = now;
        result.rested = Mapper::IsRested(now);
        return result;
    }
}
