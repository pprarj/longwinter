#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/Ini.h"

#include <array>
#include <cstdio>
#include <string_view>

#ifndef LW_BENCH_BASELINE
#include "TestFramework.h"
#endif

namespace
{
    namespace E = Longwinter::Engine::Thermal;
    namespace M = Longwinter::Mapper;

    struct Case
    {
        const char* name;
        bool rain = false;
        bool swimming = false;
        bool after_swim = false;
        bool beside_water = false;
        bool interior = false;
        bool hot = false;
        bool storm = false;
        bool already_wet = false;
        bool wading = false;
    };

    struct Sample
    {
        float body, wet, water, ambient, insulation, evaporation, target;
        int stage;
    };

    struct Trace
    {
        std::array<Sample, 6> points{};
        std::array<int, 4> crossed{};
    };

    constexpr std::array kSeconds{ 3, 30, 60, 120, 180, 300 };
    constexpr std::array kBorders{ -25.0f, -50.0f, -70.0f, -90.0f };
    constexpr Case kDry{ "dry" };
    constexpr Case kRain{ .name = "rain", .rain = true };
    constexpr Case kSoakedRain{ .name = "soaked_rain", .rain = true, .already_wet = true };
    constexpr Case kRainBank{ .name = "rain_bank", .rain = true, .beside_water = true, .already_wet = true };
    constexpr Case kWade{ .name = "wade", .beside_water = true, .already_wet = true, .wading = true };
    constexpr Case kOcean{ .name = "swim", .swimming = true, .beside_water = true };
    constexpr Case kMargin{ .name = "shore", .after_swim = true, .beside_water = true };
    constexpr Case kPostSwim{ .name = "post_swim", .after_swim = true };
    constexpr Case kInside{ .name = "inside", .after_swim = true, .interior = true };
    constexpr Case kHot{ .name = "warm", .hot = true };
    constexpr Case kStorm{ .name = "storm", .storm = true };

    M::Harvest Fixture(Case scenario, bool bundled)
    {
        M::Harvest h;
        h.race_editor_id = "BretonRace";
        h.cell.has_region_weather = true;
        h.cell.region_snow_share = scenario.hot ? 0.0f : 0.58f;
        h.cell.weather_wind_speed = 0.37f;
        h.cell.game_hour = 2.0f;
        h.cell.weather_rain = scenario.rain;
        h.cell.weather_snow = scenario.storm;
        h.cell.weather_pleasant = scenario.hot;
        h.cell.has_ground_snow = scenario.storm;
        h.cell.ground_snow = scenario.storm ? 1.0f : 0.0f;
        h.cell.interior = scenario.interior;
        h.cell.volcanic_region = scenario.hot;
        h.cell.world_y = scenario.swimming || scenario.beside_water ? 120000.0f : 60000.0f;
        h.cell.has_sea = scenario.swimming || scenario.beside_water;
        h.cell.sea_share = h.cell.has_sea ? 0.8f : 0.0f;
        h.near_water = scenario.beside_water;
        h.activity.swimming = scenario.swimming;
        h.is_swimming = scenario.swimming;
        h.water_depth = scenario.swimming ? 250.0f : (scenario.wading ? 70.0f : 0.0f);
        if (bundled) {
            for (const auto slot : { M::Slot::kHead, M::Slot::kBody, M::Slot::kHands, M::Slot::kFeet }) {
                h.clothing.push_back({ { "ArmorMaterialHide" }, M::ArmorClass::Light, slot });
            }
        } else {
            h.clothing.push_back({ { "ClothingBody", "VendorItemClothing" }, M::ArmorClass::Clothing, M::Slot::kBody });
        }
        return h;
    }

    Trace Run(Case scenario, bool bundled, int level)
    {
        const auto harvest = Fixture(scenario, bundled);
        E::ThermalParams thermal;
        M::MapperParams mapper;
        mapper.nivel = level;
        M::CellTemperatureState cells;
        M::ActorThermalState actor;
        if (scenario.after_swim) {
            actor.body_temp = -30.0f;
            actor.wetness = 1.0f;
            actor.water_share = 1.0f;
        } else if (scenario.already_wet) {
            actor.wetness = scenario.wading ? 0.55f : 0.93f;
        }
        Trace trace;
        std::size_t next = 0;
        for (int seconds = 3; seconds <= kSeconds.back(); seconds += 3) {
            const auto a = M::Assemble(harvest, actor, cells, 3.0f, mapper, thermal);
            const auto out = E::Tick(a.input, thermal);
            actor = M::Advance(a, out);
            if (seconds == kSeconds[next]) {
                const auto settled = M::ProjectSettled(a.input, out, thermal);
                trace.points[next++] = { out.body_temp, actor.wetness, actor.water_share, a.input.ambient_temp,
                    a.input.clothing_insulation, out.evaporative_cost, settled.body_temp, static_cast<int>(out.stage) };
            }
            for (std::size_t i = 0; i < kBorders.size(); ++i) {
                if (!trace.crossed[i] && out.body_temp <= kBorders[i]) {
                    trace.crossed[i] = seconds;
                }
            }
        }
        return trace;
    }

    void Report()
    {
        for (const auto scenario : { kDry, kRain, kSoakedRain, kRainBank, kOcean, kWade, kMargin, kPostSwim, kInside, kHot, kStorm }) {
            for (const int level : { 0, 1, 2 }) {
                for (const bool bundled : { false, true }) {
                    const Trace run = Run(scenario, bundled, level);
                    std::printf("T101_TIME %s %d %d %d %d %d %d\n", scenario.name, level, bundled,
                        run.crossed[0], run.crossed[1], run.crossed[2], run.crossed[3]);
                    for (std::size_t i = 0; i < kSeconds.size(); ++i) {
                        const auto& p = run.points[i];
                        std::printf("T101_BODY %s %d %d %d %.6f %.6f %.6f %.6f %.6f %.6f %.6f %d\n",
                            scenario.name, level, bundled, kSeconds[i], p.body, p.wet, p.water, p.ambient,
                            p.insulation, p.evaporation, p.target, p.stage);
                    }
                }
            }
        }
    }
}

#ifdef LW_BENCH_BASELINE
int main()
{
    Report();
}
#else
LW_TEST(Release101_LandColdAndWaterOriginThroughAssemble)
{
    const auto dry = Run(kDry, false, 2);
    const auto wet = Run(kRain, false, 2);
    const auto intermediate = Run(kRain, false, 1);
    const auto swim = Run(kOcean, true, 2);
    const auto out = Run(kPostSwim, true, 2);
    const auto rain_only = Run(kSoakedRain, true, 2);
    const auto bank = Run(kRainBank, true, 2);
    const auto wade = Run(kWade, true, 2);
    LW_CHECK(wet.points[4].body < dry.points[4].body);
    LW_CHECK(wet.points[4].body < intermediate.points[4].body);
    LW_CHECK_NEAR(swim.points[0].water, 1.0f, 1.0e-6);
    LW_CHECK_NEAR(out.points[0].water, 1.0f, 1.0e-6);
    LW_CHECK_NEAR(rain_only.points[0].water, 0.0f, 1.0e-6);
    LW_CHECK_NEAR(bank.points[0].water, 0.0f, 1.0e-6);
    LW_CHECK(bank.points[0].ambient > wade.points[0].ambient);
    LW_CHECK(wade.points[0].water > 0.0f && wade.points[0].water < 1.0f);
    LW_CHECK(swim.crossed[2] > 0 && swim.crossed[2] <= 60);
    Report();
}

LW_TEST(Release101_DiagnosticKeyRequiresExplicitOptIn)
{
    M::MapperParams mapper;
    E::ThermalParams thermal;
    Longwinter::Apply::ConsequenceParams consequences;
    Longwinter::Apply::VisualParams visual;
    M::DebugFlags debug;
    const auto apply = [&](std::string_view source) {
        M::ApplyIni(M::Ini::Parse(source), mapper, thermal, consequences, debug, visual);
    };
    apply("[Debug]\nbDumpTick=1\n");
    LW_CHECK(debug.dump_tick && !debug.thermal_reading_key);
    apply("[Debug]\nbThermalReadingKey=1\n");
    LW_CHECK(debug.thermal_reading_key);
    apply("[Debug]\nbThermalReadingKey=0\n");
    LW_CHECK(!debug.thermal_reading_key);
}
#endif
