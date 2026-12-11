#include "Runtime/Tick.h"

#include "Apply/StageEffect.h"
#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/CellClimate.h"
#include "Mapper/CampPluginIds.inc"
#include "Mapper/Clock.h"
#include "Mapper/Clothing.h"
#include "Mapper/Dump.h"
#include "Mapper/Food.h"
#include "Runtime/Camp.h"
#include "Runtime/BedRest.h"
#include "Runtime/Config.h"
#include "Runtime/HeatIdle.h"
#include "Runtime/Consequences.h"
#include "Runtime/Contract.h"
#include "Runtime/FoodCard.h"
#include "Runtime/HotMeal.h"
#include "Runtime/Hud.h"
#include "Runtime/Intro.h"
#include "Runtime/Magic.h"
#include "Runtime/Markers.h"
#include "Runtime/Npcs.h"
#include "Runtime/Reader.h"
#include "Runtime/Rescue.h"
#include "Runtime/Rest.h"
#include "Runtime/Skill.h"
#include "Runtime/Thermometer.h"
#include "Runtime/Visual.h"
#include "Runtime/WalkingStick.h"
#include <SKSEMenuFramework.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <limits>
#include <optional>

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
            float recovery_frames = 0.0f;
            bool rested_last_tick = false;
            float walking_stick_elapsed = 0.20f;
            std::uint64_t ticks = 0;
            RE::FormID last_cell = 0;
            Mapper::ActorThermalState player;
            Mapper::CellTemperatureState cells;
            Engine::Thermal::Stage last_stage = Engine::Thermal::Stage::Morno;
            std::optional<Engine::Thermal::Stage> stage_before_food;
            // D160: the wetness level last told to the player; set silently
            // on the first tick after a load.
            Mapper::WetnessLevel wet_announced = Mapper::WetnessLevel::Seco;
            bool wet_announce_ready = false;
            Mapper::ConjuredCrossing conjured_crossing;
            double cost_sum_us = 0.0;
            double cost_max_us = 0.0;
            std::uint32_t cost_samples = 0;
            // D214: the calendar at the last tick, and whether it was held.
            float last_hours = std::numeric_limits<float>::quiet_NaN();
            bool clock_held = false;
            std::uint32_t held_ticks = 0;
        };

        State& S()
        {
            static State state;
            return state;
        }

        void TryRegisterInputSink();
        std::atomic<std::uint64_t> g_food_epoch{0};

        void PublishFoodCard(std::uint64_t world, const Mapper::Assembled& assembled, const Mapper::Harvest& harvest,
            const Mapper::MapperParams& mapper)
        {
            if (!FoodCard::WantsPreview(mapper) || assembled.input.actor_form != Engine::Thermal::ActorForm::None) {
                FoodCard::Clear(world);
                return;
            }
            FoodCard::Publish(world, {assembled.input.difficulty, S().player.body_temp, assembled.food_cold_room,
                harvest.perk.warm_sip, harvest.perk.trail_cook, HotMeal::CardClocks()}, mapper);
        }

        // O menu de ferraria (forja, curtume, alquimia, encantamento) nao pausa
        // o jogo pelo header da CommonLib; o despejo diz se o tique rodou com
        // ele aberto.
        bool CraftingMenuOpen()
        {
            auto* ui = RE::UI::GetSingleton();
            return ui && ui->IsMenuOpen(RE::CraftingMenu::MENU_NAME);
        }

        // D265: real seconds since the last soothe that moved the body.
        float g_relief_since = 1.0e9f;
        // D288: real seconds since the last fire hit that dried.
        float g_fire_since = 1.0e9f;

        // The relief the player cast since the last tick, in cast order, on the
        // carried state - the same entry the frostbite cure uses. D265: the
        // soothe goes through its recharge, and the player reads what it did.
        void ApplyRelief(Mapper::ActorThermalState& carried, const Mapper::MapperParams& mapper, float& since_relief, bool in_water)
        {
            for (const Mapper::MagicCatalogEntry* entry : Magic::TakeRelief()) {
                if (entry->line == Mapper::MagicLine::Dry) {
                    // D287: Steam Dry - the water off at once, paid in heat.
                    const float body_before = carried.body_temp;
                    const float wet_before = carried.wetness;
                    const Mapper::SteamDryResult dry = Mapper::SteamDry(carried.body_temp, carried.wetness, in_water, mapper);
                    carried.body_temp = dry.body_temp;
                    carried.wetness = dry.wetness;
                    const bool shown = Config::Get().Visual().mensagem_ligada;
                    if (shown) {
                        RE::SendHUDMessage::ShowHUDMessage(Mapper::SteamDryText(dry));
                    }
                    spdlog::info("MAGIC dry spell={} removed={:.3f} cost={:.2f} body_before={:.2f} body_after={:.2f} wet_before={:.3f}"
                                 " wet_after={:.3f} refused={} shown={:d}",
                        entry->editor_id, dry.removed, dry.cost, body_before, dry.body_temp, wet_before, dry.wetness,
                        dry.refused ? dry.refused : "-", shown);
                    continue;
                }
                const float body_before = carried.body_temp;
                const float debt_before = carried.exposure_debt;
                const bool drink = entry->line == Mapper::MagicLine::Drink;
                const float since_before = since_relief;
                const Mapper::Relief relief = drink
                    ? Mapper::ColdDrink(carried.body_temp, carried.exposure_debt, mapper)
                    : Mapper::SootheGated(carried.body_temp, carried.exposure_debt, entry->tier, since_relief, mapper);
                carried.body_temp = relief.body_temp;
                carried.exposure_debt = relief.exposure_debt;
                if (!drink && relief.applied > 0.0f) {
                    since_relief = 0.0f;
                }
                const char* say = drink ? nullptr : Mapper::ReliefText(relief);
                const bool shown = say && Config::Get().Visual().mensagem_ligada;
                if (shown) {
                    RE::SendHUDMessage::ShowHUDMessage(say);
                }
                spdlog::info("MAGIC relief spell={} line={} tier={} applied={:.2f} body_before={:.2f} body_after={:.2f} debt_before={:.2f} debt_after={:.2f}"
                             " held={:d} since={:.1f} recharge={:.1f} shown={:d}",
                    entry->editor_id, Mapper::ToString(entry->line), Mapper::ToString(entry->tier), relief.applied, body_before,
                    relief.body_temp, debt_before, relief.exposure_debt, relief.held, (std::min)(since_before, 99999.0f),
                    mapper.magia_alivio_recarga, shown);
            }
        }

        void RunTick(RE::PlayerCharacter* player, float delta_seconds, float injury_seconds)
        {
            const auto card_world = FoodCard::World();
            auto& state = S();
            auto& config = Config::Get();
            config.ReloadIfChanged();

            const auto& mapper = config.Mapper();
            const auto& thermal = config.Thermal();
            const auto& debug = config.Debug();
            Magic::SyncShown(mapper); // D292: MAG and TIME follow the .ini

            // O canal do harness (D038): antes da colheita, para o tique que
            // segue ja ler a tenda que acabou de ser montada.
            Camp::PollDebugOrder(player, debug.acampamento);
            Rescue::PollDebugOrder(player, debug.desmaio, state.player.wetness);

            const auto begin = std::chrono::steady_clock::now();

            Mapper::Harvest harvest = Reader::Get().Harvest(player, mapper);
            // Fase 15 (D280-D284): the hot food and drink clocks, the player's only.
            const HotMeal::Now hot = HotMeal::Read();
            harvest.hot_food_active = hot.food;
            harvest.hot_drink_active = hot.drink;
            harvest.alcohol_active = hot.alcohol;
            // Fase 5: the conjured shelters expire in GAME hours (D099), and
            // the instant spells move the carried state before anything
            // reads it - the rest and the debt below read the body of the
            // previous tick (D098).
            Camp::UpdateConjured();
            // Fase 12 A (D239): our fires burn out and go by the game clock.
            Camp::UpdateCampfires();
            // D126: the stage the player was in BEFORE the relief - the core
            // below only sees the relieved body.
            // D158: the body and the wetness a rescue woke the player with,
            // before anything reads the carried state.
            Rescue::TakeWake(state.player);
            const Engine::Thermal::Stage stage_before_relief =
                state.stage_before_food.value_or(Engine::Thermal::ClassifyStage(state.player.body_temp));
            state.stage_before_food.reset();
            g_relief_since += (std::max)(0.0f, delta_seconds);
            g_fire_since += (std::max)(0.0f, delta_seconds);
            const bool in_water = harvest.activity.swimming || (std::isfinite(harvest.water_depth) && harvest.water_depth > 0.0f);
            ApplyRelief(state.player, mapper, g_relief_since, in_water);
            Magic::SetSootheXp(Mapper::SootheGivesXp(g_relief_since, mapper));
            Magic::SetRecastXp(harvest.native_magic_recast, "tick"); // D346
            // D288: fire damage received dries, one hit per lock.
            if (const int hits = Magic::TakeFireHits(); hits > 0) {
                const float wet_before = state.player.wetness;
                const float since_before = g_fire_since;
                const Mapper::FireDryResult fire = Mapper::FireDry(state.player.wetness, in_water, g_fire_since, mapper);
                state.player.wetness = fire.wetness;
                if (fire.counted) {
                    g_fire_since = 0.0f;
                }
                spdlog::info("MAGIC fire hits={} removed={:.3f} wet_before={:.3f} wet_after={:.3f} held={:d} in_water={:d} since={:.1f}"
                             " lock={:.1f} floor={:.2f}",
                    hits, fire.removed, wet_before, fire.wetness, fire.held, fire.in_water, (std::min)(since_before, 99999.0f),
                    mapper.fogo_seca_trava, mapper.fogo_seca_piso);
            }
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
            const Mapper::Assembled assembled = Mapper::Assemble(harvest, state.player, state.cells, delta_seconds, mapper, thermal,
                FoodCard::WantsPreview(mapper));
            const bool in_field = assembled.shelter.model == Mapper::TentModel::Conjurado;
            if (const char* notice = state.conjured_crossing.Update(Camp::ActiveConjuredField(), in_field)) {
                const bool shown = Config::Get().Visual().mensagem_ligada;
                if (shown) {
                    RE::SendHUDMessage::ShowHUDMessage(notice);
                }
                spdlog::info("MAGIC shelter crossing inside={:d} shown={:d}", in_field, shown);
            }
            Engine::Thermal::ThermalOutput output = Engine::Thermal::Tick(assembled.input, tick_params);
            // Fase 16: what the lasting magic did this tick.
            if (harvest.magic.skin != Mapper::MagicTier::None || harvest.magic.cooling != Mapper::MagicTier::None
                || harvest.magic.ward != Mapper::MagicTier::None || harvest.magic.resist_frost != 0.0f) {
                spdlog::info("MAGIC tick skin={} wind={} ward={} resist_pct={:.0f} skin_deg={:.2f} wind_deg={:.2f} resist_deg={:.2f}"
                             " hold={:.2f} bonus={:.2f} env_no_magic={:.2f} body_before={:.2f} body_after={:.2f} wet_before={:.3f}"
                             " wet_after={:.3f}",
                    Mapper::ToString(harvest.magic.skin), Mapper::ToString(harvest.magic.cooling), Mapper::ToString(harvest.magic.ward),
                    harvest.magic.resist_frost, assembled.magic.skin, assembled.magic.cooling, assembled.magic.resist,
                    assembled.magic.hold, assembled.magic.bonus, assembled.magic.environment, state.player.body_temp,
                    output.body_temp, state.player.wetness, assembled.input.wetness);
            }
            // A transformed body does not move (Q40): there is no change to
            // announce, relief or not.
            if (assembled.input.actor_form == Engine::Thermal::ActorForm::None) {
                Engine::Thermal::ReconcileStageAcrossRelief(output, stage_before_relief);
            }
            const bool resting = !in_water && !harvest.activity.running && !harvest.activity.sprinting &&
                !harvest.activity.in_combat && !player->IsMoving() && !player->IsInMidair() &&
                !player->IsOnMount() && !Rescue::Active();
            const Apply::RecoverySample recovery{
                stage_before_relief, Engine::Thermal::EffectiveEnvironment(assembled.input, tick_params),
                assembled.thermometer_ambient, (std::min)(injury_seconds, assembled.input.delta_seconds),
                resting && state.rested_last_tick
            };
            state.rested_last_tick = resting;
            state.player = Mapper::Advance(assembled, output);
            PublishFoodCard(card_world, assembled, harvest, mapper);
            // Fase 15 (D283): Warm Inside in Active Effects while hot food or
            // drink runs, under the stage effect switch ([Visual] bEfeitoEstagio).
            HotMeal::RefreshDisplay(player, hot, assembled.input.hot_food_bonus + assembled.input.hot_drink_bonus,
                Mapper::HotCounts(assembled.input.difficulty, mapper));
            Consequences::PersistThermal(state.player.body_temp, state.player.wetness, state.player.rain_seconds, state.player.water_share);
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
            const std::string consequences =
                Consequences::Apply(player, assembled.input, output, delta_seconds, Mapper::CoveredZones(harvest.clothing), recovery);
            // The application can finish the cure after Advance copied the core's marker.
            state.player.frostbite_marker = output.frostbite_marker;

            const auto end = std::chrono::steady_clock::now();
            const double cost_us = std::chrono::duration<double, std::micro>(end - begin).count();

            // Everyone else near the player, after the player and outside the
            // player's own cost - the NPC pass logs its own.
            Npcs::Update(delta_seconds, state.ticks, state.cells);
            Contract::CommitTick();
            // The optional thermometer reads the board just committed (D147).
            Thermometer::OnTick(delta_seconds);
            // Fase 17 (D294): the skills rise by playing. Survival from the
            // cold outdoors, away from shelter and fire; Camping from a night
            // in a tent of ours (the conjured shelter does not count).
            {
                Mapper::ColdExposure cold;
                cold.interior = harvest.cell.interior;
                cold.sheltered = assembled.shelter.grade != Mapper::ShelterGrade::None;
                cold.near_heat = !assembled.input.heat_sources.empty();
                cold.environment = assembled.magic.environment;
                cold.stage = output.stage;
                cold.real_seconds = delta_seconds;
                cold.blueprint = Camp::BlueprintActive();
                const bool in_tent = Mapper::ResolveCampComfort(harvest.camp_pieces, false, mapper).in_camp;
                const auto* calendar = RE::Calendar::GetSingleton();
                Skill::OnTick(cold, rest.slept, in_tent,
                    calendar ? calendar->GetHoursPassed() : std::numeric_limits<float>::quiet_NaN());
            }
            // Fase 13 (D251-D255): the snapshot the reading power, the key
            // and the Status page show, and the cause messages, which hold
            // back on the tick a stage message speaks (D117).
            {
                const auto& visual_now = Config::Get().Visual();
                Apply::ReadingInput reading;
                reading.place = assembled.thermometer_ambient;
                reading.trend = Thermometer::PushPlace(reading.place, delta_seconds);
                reading.body = output.body_temp;
                reading.stage = output.stage;
                reading.settled_body = Mapper::ProjectSettled(assembled.input, output, thermal).body_temp;
                reading.insulation = assembled.input.clothing_insulation;
                reading.sealing = assembled.input.clothing_sealing;
                reading.wetness = state.player.wetness;
                reading.wet_net = assembled.wet.wetting - assembled.wet.drying;
                reading.wet_freezing = Apply::WetFreezing(assembled.input, thermal);
                reading.line_damp = mapper.nivel_umido;
                reading.line_wet = mapper.nivel_molhado;
                reading.line_soaked = mapper.nivel_encharcado;
                reading.shelter = Mapper::ReadingShelterOf(assembled, harvest.cell.interior, in_field);
                reading.fire_heat = Engine::Thermal::EnvironmentalFireHeat(assembled.input, thermal);
                reading.hot_food_hours = hot.food_left; // D283
                reading.hot_drink_hours = hot.drink_left;
                reading.alcohol_hours = hot.alcohol_left;
                reading.survival_perk_points = Skill::AvailablePoints(Mapper::SkillTree::Survival);
                reading.camping_perk_points = Skill::AvailablePoints(Mapper::SkillTree::Camping);
                if (reading.survival_perk_points && reading.camping_perk_points) {
                    constexpr int highest = Mapper::kStandardPerkRequirements.back().level;
                    const int cap = Mapper::PerkRequiredLevel(highest, mapper);
                    if (cap < highest) {
                        reading.perk_level_cap = cap;
                    }
                }
                std::vector<Thermometer::PieceInfo> pieces;
                for (std::size_t i = 0; i < harvest.clothing.size(); ++i) {
                    const auto& piece = harvest.clothing[i];
                    if (const auto& cloak = assembled.clothing.outer_cloak; cloak && cloak->piece_index == i) {
                        pieces.push_back({ piece.name, cloak->insulation, cloak->sealing, true });
                        continue;
                    }
                    const Mapper::PieceReading read = Mapper::ReadPiece(piece, mapper);
                    if (read.covers) {
                        pieces.push_back({ piece.name, read.values.insulation, read.values.sealing });
                    }
                }
                if (debug.dump_tick) {
                    const bool detected = harvest.external_cold_tent.grade != Mapper::ShelterGrade::None;
                    const bool sheltered = assembled.shelter.grade != Mapper::ShelterGrade::None;
                    float relief = 0.0f;
                    if (assembled.external_cold_cover) {
                        auto exposed = assembled.input;
                        exposed.external_cold_ambient_gain = 0.0f;
                        exposed.external_cold_wind_gain = 0.0f;
                        relief = EffectiveEnvironment(assembled.input, thermal) - EffectiveEnvironment(exposed, thermal);
                    }
                    spdlog::info("LOCAL_SHELTER tick={} model={} sheltered={} lesser_canvas={} place_air={:.2f} covered_air={:.2f} "
                                 "open_wind={:.2f} covered_wind={:.2f} fire_heat={:.2f} here_outdoor={:.2f} here={:.2f}",
                        state.ticks + 1, static_cast<int>(assembled.shelter.model), sheltered, harvest.lesser_canvas, assembled.place_ambient,
                        assembled.sheltered.ambient_temp, assembled.cell.wind_raw, assembled.sheltered.wind_raw,
                        EnvironmentalFireHeat(assembled.input, thermal), assembled.thermometer_outdoor, reading.place);
                    spdlog::info("COLD_TENT_STATUS tick={} detected={:d} eligible={:d} cold_relief={:.2f} menu=\"{}\" "
                                 "external_fires={} external_fire_heat={:.2f} here_outdoor={:.2f} here={:.2f}",
                        state.ticks + 1, detected, assembled.external_cold_cover, relief,
                        Apply::ShelterStatus(reading.shelter, sheltered), assembled.input.external_fire_sources.size(),
                        Engine::Thermal::SumHeatSources(assembled.input.external_fire_sources, thermal),
                        assembled.thermometer_outdoor, reading.place);
                }
                Thermometer::Publish(reading, std::move(pieces));
                Thermometer::StepCauses(Apply::CausesOf(assembled.input, thermal, mapper.nivel_molhado, visual_now.causas),
                    delta_seconds, output.stage_changed && visual_now.mensagem_ligada);
            }
            state.cells.EndTick();
            ++state.ticks;

            // --- O instrumento da Etapa C ---
            if (debug.dump_tick) {
                const auto settled = Mapper::ProjectSettled(assembled.input, output, thermal);
                if (assembled.shelter.model == Mapper::TentModel::Conjurado && assembled.shelter.grade == Mapper::ShelterGrade::Especial) {
                    if (const auto* fire = Camp::GreaterCampfire(); fire && !fire->IsDisabled()) {
                        const auto source = fire->GetPosition();
                        const auto delta = player->GetPosition() - source;
                        spdlog::info("MAGIC camp heat tick={} fire={:08X} pos=({:.2f},{:.2f},{:.2f}) offset=({:.2f},{:.2f},{:.2f}) "
                            "dist_m={:.3f} sources={} heat={:.2f} protected={:.2f} body={:.2f} target={:.2f}",
                            state.ticks, fire->GetFormID(), source.x, source.y, source.z, delta.x, delta.y, delta.z,
                            delta.Length() / Mapper::kUnitsPerMeter, assembled.input.heat_sources.size(),
                            Engine::Thermal::SumHeatSources(assembled.input.heat_sources, thermal),
                            assembled.sheltered.ambient_temp, output.body_temp, settled.body_temp);
                    }
                }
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
            // Fase 18 (D321): what the first-time hints watch, then the queue.
            if (const auto hint = Apply::IntroStageEvent(static_cast<int>(output.stage))) {
                Intro::Note(*hint, "stage");
            }
            if (Mapper::WetnessLevelOf(state.player.wetness, mapper) >= Mapper::WetnessLevel::Molhado) {
                Intro::Note(Apply::IntroEvent::Wet, "wetness");
            }
            if (harvest.cell.interior || assembled.shelter.grade != Mapper::ShelterGrade::None) {
                Intro::Note(Apply::IntroEvent::Shelter, harvest.cell.interior ? "interior" : "tent");
            }
            Intro::OnTick(player, delta_seconds);
            // What the player sees of it: the message on a change, the tint
            // and the shake while the stage lasts. The bar (D132) is on by
            // default; [Visual] bBarra = 0 never installs its hook (D144).
            // D209: the cold sign reads the clothing's water, the place the
            // body feels (D206) and the fight beside the stage.
            Visual::OnTick(player, output, delta_seconds,
                Apply::ColdSignInput{ output.stage, state.player.wetness, mapper.nivel_molhado, assembled.place_ambient,
                    harvest.activity.in_combat }, harvest.heat);
            // D211: the widget shares the bar's hook, so either one installs
            // it; the bar itself is drawn only with bBarra on, as before.
            const auto& visual_params = Config::Get().Visual();
            const bool widget_on = visual_params.termometro.widget_ligado;
            if (visual_params.barra_ligada || widget_on || visual_params.termometro.corpo_widget_ligado) {
                Hud::Install();
                if (visual_params.barra_ligada) {
                    Hud::Update(output.body_temp, assembled.input.wetness, mapper.nivel_umido, mapper.nivel_molhado, mapper.nivel_encharcado);
                } else {
                    Hud::Reset();
                }
                const Apply::ThermometerWidgetReading reading = Apply::ThermometerWidget(assembled.thermometer_ambient);
                Hud::UpdateWidget(widget_on, reading.text, reading.side, visual_params.termometro);
                // D224: the body widget, below or beside the thermometer's.
                const Apply::ThermometerWidgetReading body = Apply::BodyWidget(output.body_temp, output.stage);
                Hud::UpdateBodyWidget(visual_params.termometro.corpo_widget_ligado, body.text, body.side, visual_params.termometro);
            } else {
                Hud::Reset();
                Hud::UpdateWidget(false, {}, 0, visual_params.termometro);
                Hud::UpdateBodyWidget(false, {}, 0, visual_params.termometro);
            }
            // D220: the marker effects other mods read - the thermometer the
            // widget shows (fire included, D217), the stage, the water.
            // D226: and the body temperature - cold needs the body below zero too.
            {
                Apply::MarkerInput marker_in;
                marker_in.thermometer = assembled.thermometer_ambient;
                marker_in.stage = output.stage;
                marker_in.body_temp = output.body_temp;
                marker_in.wetness = state.player.wetness;
                Markers::OnTick(player, marker_in);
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
            const auto* window = RE::BSGraphics::Renderer::GetCurrentRenderWindow();
            auto* ui = RE::UI::GetSingleton();
            if (!player || !S().armed || !player->GetParentCell() || !window || !window->hWnd ||
                reinterpret_cast<HWND>(window->hWnd) != GetForegroundWindow() || !ui ||
                ui->GameIsPaused() || ui->IsApplicationMenuOpen() || ui->IsItemMenuOpen() || ui->IsModalMenuOpen() ||
                !ui->IsMenuOpen(RE::HUDMenu::MENU_NAME) || ui->IsMenuOpen(RE::Console::MENU_NAME) ||
                Visual::WorldMenuOpen() || SKSEMenuFramework::IsAnyBlockingWindowOpened()) {
                return;
            }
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

        void (*g_frameWatcher)(float) = nullptr;
        bool g_firstUpdateSeen = false;

        void OnPlayerUpdate(RE::PlayerCharacter* player, float frame_delta)
        {
            HeatIdle::CollectRetired();
            if (!g_firstUpdateSeen) {
                g_firstUpdateSeen = true;
                spdlog::info("Tick: first player update seen.");
            }
            if (g_frameWatcher) {
                g_frameWatcher(frame_delta);
            }
            auto& state = S();
            if (!state.armed || !player) {
                return;
            }
            TryRegisterInputSink();
            auto* ui = RE::UI::GetSingleton();
            if (ui && ui->GameIsPaused()) {
                Visual::StopWarmingHands(player, "menu");
                Visual::StopHeatIdle("menu");
                return; // pausado nao conta tempo
            }
            if (!std::isfinite(frame_delta) || frame_delta <= 0.0f) {
                return;
            }
            if (!player->GetParentCell()) {
                Visual::StopWarmingHands(player, "no_cell");
                Visual::StopHeatIdle("no cell");
                return; // em carga
            }
            state.walking_stick_elapsed += frame_delta;
            if (state.walking_stick_elapsed >= 0.20f) {
                state.walking_stick_elapsed = 0.0f;
                WalkingStick::Update(player);
            }

            // Fase 10G (D155): the blueprint follows every frame, not every tick.
            BedRest::Update(player, frame_delta);
            Camp::UpdateBlueprint(player, frame_delta);
            // D158: the faint sequence runs on frames (fall, black, move, wake).
            Npcs::UpdateFalls(frame_delta);
            Rescue::Update(player, frame_delta);
            // D227: the cold sign's stillness and grace, on real time, frame by frame.
            Visual::OnFrame(player);

            state.accumulated += frame_delta;
            // Count frames of ordinary play only. A blocked frame or an
            // open wait/sleep menu supplies no injury recovery time.
            if (frame_delta <= 1.0f && !Rescue::Active() && (!ui || !ui->IsMenuOpen(RE::SleepWaitMenu::MENU_NAME))) {
                state.recovery_frames += frame_delta;
            }
            const float tick_length = Config::Get().Mapper().tique_segundos;
            if (state.accumulated < (tick_length > 0.0f ? tick_length : 3.0f)) {
                return;
            }
            const float elapsed = state.accumulated;
            state.accumulated = 0.0f;
            const float recovery_frames = state.recovery_frames;
            state.recovery_frames = 0.0f;

            // D214: a menu over the world can hold the calendar without
            // pausing the game. While the game's time does not move, the
            // model does not either: the tick is skipped whole.
            const RE::Calendar* calendar = RE::Calendar::GetSingleton();
            const float hours_now = calendar ? calendar->GetHoursPassed() : std::numeric_limits<float>::quiet_NaN();
            const float timescale = calendar ? calendar->GetTimescale() : std::numeric_limits<float>::quiet_NaN();
            const Mapper::ClockReading clock = Mapper::GateByClock(elapsed, state.last_hours, hours_now, timescale);
            const float injury_seconds = Mapper::ThermalRecoveryTime(elapsed, recovery_frames, state.last_hours, hours_now, timescale);
            state.last_hours = hours_now;
            if (clock.held != state.clock_held) {
                if (clock.held) {
                    spdlog::info("CLOCK held hours={:.4f} timescale={:.2f} real_s={:.2f}", hours_now, timescale, elapsed);
                } else {
                    spdlog::info("CLOCK resumed hours={:.4f} held_ticks={}", hours_now, state.held_ticks);
                }
                state.clock_held = clock.held;
                state.held_ticks = 0;
            }
            if (clock.held) {
                state.rested_last_tick = false;
                ++state.held_ticks;
                return;
            }
            RunTick(player, clock.model_seconds, injury_seconds);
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
                bool read_requested = false;
                for (auto* e = *a_event; e; e = e->next) {
                    if (e->eventType != RE::INPUT_EVENT_TYPE::kButton) continue;
                    auto* btn = e->AsButtonEvent();
                    if (!btn || !btn->IsDown()) continue;
                    Visual::OnHeatIdleInput(btn->QUserEvent());
                    constexpr std::uint32_t kKeyboardN = 0x31;
                    read_requested |= btn->device == RE::INPUT_DEVICE::kKeyboard && btn->GetIDCode() == kKeyboardN;
                }
                if (read_requested && Config::Get().Debug().thermal_reading_key) {
                    DebugNotify(RE::PlayerCharacter::GetSingleton());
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
                spdlog::info("Tick: gameplay input sink registered.");
            } else {
                spdlog::warn("Tick: BSInputDeviceManager ainda nulo (try).");
            }
        }

    }

    void Install()
    {
        Visual::InstallWarmHandsControl();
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
        ++g_food_epoch;
        auto& state = S();
        state.player = {};
        state.stage_before_food.reset();
        state.wet_announce_ready = false;
        state.conjured_crossing = {};
        // D183: everything the body carries comes back from the save - the
        // temperature, the wetness and the steady-rain clock as well as the
        // debt and the marker (it used to rebuild the temperature from the
        // world and start at zero, and a quickload undid the cold). A new
        // game starts at zero.
        const Consequences::Restored restored = Consequences::OnGameLoaded(new_game);
        state.player.exposure_debt = restored.exposure_debt;
        state.player.frostbite_marker = restored.frostbite_marker;
        state.player.body_temp = restored.body_temp;
        state.player.wetness = restored.wetness;
        state.player.rain_seconds = restored.rain_seconds;
        state.player.water_share = restored.water_share; // D337
        state.last_stage = Engine::Thermal::ClassifyStage(restored.body_temp);
        state.cells.Clear();
        state.accumulated = 0.0f;
        state.recovery_frames = 0.0f;
        state.rested_last_tick = false;
        state.walking_stick_elapsed = 0.20f;
        WalkingStick::Reset();
        state.ticks = 0;
        state.last_cell = 0;
        state.cost_sum_us = 0.0;
        state.cost_max_us = 0.0;
        state.cost_samples = 0;
        state.last_hours = std::numeric_limits<float>::quiet_NaN();
        state.clock_held = false;
        state.held_ticks = 0;
        Reader::Get().ClearCaches();
        Rest::Reset();
        Magic::Reset();
        Npcs::Reset();
        Visual::Reset(reason);
        Markers::Reset();
        Rescue::Reset(reason);
        Hud::Reset();
        Contract::Reset();
        Thermometer::Reset(reason);
        Intro::Reset(reason);
        Config::Get().ReloadIfChanged();
        HotMeal::Reset();
        FoodCard::Reset();
        state.armed = true;
        spdlog::info("Tick: state reset ({}), armed.", reason);
    }

    void Disarm()
    {
        FoodCard::Reset();
        ++g_food_epoch;
        S().armed = false;
        S().stage_before_food.reset();
        Visual::StopWarmingHands(RE::PlayerCharacter::GetSingleton(), "load");
        Visual::StopHeatIdle("load");
    }

    void SetFrameWatcher(void (*a_watcher)(float frame_delta))
    {
        g_frameWatcher = a_watcher;
    }

    void QueueFoodImpulse(Mapper::HotKind kind, std::uint32_t item)
    {
        const auto* tasks = SKSE::GetTaskInterface();
        if (!tasks) {
            return;
        }
        tasks->AddTask([kind, item, epoch = g_food_epoch.load()] {
            using namespace Engine::Thermal;
            auto& state = S();
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (epoch != g_food_epoch.load() || !state.armed || !player || !player->GetParentCell() ||
                player->IsDead() || !std::isfinite(state.player.body_temp)) {
                return;
            }
            auto& config = Config::Get();
            config.ReloadIfChanged();
            const auto& mapper = config.Mapper();
            const auto& thermal = config.Thermal();
            const auto harvest = Reader::Get().Harvest(player, mapper);
            auto cells = state.cells;
            const auto input = Mapper::Assemble(harvest, state.player, cells, 0.0f, mapper, thermal).input;
            if (input.actor_form != ActorForm::None) {
                return;
            }
            const float body_before = state.player.body_temp;
            const float environment = EffectiveEnvironment(input, thermal);
            const float trail_cook = kind == Mapper::HotKind::Food ? harvest.perk.trail_cook : 0.0f;
            const float body_after = Mapper::AfterFoodImpulse(body_before, kind,
                environment >= kStageBorders[4], input.difficulty, mapper, trail_cook);
            const auto stage_before = ClassifyStage(body_before);
            const auto stage_after = ClassifyStage(body_after);
            spdlog::info("FOOD impulse item={:08X} kind={} body_before={:.2f} body_after={:.2f} environment={:.2f}"
                         " stage_before={} stage_after={} swimming={:d} trail_cook={:.2f}",
                item, Mapper::ToString(kind), body_before, body_after, environment,
                Mapper::ToString(stage_before), Mapper::ToString(stage_after), harvest.is_swimming, trail_cook);
            if (body_after == body_before) {
                return;
            }
            if (!state.stage_before_food) {
                state.stage_before_food = stage_before;
            }
            state.player.body_temp = body_after;
            Consequences::PersistThermal(body_after, state.player.wetness, state.player.rain_seconds, state.player.water_share);
            const auto& visual = config.Visual();
            if (visual.barra_ligada) {
                Hud::Update(body_after, state.player.wetness, mapper.nivel_umido, mapper.nivel_molhado, mapper.nivel_encharcado);
            }
            if (visual.termometro.corpo_widget_ligado) {
                const auto body = Apply::BodyWidget(body_after, stage_after);
                Hud::UpdateBodyWidget(true, body.text, body.side, visual.termometro);
            }
        });
    }

    void RefreshFoodCard(std::uint64_t world)
    {
        auto& config = Config::Get();
        config.ReloadIfChanged();
        const auto& mapper = config.Mapper();
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto& state = S();
        if (!FoodCard::WantsPreview(mapper) || !state.armed || !player || !player->GetParentCell() || player->IsDead()) {
            FoodCard::Clear(world);
            return;
        }
        // Re-evaluate the environment on copies without advancing the clock
        // or applying effects while the inventory has the game paused.
        const auto harvest = Reader::Get().Harvest(player, mapper);
        auto cells = state.cells;
        const auto assembled = Mapper::Assemble(harvest, state.player, cells, 0.0f, mapper, config.Thermal(), true);
        PublishFoodCard(world, assembled, harvest, mapper);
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
