#include "Runtime/Tick.h"

#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/CellClimate.h"
#include "Mapper/Dump.h"
#include "Runtime/Camp.h"
#include "Runtime/Config.h"
#include "Runtime/Consequences.h"
#include "Runtime/Contract.h"
#include "Runtime/Hud.h"
#include "Runtime/Magic.h"
#include "Runtime/Npcs.h"
#include "Runtime/Reader.h"
#include "Runtime/Rescue.h"
#include "Runtime/Rest.h"
#include "Runtime/Thermometer.h"
#include "Runtime/Visual.h"

#include <chrono>
#include <cmath>

#define NOMINMAX
#include <Windows.h>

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
            // D160: the wetness level last told to the player; set silently
            // on the first tick after a load.
            Mapper::WetnessLevel wet_announced = Mapper::WetnessLevel::Seco;
            bool wet_announce_ready = false;
            double cost_sum_us = 0.0;
            double cost_max_us = 0.0;
            std::uint32_t cost_samples = 0;
        };

        State& S()
        {
            static State state;
            return state;
        }

        void TryRegisterInputSink();
        bool PollNPressed();

        // O menu de ferraria (forja, curtume, alquimia, encantamento) nao pausa
        // o jogo pelo header da CommonLib; o despejo diz se o tique rodou com
        // ele aberto.
        bool CraftingMenuOpen()
        {
            auto* ui = RE::UI::GetSingleton();
            return ui && ui->IsMenuOpen(RE::CraftingMenu::MENU_NAME);
        }

        // The relief the player cast since the last tick, in cast order, on the
        // carried state - the same entry the frostbite cure uses.
        void ApplyRelief(Mapper::ActorThermalState& carried, const Mapper::MapperParams& mapper)
        {
            for (const Mapper::MagicCatalogEntry* entry : Magic::TakeRelief()) {
                const float body_before = carried.body_temp;
                const float debt_before = carried.exposure_debt;
                const Mapper::Relief relief = entry->line == Mapper::MagicLine::Drink
                    ? Mapper::ColdDrink(carried.body_temp, carried.exposure_debt, mapper)
                    : Mapper::Soothe(carried.body_temp, carried.exposure_debt, entry->tier, mapper);
                carried.body_temp = relief.body_temp;
                carried.exposure_debt = relief.exposure_debt;
                spdlog::info("MAGIC relief spell={} line={} tier={} applied={:.2f} body_before={:.2f} body_after={:.2f} debt_before={:.2f} debt_after={:.2f}",
                    entry->editor_id, Mapper::ToString(entry->line), Mapper::ToString(entry->tier), relief.applied, body_before,
                    relief.body_temp, debt_before, relief.exposure_debt);
            }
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
            Rescue::PollDebugOrder(player, debug.desmaio, state.player.wetness);

            const auto begin = std::chrono::steady_clock::now();

            const Mapper::Harvest harvest = Reader::Get().Harvest(player, mapper);
            // Fase 5: the conjured shelters expire in GAME hours (D099), and
            // the instant spells move the carried state before anything
            // reads it - the rest and the debt below read the body of the
            // previous tick (D098).
            Camp::UpdateConjured();
            // D126: the stage the player was in BEFORE the relief - the core
            // below only sees the relieved body.
            // D158: the body and the wetness a rescue woke the player with,
            // before anything reads the carried state.
            Rescue::TakeWake(state.player);
            const Engine::Thermal::Stage stage_before_relief = Engine::Thermal::ClassifyStage(state.player.body_temp);
            ApplyRelief(state.player, mapper);
            // Descansado, o nucleo roda com dois termos mudados,
            // e so eles. O descanso le e escreve o efeito do jogo.
            const Rest::Result rest = Rest::Update(player, harvest, delta_seconds, mapper);
            const Engine::Thermal::ThermalParams rested_params =
                rest.rested ? Engine::Thermal::RestedParams(thermal, state.player.body_temp) : thermal;
            // A divida atrasa a volta ao conforto, POR CIMA do descanso.
            const Engine::Thermal::ThermalParams tick_params =
                Consequences::TickParams(rested_params, state.player.body_temp, state.player.exposure_debt);
            // A cura do congelamento entra pela ENTRADA do tique - o nucleo
            // nunca apaga o marcador sozinho.
            const Apply::FrostbiteCure cure = Consequences::TakeCure(rest.slept);
            if (cure != Apply::FrostbiteCure::Nenhuma) {
                const bool before = state.player.frostbite_marker;
                state.player.frostbite_marker = Apply::NextFrostbiteMarker(before, cure);
                static constexpr const char* kCureNames[] = { "Nenhuma", "Cama", "Templo", "Pocao" };
                spdlog::info("CURE applied cure={} marker_before={:d} marker_after={:d}", kCureNames[static_cast<int>(cure)], before,
                    state.player.frostbite_marker);
            }
            // Every actor this tick reads the cells through one window: a cell
            // moves once, however many actors stand in it.
            state.cells.BeginTick();
            const Mapper::Assembled assembled = Mapper::Assemble(harvest, state.player, state.cells, delta_seconds, mapper, thermal);
            Engine::Thermal::ThermalOutput output = Engine::Thermal::Tick(assembled.input, tick_params);
            // A transformed body does not move (Q40): there is no change to
            // announce, relief or not.
            if (assembled.input.actor_form == Engine::Thermal::ActorForm::None) {
                Engine::Thermal::ReconcileStageAcrossRelief(output, stage_before_relief);
            }
            state.player = Mapper::Advance(assembled.input, output);
            // D160: the level of the clothing's water, told when it worsens
            // and when the clothing is dry again - behind the same switch as
            // the stage messages ([Visual] bMensagem).
            if (!state.wet_announce_ready) {
                state.wet_announced = Mapper::WetnessLevelOf(state.player.wetness, mapper);
                state.wet_announce_ready = true;
            } else {
                const Mapper::WetnessNotice notice = Mapper::StepWetnessNotice(state.wet_announced, state.player.wetness, mapper);
                if (notice.message) {
                    const bool shown = Config::Get().Visual().mensagem_ligada;
                    if (shown) {
                        RE::SendHUDMessage::ShowHUDMessage(notice.message);
                    }
                    spdlog::info("WET level {} -> {} wetness={:.3f} shown={:d} text=\"{}\"", Mapper::ToString(state.wet_announced),
                        Mapper::ToString(notice.announced), state.player.wetness, shown, notice.message);
                }
                state.wet_announced = notice.announced;
            }
            // The public contract (D140 P6): the player first, the NPC pass
            // below adds who it serves, the board commits after it.
            Contract::BeginTick();
            Contract::Stage(player->GetFormID(), Mapper::ContractReadingOf(output.body_temp, output.stage, assembled.shelter.grade));
            const std::string consequences = Consequences::Apply(player, assembled.input, output, delta_seconds);

            const auto end = std::chrono::steady_clock::now();
            const double cost_us = std::chrono::duration<double, std::micro>(end - begin).count();

            // Everyone else near the player, after the player and outside the
            // player's own cost - the NPC pass logs its own.
            Npcs::Update(delta_seconds, state.ticks, state.cells);
            Contract::CommitTick();
            // The optional thermometer reads the board just committed (D147).
            Thermometer::OnTick(delta_seconds);
            state.cells.EndTick();
            ++state.ticks;

            // --- O instrumento da Etapa C ---
            if (debug.dump_tick) {
                const auto settled = Mapper::ProjectSettled(assembled.input, output, thermal);
                // O descanso vai na MESMA linha: o harness le so a ultima TICK
                // (Dev\runner). Prefixo rest_ para nao colidir com o Dump.cpp.
                spdlog::info("{} tick_us={:.1f} assenta={:.2f} assenta_stage={} rest_rested={:d} rest_in_camp={:d} rest_comfort={:.1f} "
                             "rest_pieces={} rest_fire={:d} rest_cap={:.2f} rest_read={:.2f} rest_wrote={:.2f} rest_now={:.2f} "
                             "rest_effect={:d} rest_elapsed={:.2f} rest_cast={:d} rest_slept={:d} rest_timescale={:.2f} rest_dt={:.3f} "
                             "menu_crafting={:d}{}",
                    Mapper::FormatTickDump(harvest, assembled, output), cost_us, settled.body_temp, Mapper::ToString(settled.stage),
                    rest.rested, rest.camp.in_camp, rest.camp.comfort, rest.camp.pieces, rest.camp.campfire, rest.cap, rest.read,
                    rest.written, rest.remaining, rest.had_effect, rest.elapsed, rest.cast, rest.slept, rest.timescale, delta_seconds,
                    CraftingMenuOpen(), consequences);
            }
            if (output.stage_changed) {
                spdlog::info("STAGE {} -> {} body_temp={:.2f}", Mapper::ToString(state.last_stage), Mapper::ToString(output.stage), output.body_temp);
            }
            state.last_stage = output.stage;
            // What the player sees of it: the message on a change, the tint
            // and the shake while the stage lasts. The bar (D132) is on by
            // default; [Visual] bBarra = 0 never installs its hook (D144).
            Visual::OnTick(player, output, delta_seconds);
            if (Config::Get().Visual().barra_ligada) {
                Hud::Install();
                Hud::Update(output.body_temp, assembled.input.wetness, mapper.nivel_umido, mapper.nivel_molhado, mapper.nivel_encharcado);
            } else {
                Hud::Reset();
            }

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

        void DebugNotify(RE::PlayerCharacter* player)
        {
            if (!player) return;
            auto* ui = RE::UI::GetSingleton();
            if (ui && ui->GameIsPaused()) return;
            auto& state = S();
            const Mapper::Harvest h = Reader::Get().Harvest(player, Config::Get().Mapper());
            // Assemble sem avancar estado: so para derivar TICK campos
            Mapper::CellTemperatureState tmp = state.cells;
            const auto a = Mapper::Assemble(h, state.player, tmp, Config::Get().Mapper().tique_segundos, Config::Get().Mapper(), Config::Get().Thermal());
            const auto out = Engine::Thermal::Tick(a.input, Config::Get().Thermal());
            const auto settled = Mapper::ProjectSettled(a.input, out, Config::Get().Thermal());
            const char* wname = h.cell.weather_pleasant ? "Pleasant" : h.cell.weather_snow ? "Snow" : h.cell.weather_rain ? "Rain" : "Other";
            const float sea = Mapper::SeaColdFloor(h.cell.world_y);
            std::string msg = std::format("LW N | {} Y{:.0f} share{:.2f} {} w{:.2f} | Lugar{:.1f} Vento{:.1f} Agua{:.1f} | T{:.1f} wet{:.2f} -> assenta{:.1f} {} | heat:{}",
                std::string(wname), h.cell.world_y, h.cell.has_region_weather ? h.cell.region_snow_share : -1.0f,
                h.cell.interior ? "INT" : "EXT", h.cell.weather_wind_speed,
                a.cell.ambient_temp, a.cell.wind_raw, h.is_swimming ? (Config::Get().Mapper().agua_base + (h.cell.has_region_weather?h.cell.region_snow_share:0)*Config::Get().Mapper().agua_amplitude_neve + sea) : 0.0f,
                out.body_temp, a.input.wetness, settled.body_temp, Mapper::ToString(settled.stage),
                a.input.heat_sources.size());
            RE::SendHUDMessage::ShowHUDMessage(msg.c_str());
            spdlog::info("DEBUG N {} cell={:08X} Y={:.0f} share={:.3f} weather={} wind={:.3f} interior={:d} ambient={:.2f} wind_raw={:.2f} sea={:.1f} body={:.2f} wet={:.3f} assenta={:.2f} {} heat={} swimming={:d}",
                msg, h.cell.cell_id, h.cell.world_y,
                h.cell.has_region_weather ? h.cell.region_snow_share : -1.0f, wname, h.cell.weather_wind_speed, h.cell.interior,
                a.cell.ambient_temp, a.cell.wind_raw, sea, out.body_temp, a.input.wetness, settled.body_temp, Mapper::ToString(settled.stage), a.input.heat_sources.size(), h.is_swimming);
        }

        void OnPlayerUpdate(RE::PlayerCharacter* player, float frame_delta)
        {
            auto& state = S();
            if (!state.armed || !player) {
                return;
            }
            TryRegisterInputSink();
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

            // Fase 10G (D155): the blueprint follows every frame, not every tick.
            Camp::UpdateBlueprint(player, frame_delta);
            // D158: the faint sequence runs on frames (fall, black, move, wake).
            Rescue::Update(player, frame_delta);

            // Polling fallback N: debounce 500ms
            {
                static bool was_down = false;
                static auto last_fire = std::chrono::steady_clock::now() - std::chrono::seconds(2);
                bool down = PollNPressed();
                if (down && !was_down) {
                    auto now = std::chrono::steady_clock::now();
                    if (std::chrono::duration_cast<std::chrono::milliseconds>(now - last_fire).count() > 500) {
                        spdlog::info("DEBUG N poll pressed");
                        DebugNotify(player);
                        last_fire = now;
                    }
                }
                was_down = down;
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

        struct InputSink : RE::BSTEventSink<RE::InputEvent*>
        {
            RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event, RE::BSTEventSource<RE::InputEvent*>*) override
            {
                if (!a_event || !*a_event) return RE::BSEventNotifyControl::kContinue;
                for (auto* e = *a_event; e; e = e->next) {
                    if (e->eventType != RE::INPUT_EVENT_TYPE::kButton) continue;
                    auto* btn = e->AsButtonEvent();
                    if (!btn) continue;
                    // N no teclado: DirectInput 0x31 = 49. Reage no pressionar inicial, nao no soltar.
                    if (btn->device != RE::INPUT_DEVICE::kKeyboard) continue;
                    if (btn->idCode != 0x31) continue;
                    if (!btn->IsPressed() || !btn->IsDown()) continue;
                    spdlog::info("DEBUG N key pressed (idCode=0x31)");
                    if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                        DebugNotify(player);
                    }
                    return RE::BSEventNotifyControl::kContinue;
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        } g_inputSink;
        bool g_sinkRegistered = false;

        void TryRegisterInputSink()
        {
            if (g_sinkRegistered) return;
            if (auto* mgr = RE::BSInputDeviceManager::GetSingleton()) {
                mgr->AddEventSink(&g_inputSink);
                g_sinkRegistered = true;
                spdlog::info("Tick: InputSink N registrado (try).");
            } else {
                spdlog::warn("Tick: BSInputDeviceManager ainda nulo (try).");
            }
        }

        bool PollNPressed()
        {
            return (GetAsyncKeyState(0x4E) & 0x8000) != 0;
        }
    }

    void Install()
    {
        // Actor::Update(float) - RE/A/Actor.h:388, slot 0xAD; PlayerCharacter
        // nao o redeclara (commonlib-scout, 2026-09-24).
        REL::Relocation<std::uintptr_t> vtable{ RE::VTABLE_PlayerCharacter[0] };
        PlayerUpdateHook::func = vtable.write_vfunc(0xAD, PlayerUpdateHook::thunk);
        spdlog::info("Tick: hooked PlayerCharacter::Update (vfunc 0xAD).");
        TryRegisterInputSink();
    }

    void EnsureInputSink()
    {
        TryRegisterInputSink();
    }

    void Reset(const char* reason, bool new_game)
    {
        auto& state = S();
        state.player = {};
        state.wet_announce_ready = false;
        // A temperatura se refaz do mundo em segundos e zera; a divida e o
        // marcador sao historia - nada no mundo os recalcula -, e voltam do save.
        const Consequences::Restored restored = Consequences::OnGameLoaded(new_game);
        state.player.exposure_debt = restored.exposure_debt;
        state.player.frostbite_marker = restored.frostbite_marker;
        state.cells.Clear();
        state.accumulated = 0.0f;
        state.ticks = 0;
        state.last_cell = 0;
        state.last_stage = Engine::Thermal::Stage::Morno;
        state.cost_sum_us = 0.0;
        state.cost_max_us = 0.0;
        state.cost_samples = 0;
        Reader::Get().ClearCaches();
        Rest::Reset();
        Magic::Reset();
        Npcs::Reset();
        Visual::Reset(reason);
        Rescue::Reset(reason);
        Hud::Reset();
        Contract::Reset();
        Thermometer::Reset(reason);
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
