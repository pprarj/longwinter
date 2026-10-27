#include "Runtime/Thermometer.h"

#include "Apply/Thermometer.h"
#include "Mapper/CampPluginIds.inc"
#include "Mapper/Contract.h"
#include "Runtime/Config.h"
#include "Runtime/Contract.h"

#include <string>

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
                if (const auto* tasks = SKSE::GetTaskInterface()) {
                    tasks->AddTask([]() {
                        const auto& params = Config::Get().Visual().termometro;
                        if (!params.ligado) {
                            return;
                        }
                        const std::string line = PlayerLine(params);
                        RE::SendHUDMessage::ShowHUDMessage(line.c_str());
                        spdlog::info("Thermometer: cast, mode {}, line \"{}\".", params.modo, line);
                    });
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void Initialize()
    {
        auto& state = S();
        if (auto* handler = RE::TESDataHandler::GetSingleton()) {
            state.power = handler->LookupForm<RE::SpellItem>(kThermPower, LW_CORE_PLUGIN_NAME);
        }
        if (!state.power) {
            spdlog::warn("Thermometer: power {:03X} not found in {} - the thermometer stays off.", kThermPower,
                LW_CORE_PLUGIN_NAME);
            return;
        }
        if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
            events->AddEventSink<RE::TESSpellCastEvent>(CastSink::GetSingleton());
            spdlog::info("Thermometer: power resolved, TESSpellCastEvent sink registered.");
        }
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
    }
}
