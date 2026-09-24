#include "Runtime/Tick.h"

#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/Dump.h"
#include "Runtime/Camp.h"
#include "Runtime/Config.h"
#include "Runtime/Reader.h"

#include <chrono>
#include <cmath>

namespace Longwinter::Runtime::Tick
{
    namespace
    {
        struct State
        {
            bool armed = false;
            float accumulated = 0.0f;
            std::uint64_t ticks = 0;
            RE::FormID last_cell = 0;
            Mapper::ActorThermalState player;
            Mapper::CellTemperatureState cells;
            Engine::Thermal::Stage last_stage = Engine::Thermal::Stage::Morno;
            double cost_sum_us = 0.0;
            double cost_max_us = 0.0;
            std::uint32_t cost_samples = 0;
        };

        State& S()
        {
            static State state;
            return state;
        }

        void RunTick(RE::PlayerCharacter* player, float delta_seconds)
        {
            auto& state = S();
            auto& config = Config::Get();
            config.ReloadIfChanged();

            const auto& mapper = config.Mapper();
            const auto& thermal = config.Thermal();
            const auto& debug = config.Debug();

            // O canal do harness (D038): antes da colheita, para o tique que
            // segue ja ler a tenda que acabou de ser montada.
            Camp::PollDebugOrder(player, debug.acampamento);

            const auto begin = std::chrono::steady_clock::now();

            const Mapper::Harvest harvest = Reader::Get().Harvest(player, mapper);
            const Mapper::Assembled assembled = Mapper::Assemble(harvest, state.player, state.cells, delta_seconds, mapper, thermal);
            const Engine::Thermal::ThermalOutput output = Engine::Thermal::Tick(assembled.input, thermal);
            state.player = Mapper::Advance(assembled.input, output);

            const auto end = std::chrono::steady_clock::now();
            const double cost_us = std::chrono::duration<double, std::micro>(end - begin).count();
            ++state.ticks;

            // --- O instrumento da Etapa C ---
            if (debug.dump_tick) {
                const auto settled = Mapper::ProjectSettled(assembled.input, output, thermal);
                spdlog::info("{} tick_us={:.1f} assenta={:.2f} assenta_stage={}", Mapper::FormatTickDump(harvest, assembled, output), cost_us,
                    settled.body_temp, Mapper::ToString(settled.stage));
            }
            if (output.stage_changed) {
                spdlog::info("STAGE {} -> {} body_temp={:.2f}", Mapper::ToString(state.last_stage), Mapper::ToString(output.stage), output.body_temp);
            }
            state.last_stage = output.stage;

            if (harvest.cell.cell_id != state.last_cell) {
                spdlog::info("CELL {:08X} -> {:08X} interior={:d} source={} ambient={:.2f} wind={:.2f} region_share={:.3f} climate_share={:.3f}",
                    state.last_cell, harvest.cell.cell_id, harvest.cell.interior,
                    Mapper::ToString(assembled.cell.source), assembled.cell.ambient_temp, assembled.cell.wind_raw,
                    harvest.cell.has_region_weather ? harvest.cell.region_snow_share : -1.0f,
                    harvest.cell.has_climate_weather ? harvest.cell.climate_snow_share : -1.0f);
                state.last_cell = harvest.cell.cell_id;
                if (debug.scan_nearby) {
                    Reader::Get().LogNearby(player, mapper);
                }
            }

            // --- Custo (M6): o tempo do tique e numberHighActors ---
            state.cost_sum_us += cost_us;
            state.cost_max_us = (std::max)(state.cost_max_us, cost_us);
            ++state.cost_samples;
            if (debug.log_cost && debug.cost_every_ticks > 0 && state.cost_samples >= static_cast<std::uint32_t>(debug.cost_every_ticks)) {
                const auto* lists = RE::ProcessLists::GetSingleton();
                spdlog::info("COST ticks={} avg_us={:.1f} max_us={:.1f} high_actors={}",
                    state.cost_samples, state.cost_sum_us / state.cost_samples, state.cost_max_us,
                    lists ? lists->numberHighActors : -1);
                state.cost_sum_us = 0.0;
                state.cost_max_us = 0.0;
                state.cost_samples = 0;
            }
        }

        void OnPlayerUpdate(RE::PlayerCharacter* player, float frame_delta)
        {
            auto& state = S();
            if (!state.armed || !player) {
                return;
            }
            auto* ui = RE::UI::GetSingleton();
            if (ui && ui->GameIsPaused()) {
                return; // pausado nao conta tempo
            }
            if (!std::isfinite(frame_delta) || frame_delta <= 0.0f) {
                return;
            }
            if (!player->GetParentCell()) {
                return; // em carga
            }

            state.accumulated += frame_delta;
            const float tick_length = Config::Get().Mapper().tique_segundos;
            if (state.accumulated < (tick_length > 0.0f ? tick_length : 3.0f)) {
                return;
            }
            const float elapsed = state.accumulated;
            state.accumulated = 0.0f;
            RunTick(player, elapsed);
        }

        struct PlayerUpdateHook
        {
            static void thunk(RE::PlayerCharacter* a_this, float a_delta)
            {
                func(a_this, a_delta);
                OnPlayerUpdate(a_this, a_delta);
            }

            static inline REL::Relocation<decltype(thunk)> func;
        };
    }

    void Install()
    {
        // Actor::Update(float) - RE/A/Actor.h:388, slot 0xAD; PlayerCharacter
        // nao o redeclara (commonlib-scout, 2026-09-24).
        REL::Relocation<std::uintptr_t> vtable{ RE::VTABLE_PlayerCharacter[0] };
        PlayerUpdateHook::func = vtable.write_vfunc(0xAD, PlayerUpdateHook::thunk);
        spdlog::info("Tick: hooked PlayerCharacter::Update (vfunc 0xAD).");
    }

    void Reset(const char* reason)
    {
        auto& state = S();
        state.player = {};
        state.cells.Clear();
        state.accumulated = 0.0f;
        state.ticks = 0;
        state.last_cell = 0;
        state.last_stage = Engine::Thermal::Stage::Morno;
        state.cost_sum_us = 0.0;
        state.cost_max_us = 0.0;
        state.cost_samples = 0;
        Reader::Get().ClearCaches();
        Config::Get().ReloadIfChanged();
        state.armed = true;
        spdlog::info("Tick: state reset ({}), armed.", reason);
    }

    void Disarm()
    {
        S().armed = false;
    }

    Mapper::ActorThermalState PlayerState()
    {
        return S().player;
    }

    Mapper::CellTemperatureState CellsSnapshot()
    {
        return S().cells;
    }
}
