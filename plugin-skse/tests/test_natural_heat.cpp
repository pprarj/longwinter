#include "TestFramework.h"

#include "Apply/Consequences.h"
#include "Apply/Faint.h"
#include "Apply/FollowerConsequences.h"
#include "Apply/NpcConsequences.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/Ini.h"

#include <cstdio>
#include <utility>

namespace
{
    namespace A = Longwinter::Apply;
    namespace E = Longwinter::Engine::Thermal;
    namespace M = Longwinter::Mapper;

    const M::MapperParams kMapper;
    const E::ThermalParams kThermal;

    M::Harvest Traveler(M::CellSnapshot cell, const char* race, bool fur)
    {
        M::Harvest harvest;
        harvest.cell = std::move(cell);
        harvest.race_editor_id = race;
        for (const std::uint32_t slot : { M::Slot::kBody, M::Slot::kHead, M::Slot::kHands, M::Slot::kFeet }) {
            M::ClothingPiece item;
            item.slot_mask = slot;
            item.armor_class = fur ? M::ArmorClass::Light : M::ArmorClass::Clothing;
            if (fur) {
                item.keyword_editor_ids = { "ArmorMaterialHide" };
            }
            harvest.clothing.push_back(std::move(item));
        }
        return harvest;
    }

    M::CellSnapshot Springs()
    {
        const auto region = M::CombineRegionWeather({
            { .volcanic = true }, { .volcanic = true }, { true, 65, 1000.0f, 67.0f }
        });
        M::CellSnapshot cell;
        cell.cell_id = 0xBA43;
        cell.volcanic_region = region.volcanic;
        cell.volcanic_water = true;
        cell.water_type_id = 0x0713C4;
        cell.has_region_weather = region.has;
        cell.region_snow_share = region.snow;
        cell.region_override = region.from_override;
        cell.weather_pleasant = true;
        cell.weather_wind_speed = 0.098f;
        cell.has_ground_snow = true;
        cell.ground_snow = 0.0f;
        return cell;
    }

    M::CellSnapshot Mine(std::uint32_t id, bool selected)
    {
        M::CellSnapshot cell;
        cell.cell_id = id;
        cell.interior = true;
        cell.hot_mine = selected;
        cell.location_chain = {{ "LocTypeMine" }};
        return cell;
    }

    struct Run
    {
        float first_body = 0.0f;
        float settled = 0.0f;
        float seconds_to_90 = -1.0f;
        bool faint = false;
        M::ActorThermalState state;
    };

    Run Measure(const char* label, const M::Harvest& harvest, M::ActorThermalState state = {},
        const M::MapperParams& mapper = kMapper)
    {
        M::CellTemperatureState cells;
        const float dt = kThermal.tique_segundos;
        const auto first = M::Assemble(harvest, state, cells, dt, mapper, kThermal);
        const auto first_body = E::Tick(first.input, kThermal);
        const auto projected = M::ProjectSettled(first.input, first_body, kThermal);
        Run run{ first_body.body_temp, projected.body_temp, -1.0f, false, state };
        A::ConsequenceState consequences;
        A::ConsequenceInput context;
        context.difficulty = first.input.difficulty;
        context.delta_seconds = dt;
        for (int tick = 1; tick <= 1200; ++tick) {
            const auto assembled = M::Assemble(harvest, run.state, cells, dt, mapper, kThermal);
            const auto body = E::Tick(assembled.input, kThermal);
            run.state = M::Advance(assembled, body);
            const auto result = A::Evaluate(body, context, {}, consequences);
            LW_CHECK(!result.kill); // Intermediario
            if (body.body_temp >= 90.0f) {
                run.seconds_to_90 = tick * dt;
                run.faint = result.faint;
                break;
            }
        }
        std::printf("NATURAL-HEAT %s,derived=%.2f,place=%.2f,exposure=%.2f,effective=%.2f,insulation=%.2f,first=%.2f,projected=%.2f,seconds_to_90=%.0f,end=%.2f,faint=%d\n",
            label, first.cell.ambient_temp, first.place_ambient, first.input.ambient_temp,
            E::EffectiveEnvironment(first.input, kThermal), first.input.clothing_insulation,
            run.first_body, run.settled, run.seconds_to_90, run.state.body_temp, run.faint);
        return run;
    }
}

LW_TEST(NaturalHeat_SelectedMines_Clothing_CoolingAndConsequences)
{
    M::ActorThermalState comfort;
    comfort.body_temp = 35.0f;
    for (const auto id : { 0x016200u, 0x0151F3u, 0x013901u }) {
        const auto cell = Mine(id, true);
        const auto climate = M::DeriveCellClimate(cell, kMapper);
        LW_CHECK(climate.source == M::CellSource::InteriorHotMine);
        LW_CHECK_NEAR(climate.ambient_temp, 76.0f, 0.01f);
        LW_CHECK_NEAR(climate.wind_raw, 0.0f, 0.01f);
    }
    const auto cell = Mine(0x016200u, true);
    const auto fur = Measure("hot mine Nord Fur", Traveler(cell, "NordRace", true), comfort);
    const auto redguard = Measure("hot mine Redguard Fur", Traveler(cell, "RedguardRace", true), comfort);
    const auto light = Measure("hot mine Nord clothing", Traveler(cell, "NordRace", false), comfort);
    const auto light_redguard = Measure("hot mine Redguard clothing", Traveler(cell, "RedguardRace", false), comfort);
    LW_CHECK(fur.faint && redguard.faint && !light.faint && !light_redguard.faint);
    LW_CHECK(fur.first_body > 35.0f && fur.first_body < 90.0f && fur.seconds_to_90 >= 30.0f);
    M::MapperParams trial = kMapper;
    trial.interior_mina_quente = 74.0f;
    const auto trial_redguard = Measure("hot mine Redguard Fur +74", Traveler(cell, "RedguardRace", true), comfort, trial);
    LW_CHECK(!trial_redguard.faint && redguard.settled > trial_redguard.settled);

    auto exit = Springs();
    exit.cell_id = 0xBA22;
    exit.volcanic_water = false;
    exit.water_type_id = 0;
    const auto left = Measure("after mine exit to volcanic air", Traveler(exit, "NordRace", true), fur.state);
    LW_CHECK(left.first_body < fur.state.body_temp && left.state.body_temp < 90.0f);
    const auto common = Mine(0x02C778u, false); // DawnstarIronBreakerMine
    const auto iron_breaker = Measure("ordinary mine Iron-Breaker", Traveler(common, "NordRace", true), comfort);
    LW_CHECK_NEAR(M::DeriveCellClimate(common, kMapper).ambient_temp, -15.0f, 0.01f);
    LW_CHECK(!iron_breaker.faint && iron_breaker.settled < 0.0f);

    E::ThermalOutput output;
    output.body_temp = 92.0f;
    output.stage = E::Stage::Desmaio;
    A::ConsequenceInput context;
    context.difficulty = E::Difficulty::Realista;
    A::ConsequenceState state;
    A::ConsequenceParams parameters;
    parameters.npc_ligado = true;
    parameters.calor_letal_ligado = true;
    context.rescue_before_death = true;
    const auto lethal = A::Evaluate(output, context, parameters, state);
    LW_CHECK(lethal.faint && lethal.faint_lethal && !lethal.kill);
    context.rescue_before_death = false;
    LW_CHECK(A::Evaluate(output, context, parameters, state).kill);
    LW_CHECK(!A::EvaluateNpc(output, context, parameters).kill);
    LW_CHECK(!A::EvaluateFollower(output, context, parameters, state).consequences.kill);
    A::FaintWorld world;
    world.side = A::FaintSide::Calor;
    world.interior = true;
    world.exit_m = 50.0f;
    A::FaintOutcome destination = A::FaintOutcome::Saida;
    float distance = -1.0f;
    LW_CHECK(A::HeatDestination(world, parameters, destination, distance));
    LW_CHECK(destination == A::FaintOutcome::Saida);
    LW_CHECK_NEAR(distance, 50.0f, 0.01f);
}

LW_TEST(NaturalHeat_Eastmarch_DayNightOverlapAndBoundaries)
{
    auto springs = Springs();
    LW_CHECK(springs.region_override);
    LW_CHECK_NEAR(springs.region_snow_share, 0.067f, 0.0001f);
    const auto climate = M::DeriveCellClimate(springs, kMapper);
    LW_CHECK_NEAR(climate.volcanic_region_heat, 34.0f, 0.01f);
    LW_CHECK_NEAR(climate.hot_spring_heat, kMapper.calor_termas, 0.01f);
    M::ActorThermalState comfort;
    comfort.body_temp = 35.0f;
    const auto north = Measure("BA43 noon Nord Fur", Traveler(springs, "NordRace", true), comfort);
    const auto redguard = Measure("BA43 noon Redguard Fur", Traveler(springs, "RedguardRace", true), comfort);
    const auto light = Measure("BA43 noon Nord clothing", Traveler(springs, "NordRace", false), comfort);
    const auto light_redguard = Measure("BA43 noon Redguard clothing", Traveler(springs, "RedguardRace", false), comfort);
    LW_CHECK(north.faint && redguard.faint && !light.faint && !light_redguard.faint);
    M::MapperParams trial = kMapper;
    trial.calor_termas = 24.0f;
    const auto trial_nord = Measure("BA43 noon Nord Fur +24", Traveler(springs, "NordRace", true), comfort, trial);
    const auto trial_redguard = Measure("BA43 noon Redguard Fur +24", Traveler(springs, "RedguardRace", true), comfort, trial);
    LW_CHECK(north.settled > trial_nord.settled && !trial_redguard.faint);
    springs.game_hour = 23.35f;
    const auto night = Measure("BA43 clear night Nord Fur", Traveler(springs, "NordRace", true), comfort);
    LW_CHECK(!night.faint && night.settled < north.settled);
    springs.game_hour = 12.0f;
    auto border = springs;
    border.cell_id = 0xBA22;
    border.volcanic_water = false;
    border.water_type_id = 0;
    const auto dry_region = Measure("BA22 noon Nord Fur", Traveler(border, "NordRace", true), comfort);
    border.volcanic_region = false;
    const auto ordinary = Measure("ordinary air same weather Nord Fur", Traveler(border, "NordRace", true), comfort);
    LW_CHECK(!dry_region.faint && !ordinary.faint && ordinary.settled < dry_region.settled);

    springs.ground_snow = 0.45f;
    M::CellTemperatureState cells;
    const auto snow = M::Assemble(Traveler(springs, "NordRace", true), comfort, cells, 3.0f, kMapper, kThermal);
    LW_CHECK_NEAR(snow.cell.ambient_temp, climate.ambient_temp, 0.01f);
    LW_CHECK(snow.place_ambient < snow.cell.ambient_temp);
    LW_CHECK_NEAR(snow.input.ambient_temp, snow.place_ambient, 0.01f);
    std::printf("NATURAL-HEAT BA43 ground snow 0.45,derived=%.2f,place=%.2f\n", snow.cell.ambient_temp, snow.place_ambient);
}

LW_TEST(NaturalHeat_WaterAndHearthControls)
{
    auto harvest = Traveler(Springs(), "NordRace", true);
    harvest.activity.swimming = true;
    harvest.near_water = true;
    harvest.water_depth = 120.0f;
    M::CellTemperatureState cells;
    auto swim = M::Assemble(harvest, {}, cells, 3.0f, kMapper, kThermal);
    LW_CHECK(swim.water_temperature_limit.has_value());
    LW_CHECK_NEAR(swim.input.ambient_temp, 35.0f, 0.01f);
    LW_CHECK_NEAR(swim.input.wind_raw, 0.0f, 0.01f);
    LW_CHECK(swim.input.wetness > 0.0f);
    M::ActorThermalState wet;
    wet.wetness = 0.8f;
    wet.water_share = swim.water_share;
    harvest.activity.swimming = false;
    harvest.water_depth = 0.0f;
    const auto shore = M::Assemble(harvest, wet, cells, 3.0f, kMapper, kThermal);
    LW_CHECK_NEAR(shore.input.ambient_temp, 35.0f, 0.01f);
    LW_CHECK(shore.input.wetness > 0.5f && shore.input.wind_raw < 0.0f);
    harvest.near_water = false;
    LW_CHECK(!M::Assemble(harvest, wet, cells, 3.0f, kMapper, kThermal).water_temperature_limit);
    harvest.cell = {};
    harvest.cell.has_region_weather = true;
    harvest.cell.region_snow_share = 0.99f;
    harvest.cell.world_y = 60000.0f;
    harvest.activity.swimming = true;
    const auto cold = M::Assemble(harvest, {}, cells, 3.0f, kMapper, kThermal);
    LW_CHECK(cold.water_temperature_limit && *cold.water_temperature_limit < 0.0f);
    LW_CHECK(cold.input.ambient_temp < 0.0f && cold.input.wetness > 0.0f);
    std::printf("NATURAL-HEAT water,swim=%.2f,shore=%.2f,cold_limit=%.2f,cold_exposure=%.2f\n",
        swim.input.ambient_temp, shore.input.ambient_temp, cold.water_temperature_limit.value_or(0.0f), cold.input.ambient_temp);

    M::CellSnapshot inn;
    inn.cell_id = 0x013814;
    inn.interior = true;
    inn.location_chain = {{ "LocTypeInn" }};
    const auto hearth = M::Assemble(Traveler(inn, "NordRace", true), {}, cells, 3.0f, kMapper, kThermal);
    LW_CHECK_NEAR(hearth.cell.ambient_temp, 0.0f, 0.01f);
    const float saturated = E::FireWarmth(10000.0f, hearth.place_ambient, kThermal);
    LW_CHECK_NEAR(saturated, 36.0f, 0.01f);
    std::printf("NATURAL-HEAT Frozen Hearth default,base=%.2f,fire_cap=%.2f\n", hearth.place_ambient, saturated);
    auto by_fire = Traveler(inn, "NordRace", true);
    by_fire.heat = {{ M::HeatTier::Medium, 113.0f }, { M::HeatTier::Medium, 113.0f }, { M::HeatTier::Medium, 113.0f }};
    const auto heated = Measure("Frozen Hearth default with sources", by_fire);
    LW_CHECK(!heated.faint && heated.settled <= 45.01f);
}

LW_TEST(NaturalHeat_Ini_ValuesAndDefaults)
{
    M::MapperParams mapper;
    E::ThermalParams thermal;
    A::ConsequenceParams consequence;
    M::DebugFlags debug;
    A::VisualParams visual;
    LW_CHECK_NEAR(mapper.interior_mina_quente, 76.0f, 0.01f);
    LW_CHECK_NEAR(mapper.calor_regiao_vulcanica, 34.0f, 0.01f);
    LW_CHECK_NEAR(mapper.calor_termas, 30.0f, 0.01f);
    LW_CHECK_NEAR(mapper.agua_vulcanica, 35.0f, 0.01f);
    const auto ini = M::Ini::Parse("[Celula]\nfInteriorMinaQuente=72\nfCalorRegiaoVulcanica=33\n"
        "fCalorTermas=29\nfAguaVulcanica=37\n");
    const auto applied = M::ApplyIni(ini, mapper, thermal, consequence, debug, visual);
    LW_CHECK_EQ(applied.applied, 4);
    LW_CHECK_NEAR(M::DeriveCellClimate(Mine(0x016200, true), mapper).ambient_temp, 72.0f, 0.01f);
    auto harvest = Traveler(Springs(), "NordRace", true);
    harvest.activity.swimming = true;
    M::CellTemperatureState cells;
    const auto swim = M::Assemble(harvest, {}, cells, 3.0f, mapper, thermal);
    LW_CHECK_NEAR(swim.cell.volcanic_region_heat, 33.0f, 0.01f);
    LW_CHECK_NEAR(swim.cell.hot_spring_heat, 29.0f, 0.01f);
    LW_CHECK_NEAR(swim.input.ambient_temp, 37.0f, 0.01f);
}
