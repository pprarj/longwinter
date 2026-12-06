#include "Runtime/Thermometer.h"
#include "Runtime/Shortcut.h"

#include "Apply/Thermometer.h"
#include "Mapper/CampPluginIds.inc"
#include "Mapper/Contract.h"
#include "Runtime/Camp.h"
#include "Runtime/Config.h"
#include "Runtime/Contract.h"

#include <mutex>
#include <string>
#include <utility>

namespace Longwinter::Runtime::Thermometer
{
    namespace
    {
        // THERM_POWER in Dev/Python/lw_plugin.py (generated since Fase 10F A).
        constexpr RE::FormID kThermPower = 0x885;

        struct State
        {
            RE::SpellItem* power = nullptr;
            bool power_given = false; // what EnsurePower last left on the player
            bool power_known = false; // false until the first EnsurePower after a load
            Apply::ThermometerClock clock;
            // Fase 13: the place trend, the cause lock and the last snapshot.
            Apply::PlaceTrendMeter trend;
            Apply::CauseGate causes;
            std::mutex snapshot_lock;
            ReadingSnapshot snapshot;
            bool key_sink = false;
        };

        State& S()
        {
            static State state;
            return state;
        }

        std::string PlayerLine(const Apply::ThermometerParams& params)
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            const Mapper::ContractReading reading =
                player ? Contract::Read(player->GetFormID()) : Mapper::kContractNeutral;
            return Apply::FormatThermometer(reading.temperature, static_cast<Engine::Thermal::Stage>(reading.stage),
                reading.sheltered, params.modo, params.mostrar_abrigo);
        }

        void QueueReading(const char* asked)
        {
            if (const auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask([asked]() { ShowReading(asked); });
            }
        }

        // Same shape as the camp powers' sink (Camp.cpp): filter the player
        // and the form, then leave the event dispatch through a task.
        class CastSink final : public RE::BSTEventSink<RE::TESSpellCastEvent>
        {
        public:
            static CastSink* GetSingleton()
            {
                static CastSink sink;
                return &sink;
            }

            RE::BSEventNotifyControl ProcessEvent(const RE::TESSpellCastEvent* a_event,
                RE::BSTEventSource<RE::TESSpellCastEvent>*) override
            {
                const auto* power = S().power;
                if (!a_event || !power || !a_event->object || a_event->spell != power->GetFormID()) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                if (a_event->object.get() != RE::PlayerCharacter::GetSingleton()) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                QueueReading("power");
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        // D251: the reading key. Same filter as the debug key in Tick.cpp
        // (keyboard, first press), and nothing with the game paused or the
        // console open - a key typed into a menu is not a request.
        class KeySink final : public RE::BSTEventSink<RE::InputEvent*>
        {
        public:
            static KeySink* GetSingleton()
            {
                static KeySink sink;
                return &sink;
            }

            RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event,
                RE::BSTEventSource<RE::InputEvent*>*) override
            {
                if (!a_event || !*a_event) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                const int key = Config::Get().Visual().leitura.tecla;
                if (key <= 0) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                for (auto* e = *a_event; e; e = e->next) {
                    if (e->eventType != RE::INPUT_EVENT_TYPE::kButton) {
                        continue;
                    }
                    auto* button = e->AsButtonEvent();
                    if (!button || button->device != RE::INPUT_DEVICE::kKeyboard || !button->IsDown()) {
                        continue;
                    }
                    if (!Shortcut::Match(key, static_cast<int>(button->GetIDCode()))) {
                        continue;
                    }
                    if (auto* ui = RE::UI::GetSingleton();
                        ui && (ui->GameIsPaused() || ui->IsMenuOpen(RE::Console::MENU_NAME))) {
                        continue;
                    }
                    QueueReading("key");
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        void EnsureKeySink()
        {
            auto& state = S();
            if (state.key_sink) {
                return;
            }
            if (auto* devices = RE::BSInputDeviceManager::GetSingleton()) {
                devices->AddEventSink(KeySink::GetSingleton());
                state.key_sink = true;
                spdlog::info("READ key sink registered key={}", Config::Get().Visual().leitura.tecla);
            }
        }
    }

    void Initialize()
    {
        auto& state = S();
        if (auto* handler = RE::TESDataHandler::GetSingleton()) {
            state.power = handler->LookupForm<RE::SpellItem>(kThermPower, LW_CORE_PLUGIN_NAME);
        }
        if (!state.power) {
            spdlog::warn("Thermometer: power {:03X} not found in {} - the reading power stays off.", kThermPower,
                LW_CORE_PLUGIN_NAME);
        } else if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
            events->AddEventSink<RE::TESSpellCastEvent>(CastSink::GetSingleton());
            spdlog::info("Thermometer: power resolved, TESSpellCastEvent sink registered.");
        }
        EnsureKeySink();
    }

    void EnsurePower(const char* reason)
    {
        auto& state = S();
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!state.power || !player) {
            return;
        }
        const bool want = Config::Get().Visual().termometro.ligado;
        const bool had = player->HasSpell(state.power);
        if (want && !had) {
            player->AddSpell(state.power);
        } else if (!want && had) {
            player->RemoveSpell(state.power);
        }
        state.power_given = want;
        state.power_known = true;
        if (want != had) {
            spdlog::info("Thermometer: power {} ({}).", want ? "given" : "taken", reason);
        }
    }

    void OnTick(float delta_seconds)
    {
        auto& state = S();
        EnsureKeySink();
        const auto& params = Config::Get().Visual().termometro;
        if (!state.power_known || params.ligado != state.power_given) {
            EnsurePower(state.power_known ? "ini changed" : "first tick");
        }
        if (!Apply::ThermometerTicks(params)) {
            return;
        }
        const std::string line = PlayerLine(params);
        if (state.clock.Step(params, delta_seconds, line)) {
            RE::SendHUDMessage::ShowHUDMessage(line.c_str());
        }
    }

    void Reset(const char*)
    {
        auto& state = S();
        state.clock.Clear();
        state.power_known = false;
        state.trend.Clear();
        state.causes.Clear();
        std::scoped_lock lock(state.snapshot_lock);
        state.snapshot = {};
    }

    Apply::PlaceTrend PushPlace(float place, float delta_seconds)
    {
        auto& state = S();
        const auto& params = Config::Get().Visual().leitura;
        state.trend.Push(place, delta_seconds, params.tendencia_segundos);
        return state.trend.Trend(params.tendencia_passo);
    }

    void Publish(const Apply::ReadingInput& input, std::vector<PieceInfo> pieces)
    {
        auto& state = S();
        const auto& visual = Config::Get().Visual();
        std::scoped_lock lock(state.snapshot_lock);
        state.snapshot.valid = true;
        state.snapshot.input = input;
        state.snapshot.params = visual.leitura;
        state.snapshot.thermometer = visual.termometro;
        state.snapshot.pieces = std::move(pieces);
    }

    ReadingSnapshot Snapshot()
    {
        auto& state = S();
        std::scoped_lock lock(state.snapshot_lock);
        return state.snapshot;
    }

    void ShowReading(const char* asked)
    {
        const ReadingSnapshot snap = Snapshot();
        if (!snap.valid) {
            spdlog::info("READ asked={} lines=0 reason=no_tick_yet", asked);
            return;
        }
        const auto lines = Apply::ReadingLines(snap.input, snap.params, snap.thermometer);
        const char* form = "notes";
        if (snap.params.forma == 0) {
            form = Camp::ShowInfoBox(Apply::ReadingBoxText(lines).c_str()) ? "box" : "notes_fallback";
        }
        if (std::string_view(form) != "box") {
            for (const auto& line : lines) {
                RE::SendHUDMessage::ShowHUDMessage(line.c_str());
            }
        }
        spdlog::info("READ asked={} form={} lines={} place={:.1f} trend={} body={:.2f} settled={:.2f} insulation={:.1f} "
                     "sealing={:.2f} wetness={:.3f} wet_net={:.5f} shelter={} fire={:.1f} text=\"{}\"",
            asked, form, lines.size(), snap.input.place, Apply::ToString(snap.input.trend), snap.input.body,
            snap.input.settled_body, snap.input.insulation, snap.input.sealing, snap.input.wetness, snap.input.wet_net,
            static_cast<int>(snap.input.shelter), snap.input.fire_heat, Apply::ReadingLogText(lines));
    }

    void StepCauses(const Apply::CauseFlags& flags, float delta_seconds, bool stage_spoke)
    {
        const auto& params = Config::Get().Visual().causas;
        for (const auto& event : S().causes.Step(flags, delta_seconds, params.intervalo_segundos, stage_spoke)) {
            const std::string text = Apply::CauseText(event.cause, params);
            if (event.shown) {
                RE::SendHUDMessage::ShowHUDMessage(text.c_str());
            }
            spdlog::info("CAUSE {} shown={:d} reason={} text=\"{}\"", Apply::CauseName(event.cause), event.shown,
                event.reason, text);
        }
    }

    bool PowerHeld()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* power = S().power;
        return player && power && player->HasSpell(power);
    }

    void ReadFromWheel()
    {
        QueueReading("wheel"); // D308: what the power does when cast
    }
}
