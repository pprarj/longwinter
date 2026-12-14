// test_mapper_heat_ini.cpp
// Fase 2, Etapa A - a semente de calor (origem, contagem, D-3), a conversao
// de distancia (D016), o .ini, e o encanamento inteiro (Assemble).

#include "TestFramework.h"

#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/Clothing.h"
#include "Mapper/Dump.h"
#include "Mapper/HeatSeed.h"
#include "Mapper/Ini.h"

#include <cmath>
#include <cstring>
#include <fstream>
#include <type_traits>
#include <set>
#include <string>
#include <utility>

using namespace Longwinter::Mapper;
using namespace Longwinter::Engine::Thermal;

// A semente conferida elemento a elemento contra as FormLists do Campfire
// (houseCARL, 2026-09-24): 26 Large, 20 Medium, 4 Small, 10 Other -- Large ja inclui forjas, sem alias extra.
// D167: the smelter moved from Medium to Large - 27 and 19.
LW_TEST(Mapper_HeatSeed_CountsPerTier_MatchCampfireLists)
{
    int counts[4]{};
    for (const auto& entry : HeatSeed()) {
        ++counts[static_cast<int>(entry.tier)];
    }
    LW_CHECK_EQ(counts[static_cast<int>(HeatTier::Large)], 27);
    LW_CHECK_EQ(counts[static_cast<int>(HeatTier::Medium)], 19);
    LW_CHECK_EQ(counts[static_cast<int>(HeatTier::Small)], 4);
    LW_CHECK_EQ(counts[static_cast<int>(HeatTier::Other)], 10);
}

// D-3: nenhuma entrada aponta para o Campfire, e nenhuma se repete.
LW_TEST(Mapper_HeatSeed_NoCampfireDependency_NoDuplicates)
{
    std::set<std::pair<std::uint32_t, std::string_view>> seen;
    for (const auto& entry : HeatSeed()) {
        LW_CHECK(entry.plugin != "Campfire.esm");
        LW_CHECK(entry.local_form_id <= 0xFFFFFF);
        LW_CHECK(seen.insert({ entry.local_form_id, entry.plugin }).second);
    }
}

// D016: 70 unidades = 1 metro; alem do raio, fora.
LW_TEST(Mapper_Heat_UnitsToMeters_AndRadius)
{
    MapperParams params;
    const auto sources = BuildHeatSources({
                                              { HeatTier::Large, 70.0f * 2.0f },
                                              { HeatTier::Small, 70.0f * (params.raio_busca_metros + 1.0f) },
                                              { HeatTier::Medium, std::nanf("") },
                                          },
        params);
    LW_CHECK_EQ(sources.size(), static_cast<std::size_t>(1));
    LW_CHECK_NEAR(sources[0].distance, 2.0, 1e-4);
    LW_CHECK_NEAR(sources[0].output, params.calor_grande, 1e-6);
}

// The falloff is quadratic, output / (1 + 0.125 * d2), in meters. The
// expected values are worked by hand from that formula - not what the code
// prints: a Medium at 2.70 m, 10.08 m and 13.7 m, and the Large at 1.5 m.
// At 10 m a source keeps 1/13.5 of its output.
LW_TEST(Mapper_Heat_QuadraticFalloff)
{
    MapperParams params;
    ThermalParams thermal;
    const auto at = [&](HeatTier tier, float meters) {
        return SumHeatSources(BuildHeatSources({ { tier, 70.0f * meters } }, params), thermal);
    };
    LW_CHECK_NEAR(at(HeatTier::Medium, 0.0f), 40.0, 1e-4);
    LW_CHECK_NEAR(at(HeatTier::Medium, 2.70f), 20.93, 0.01);
    LW_CHECK_NEAR(at(HeatTier::Medium, 10.08f), 2.92, 0.01);
    LW_CHECK_NEAR(at(HeatTier::Medium, 13.7f), 1.64, 0.01);
    LW_CHECK_NEAR(at(HeatTier::Large, 1.5f), 46.83, 0.01);
    LW_CHECK_NEAR(at(HeatTier::Medium, 10.0f), 40.0 / 13.5, 1e-3);
}

namespace
{
    const ThermalParams kRainThermal{};
    const MapperParams kRainMapper = [] {
        MapperParams params;
        params.nivel = 2;
        return params;
    }();

    Harvest RainAtFire()
    {
        Harvest harvest;
        harvest.is_player = true;
        harvest.cell.weather_rain = true;
        harvest.cell.weather_wind_speed = 41.18f / kRainMapper.vento_max;
        harvest.heat.push_back({ HeatTier::Large, 2.81f * kUnitsPerMeter });
        auto& clothes = harvest.clothing.emplace_back();
        clothes.slot_mask = Slot::kHead | Slot::kBody | Slot::kHands | Slot::kFeet;
        clothes.personal = ClothingOverride{ ClothingMaterial::Custom, ClothingCloak::Automatic, { 22.1f, 0.38f, 0.0f } };
        return harvest;
    }

    Assembled RainTick(const Harvest& harvest, float water_share = 0.0f, float air = -22.76f, float body = -33.0f)
    {
        ActorThermalState state;
        state.body_temp = body;
        state.exposure_debt = 22.0f;
        state.frostbite_marker = true;
        state.wetness = 1.0f;
        state.rain_seconds = kRainMapper.chuva_amena_minutos * 60.0f;
        state.water_share = water_share;
        CellTemperatureState cells;
        // Pin the settled air read in the log before Assemble reads this cell.
        cells.BeginTick();
        cells.Update(harvest.cell.cell_id, air, 3.0f, kRainMapper);
        return Assemble(harvest, state, cells, 3.0f, kRainMapper, kRainThermal);
    }

    ThermalOutput WithoutRainFire(ThermalInput input)
    {
        input.exposed_to_land_rain = false;
        return Tick(input, kRainThermal);
    }

    ThermalInput WithoutRainRadiance(ThermalInput input)
    {
        for (auto& source : input.heat_sources) {
            source.radiant_in_rain = false;
        }
        for (auto& source : input.external_fire_sources) {
            source.radiant_in_rain = false;
        }
        return input;
    }
}

LW_TEST(Mapper_Heat_RainAtGiantFire_ReplayAndWetness)
{
    auto harvest = RainAtFire();
    const Assembled with = RainTick(harvest);
    harvest.is_player = false;
    const Assembled without = RainTick(harvest);
    const auto stabilized = Tick(WithoutRainRadiance(with.input), kRainThermal);
    const auto baseline = Tick(without.input, kRainThermal);

    LW_CHECK(with.input.difficulty == Difficulty::Realista && with.input.exposed_to_land_rain);
    LW_CHECK_NEAR(with.input.ambient_temp, -22.76f, 1e-4f);
    LW_CHECK_NEAR(with.input.wind_raw, -41.18f, 1e-4f);
    LW_CHECK_NEAR(with.input.clothing_insulation, 22.1f, 1e-4f);
    LW_CHECK_NEAR(with.input.clothing_sealing, 0.38f, 1e-5f);
    LW_CHECK(baseline.body_temp < -33.0f);
    LW_CHECK_EQ(stabilized.body_temp, -33.0f);
    LW_CHECK_EQ(stabilized.fire_rain_protection, 1.0f);
    LW_CHECK(FormatTickDump(harvest, with, stabilized).find("fire_rain_protection=1.000") != std::string::npos);
    LW_CHECK_EQ(stabilized.exposure_debt, 22.0f);
    LW_CHECK(stabilized.frostbite_marker);

    LW_CHECK_EQ(EnvironmentalFireHeat(with.input, kRainThermal), EnvironmentalFireHeat(without.input, kRainThermal));
    LW_CHECK_EQ(EffectiveEnvironment(with.input, kRainThermal), EffectiveEnvironment(without.input, kRainThermal));
    LW_CHECK_EQ(with.thermometer_ambient, without.thermometer_ambient);
    LW_CHECK_EQ(with.input.wetness, without.input.wetness);
    LW_CHECK_EQ(with.water_share, without.water_share);
    LW_CHECK_EQ(with.rain_seconds, without.rain_seconds);
    LW_CHECK(with.wet.wetting > 0.0f && with.wet.drying_held);
    LW_CHECK_EQ(with.wet.wetting, without.wet.wetting);
    LW_CHECK_EQ(with.wet.drying, without.wet.drying);
    LW_CHECK_EQ(with.wet.evaporation, without.wet.evaporation);
}

LW_TEST(Mapper_Heat_RainProtectionFallsContinuouslyAndNeverStacks)
{
    auto harvest = RainAtFire();
    const auto sample = [&](HeatTier tier, float meters) {
        harvest.heat = { { tier, meters * kUnitsPerMeter } };
        return WithoutRainRadiance(RainTick(harvest).input);
    };
    for (const auto& [tier, expected] : { std::pair{ HeatTier::Medium, 0.5f }, std::pair{ HeatTier::Small, 0.25f } }) {
        const auto input = sample(tier, 1.46f);
        const auto baseline = WithoutRainFire(input);
        const auto protected_tick = Tick(input, kRainThermal);
        LW_CHECK_EQ(protected_tick.fire_rain_protection, expected);
        LW_CHECK(protected_tick.body_temp > baseline.body_temp && protected_tick.body_temp < input.prev_body_temp);
    }
    LW_CHECK_EQ(Tick(sample(HeatTier::Large, 3.0f), kRainThermal).fire_rain_protection, 1.0f);
    float last = 1.0f;
    for (const float distance : { 3.1f, 4.0f, 4.5f, 5.0f, 5.9f, 6.0f, 8.0f }) {
        const auto input = sample(HeatTier::Large, distance);
        const auto out = Tick(input, kRainThermal);
        LW_CHECK(out.fire_rain_protection <= last);
        if (distance < 6.0f) {
            LW_CHECK(out.fire_rain_protection > 0.0f && out.fire_rain_protection < last);
        } else {
            LW_CHECK_EQ(out.fire_rain_protection, 0.0f);
            LW_CHECK_EQ(out.body_temp, WithoutRainFire(input).body_temp);
        }
        last = out.fire_rain_protection;
    }
    LW_CHECK_NEAR(Tick(sample(HeatTier::Large, 4.5f), kRainThermal).fire_rain_protection, 0.5f, 1e-6f);
    LW_CHECK(Tick(sample(HeatTier::Large, 3.01f), kRainThermal).fire_rain_protection > 0.999f);
    LW_CHECK(Tick(sample(HeatTier::Large, 5.99f), kRainThermal).fire_rain_protection < 0.001f);

    harvest.heat = { { HeatTier::Medium, 1.46f * kUnitsPerMeter }, { HeatTier::Medium, 1.46f * kUnitsPerMeter } };
    harvest.external_fires = { { HeatTier::Small, 1.46f * kUnitsPerMeter }, { HeatTier::Medium, 1.46f * kUnitsPerMeter } };
    auto crowded = RainTick(harvest).input;
    // Keep the total heating low enough that this still takes the cooling path.
    for (auto& source : crowded.heat_sources) {
        source.output = 5.0f;
    }
    for (auto& source : crowded.external_fire_sources) {
        source.output = 5.0f;
    }
    LW_CHECK_EQ(Tick(crowded, kRainThermal).fire_rain_protection, 0.5f);
    harvest.external_fires = { { HeatTier::Large, 2.81f * kUnitsPerMeter } };
    harvest.heat.clear();
    LW_CHECK_EQ(Tick(WithoutRainRadiance(RainTick(harvest).input), kRainThermal).fire_rain_protection, 1.0f);
}

LW_TEST(Mapper_Heat_RainProtectionExcludesDrySnowCoveredAndWater)
{
    const auto unchanged = [](const Harvest& harvest, float water_share = 0.0f) {
        const auto input = RainTick(harvest, water_share).input;
        LW_CHECK(!input.exposed_to_land_rain);
        LW_CHECK_EQ(Tick(input, kRainThermal).body_temp, WithoutRainFire(input).body_temp);
    };
    auto harvest = RainAtFire();
    harvest.cell.weather_rain = false;
    unchanged(harvest);
    harvest.cell.weather_snow = true;
    unchanged(harvest);
    harvest = RainAtFire();
    harvest.cell.interior = true;
    unchanged(harvest);
    harvest = RainAtFire();
    harvest.shelters.push_back({ { ShelterGrade::Avancada, ShelterMaterial::Forrada }, 0.0f });
    unchanged(harvest);
    harvest = RainAtFire();
    harvest.external_cold_tent.grade = ShelterGrade::Basica;
    unchanged(harvest);
    harvest = RainAtFire();
    harvest.activity.swimming = true;
    unchanged(harvest);
    harvest = RainAtFire();
    harvest.water_depth = kUnitsPerMeter;
    unchanged(harvest);
    harvest = RainAtFire();
    harvest.near_water = true;
    unchanged(harvest, 1.0f);
    LW_CHECK(RainTick(harvest).input.exposed_to_land_rain); // dry shore during rain
    harvest.perk.rainwise = 1.0f;
    unchanged(harvest);
}

LW_TEST(Mapper_Heat_RainWithoutEligibleFireAndWhenAlreadyWarming)
{
    const auto unchanged = [](const ThermalInput& input) {
        const auto out = Tick(input, kRainThermal);
        LW_CHECK_EQ(out.fire_rain_protection, 0.0f);
        LW_CHECK_EQ(out.body_temp, WithoutRainFire(input).body_temp);
        return out.body_temp;
    };
    const auto harvest = RainAtFire();
    auto input = RainTick(harvest).input;
    input.heat_sources.clear();
    LW_CHECK(unchanged(input) < input.prev_body_temp);
    input.heat_sources = BuildHeatSources({ { HeatTier::Other, 0.0f } }, kRainMapper);
    unchanged(input);
    input.heat_sources = BuildHeatSources(harvest.heat, kRainMapper);
    input.heat_sources[0].output = 0.0f;
    unchanged(input);
    input = RainTick(harvest).input;
    input.ambient_temp = 16.82f;
    LW_CHECK(unchanged(input) > input.prev_body_temp);
    input = RainTick(harvest).input;
    input.prev_body_temp = 68.0f;
    LW_CHECK(unchanged(input) < input.prev_body_temp);
}

LW_TEST(Mapper_Heat_LargeFireWarmsInRainAtThreeMeters)
{
    auto harvest = RainAtFire();
    harvest.perk.rainwise = kRainMapper.perk_rainwise;
    for (const float distance : { 2.50f, 2.75f, 3.00f }) {
        harvest.heat = { { HeatTier::Large, distance * kUnitsPerMeter } };
        const auto assembled = RainTick(harvest, 0.0f, -24.6f, -35.86f);
        const auto& input = assembled.input;
        const auto old = Tick(WithoutRainRadiance(input), kRainThermal);
        const auto current = Tick(input, kRainThermal);
        const auto settled = ProjectSettled(input, current, kRainThermal);
        LW_CHECK_EQ(old.body_temp, input.prev_body_temp);
        LW_CHECK_EQ(old.fire_rain_protection, 1.0f);
        LW_CHECK(current.fire_rain_warmth > 0.0f);
        const float gain = current.body_temp - input.prev_body_temp;
        LW_CHECK(gain > 0.10f && gain < 0.60f);
        LW_CHECK(settled.body_temp > current.body_temp && settled.body_temp <= -25.0f);
        LW_CHECK_EQ(current.fire_rain_protection, 0.0f);
        LW_CHECK_EQ(current.exposure_debt, old.exposure_debt);
        LW_CHECK_EQ(assembled.input.wetness, 1.0f);
        LW_CHECK(assembled.wet.wetting > 0.0f && assembled.wet.drying == 0.0f);
        LW_CHECK_NEAR(assembled.thermometer_ambient, -24.6f + EnvironmentalFireHeat(input, kRainThermal), 1e-5f);
    }
}

LW_TEST(Mapper_Heat_LargeFireRadianceFadesAndUsesOnlyTheStrongest)
{
    auto harvest = RainAtFire();
    harvest.cell.weather_wind_speed = 28.0f / kRainMapper.vento_max;
    float last = 60.0f;
    float before_boundary = 0.0f;
    for (const float distance : { 2.50f, 2.75f, 3.0f, 4.0f, 5.0f, 5.99f, 6.0f }) {
        harvest.heat = { { HeatTier::Large, distance * kUnitsPerMeter } };
        const auto input = RainTick(harvest, 0.0f, -20.0f, -35.86f).input;
        const auto out = Tick(input, kRainThermal);
        LW_CHECK(out.fire_rain_warmth < last);
        if (distance < 6.0f) {
            LW_CHECK(out.fire_rain_warmth > 0.0f);
        } else {
            LW_CHECK_EQ(out.fire_rain_warmth, 0.0f);
            LW_CHECK_EQ(out.body_temp, Tick(WithoutRainRadiance(input), kRainThermal).body_temp);
            LW_CHECK_NEAR(out.body_temp, before_boundary, 0.02f);
            LW_CHECK(last < 0.005f);
        }
        last = out.fire_rain_warmth;
        before_boundary = out.body_temp;
    }

    auto input = RainTick(RainAtFire(), 0.0f, -24.6f, -35.86f).input;
    input.external_fire_sources = { { 4.0f, 2.75f, 1.0f, true } };
    const auto both = Tick(input, kRainThermal);
    input.external_fire_sources[0].radiant_in_rain = false;
    const auto highest = Tick(input, kRainThermal);
    LW_CHECK(both.fire_rain_warmth > 0.0f);
    LW_CHECK_EQ(both.fire_rain_warmth, highest.fire_rain_warmth);
    LW_CHECK_EQ(both.body_temp, highest.body_temp);

    input.external_fire_sources = std::move(input.heat_sources);
    input.heat_sources.clear();
    const auto external = Tick(input, kRainThermal);
    LW_CHECK(external.fire_rain_warmth > 0.0f);
    LW_CHECK(external.wet_cold_held); // Optional campsite fires do not release the existing wet hold.
    LW_CHECK_EQ(external.body_temp, input.prev_body_temp);
}

LW_TEST(Mapper_Heat_LargeFireRadianceRespectsExtremeColdAndNaturalWarmth)
{
    auto harvest = RainAtFire();
    const auto unchanged = [](const ThermalInput& input) {
        const auto old = Tick(WithoutRainRadiance(input), kRainThermal);
        const auto now = Tick(input, kRainThermal);
        LW_CHECK_EQ(now.fire_rain_warmth, 0.0f);
        LW_CHECK_EQ(now.body_temp, old.body_temp);
        LW_CHECK_EQ(now.fire_rain_protection, old.fire_rain_protection);
        return now;
    };
    harvest.heat[0].distance_units = 0.0f;
    const auto center = RainTick(harvest, 0.0f, -24.6f, -35.86f).input;
    LW_CHECK(unchanged(center).body_temp > center.prev_body_temp);

    harvest.heat[0].distance_units = 4.0f * kUnitsPerMeter;
    const auto extreme = RainTick(harvest, 0.0f, -60.0f, -35.86f).input;
    const auto frozen = unchanged(extreme);
    LW_CHECK_EQ(frozen.extreme_cold, 1.0f);
    LW_CHECK(frozen.body_temp < extreme.prev_body_temp);

    harvest.heat[0].distance_units = 3.0f * kUnitsPerMeter;
    auto input = RainTick(harvest, 0.0f, -24.6f, -35.86f).input;
    input.heat_sources[0].output = 0.0f;
    LW_CHECK(unchanged(input).body_temp < input.prev_body_temp);
    input.heat_sources[0].output = 1.0f;
    LW_CHECK(Tick(input, kRainThermal).body_temp <= input.prev_body_temp);

    harvest.heat[0].tier = HeatTier::Medium;
    harvest.heat[0].distance_units = 1.68f * kUnitsPerMeter;
    input = RainTick(harvest, 0.0f, -24.6f, -35.86f).input;
    LW_CHECK(unchanged(input).body_temp < input.prev_body_temp);

    harvest = RainAtFire();
    harvest.cell.weather_rain = false;
    input = RainTick(harvest, 0.0f, 16.82f, -35.86f).input;
    LW_CHECK(unchanged(input).body_temp > input.prev_body_temp);
}

// The calibration criterion of the falloff: naked, beside a tavern hearth,
// no race on no level reaches Superaquecido. The three sources are the ones
// measured at a real tavern table - the Large hearth at 4.0 m and two
// Mediums at 8.1 m and 6.9 m. An inhabited interior is not a shelter, so the
// level still scales the heat: the hardest level is the warmest, and the
// warmest race there sits at (30.10 + 3) * 1.4 = 46.34, Quente.
LW_TEST(Mapper_Heat_TavernHearth_NakedNeverOverheats)
{
    MapperParams params;
    ThermalParams thermal;
    const auto sources = BuildHeatSources({ { HeatTier::Large, 70.0f * 4.0f },
                                              { HeatTier::Medium, 70.0f * 8.1f },
                                              { HeatTier::Medium, 70.0f * 6.9f } },
        params);
    LW_CHECK_EQ(sources.size(), static_cast<std::size_t>(3));
    LW_CHECK_NEAR(SumHeatSources(sources, thermal), 30.10, 0.01);
    const PlayableRace races[] = { PlayableRace::None, PlayableRace::Nord, PlayableRace::Redguard,
        PlayableRace::Khajiit, PlayableRace::Argonian, PlayableRace::Breton, PlayableRace::Imperial,
        PlayableRace::Altmer, PlayableRace::Bosmer, PlayableRace::Dunmer, PlayableRace::Orc };
    const Difficulty levels[] = { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista };
    for (const auto level : levels) {
        for (const auto race : races) {
            ThermalInput input;
            input.heat_sources = sources;
            input.race = race;
            input.difficulty = level;
            input.delta_seconds = 3.0f * 100000.0f;
            const auto out = Tick(input, thermal);
            LW_CHECK(static_cast<int>(out.stage) < static_cast<int>(Stage::Superaquecido));
        }
    }
    ThermalInput nord;
    nord.heat_sources = sources;
    nord.race = PlayableRace::Nord;
    nord.difficulty = Difficulty::Realista;
    nord.delta_seconds = 3.0f * 100000.0f;
    const auto warmest = Tick(nord, thermal);
    // D212: the fire is no longer scaled - race 3 * 1.4 + fire 30.10.
    LW_CHECK_NEAR(warmest.body_temp, 34.30, 0.01);
    LW_CHECK(warmest.stage == Stage::Quente);
}

LW_TEST(Mapper_Ini_ParsesSectionsCommentsAndTypes)
{
    const auto ini = Ini::Parse(
        "; comentario\n"
        "[Debug]\r\n"
        "bDumpTick = 1 ; fim de linha\n"
        "bScanNearby=false\n"
        "[Celula]\n"
        "fVentoMax = 40.5\n"
        "fNoite = nao-e-numero\n"
        "linha solta sem igual\n"
        "[]\n");
    LW_CHECK(ini.GetBool("debug", "BDUMPTICK").value());
    LW_CHECK(!ini.GetBool("Debug", "bScanNearby").value());
    LW_CHECK_NEAR(ini.GetFloat("Celula", "fVentoMax").value(), 40.5, 1e-6);
    LW_CHECK(!ini.GetFloat("Celula", "fNoite").has_value());
    LW_CHECK(!ini.Get("Celula", "ausente").has_value());
    LW_CHECK_EQ(ini.MalformedLines(), 2);
}

LW_TEST(Mapper_Ini_Apply_SetsParams_RejectsGarbage_OverridesMaterial)
{
    MapperParams mapper;
    ThermalParams thermal;
    DebugFlags debug;
    const auto ini = Ini::Parse(
        "[Celula]\nfVentoMax = 40\nfNoite = x\n"
        "[Modelo]\nfAgravoMolhado = 0.5\n"
        "[Debug]\nbDumpTick = 1\niCustoACadaTiques = 5\n"
        "[Material]\nHide = 50, 0.9, 20\nRuim = 1, 2\n");
    Longwinter::Apply::ConsequenceParams consequences;
    Longwinter::Apply::VisualParams visual;
    const auto result = ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK_NEAR(mapper.vento_max, 40.0, 1e-6);
    LW_CHECK_NEAR(mapper.noite, MapperParams{}.noite, 1e-6); // rejeitado: fica o padrao
    LW_CHECK_NEAR(thermal.agravo_molhado, 0.5, 1e-6);
    LW_CHECK(debug.dump_tick);
    LW_CHECK_EQ(debug.cost_every_ticks, 5);
    LW_CHECK_NEAR(LookupMaterial("Hide")->insulation, 50.0, 1e-6);
    LW_CHECK_EQ(result.rejected, 2);
    LW_CHECK_EQ(result.applied, 5);
    ClearMaterialOverrides();
}

// O encanamento inteiro: todo campo de ThermalInput sai preenchido do que
// foi colhido, e os de "so encanamento" saem no valor declarado.
LW_TEST(Mapper_Assemble_FillsEveryField)
{
    MapperParams mapper;
    ThermalParams thermal;
    CellTemperatureState cells;

    Harvest harvest;
    harvest.cell.cell_id = 42;
    harvest.cell.has_region_weather = true;
    harvest.cell.region_snow_share = 0.5f;
    harvest.cell.weather_snow = true;
    harvest.cell.weather_wind_speed = 0.4f;
    ClothingPiece body;
    body.keyword_editor_ids = { "ArmorMaterialHide" };
    body.armor_class = ArmorClass::Light;
    body.slot_mask = Slot::kBody;
    harvest.clothing = { body };
    harvest.heat = { { HeatTier::Large, 140.0f } };
    harvest.activity.running = true;
    harvest.race_editor_id = "NordRace";

    ActorThermalState state;
    state.body_temp = -12.0f;
    state.exposure_debt = 3.0f;
    state.wetness = 0.2f;

    const auto a = Assemble(harvest, state, cells, 3.0f, mapper, thermal);
    const ThermalInput& in = a.input;
    LW_CHECK(in.ambient_temp < 0.0f);
    LW_CHECK(in.wind_raw < 0.0f);
    LW_CHECK(in.clothing_insulation > 0.0f);
    LW_CHECK(in.clothing_sealing > 0.0f);
    LW_CHECK(in.clothing_volume > 0.0f);
    // Snowing outside, partial sealing, a Large fire at 2 m: the wetness
    // moved this tick (D160, M3: the fire's drying beats this snow).
    LW_CHECK(std::abs(in.wetness - 0.2f) > 1e-4f);
    LW_CHECK_EQ(in.heat_sources.size(), static_cast<std::size_t>(1));
    LW_CHECK_NEAR(in.activity, mapper.atividade_correr, 1e-6);
    LW_CHECK(in.race == PlayableRace::Nord);
    LW_CHECK(in.actor_form == ActorForm::None);
    LW_CHECK(in.difficulty == Difficulty::Intermediario);
    LW_CHECK_NEAR(in.hot_food_bonus, 0.0, 1e-6);
    LW_CHECK_NEAR(in.hot_drink_bonus, 0.0, 1e-6);
    LW_CHECK_NEAR(in.magic_bonus, 0.0, 1e-6);
    LW_CHECK_NEAR(in.prev_body_temp, -12.0, 1e-6);
    LW_CHECK_NEAR(in.prev_exposure_debt, 3.0, 1e-6);
    LW_CHECK_NEAR(in.delta_seconds, 3.0, 1e-6);

    const auto out = Tick(in, thermal);
    const auto next = Advance(in, out);
    LW_CHECK_NEAR(next.body_temp, out.body_temp, 1e-6);
    LW_CHECK_NEAR(next.wetness, in.wetness, 1e-6);
}

// Um engasgo de 5 minutos entra como o delta maximo, nao como 5 minutos.
LW_TEST(Mapper_Assemble_ClampsHugeDelta)
{
    MapperParams mapper;
    ThermalParams thermal;
    CellTemperatureState cells;
    Harvest harvest;
    const auto a = Assemble(harvest, {}, cells, 300.0f, mapper, thermal);
    LW_CHECK_NEAR(a.input.delta_seconds, mapper.tique_delta_maximo, 1e-6);
    const auto b = Assemble(harvest, {}, cells, std::nanf(""), mapper, thermal);
    LW_CHECK_NEAR(b.input.delta_seconds, 0.0, 1e-6);
}

// As duas chaves so do harness (D021): a marca volta como texto, e o nivel
// chega ao nucleo. Nivel fora de 0..2, ou fracionario, e rejeitado e fica
// o padrao - um erro de digitacao no runner nao pode virar outra escada.
LW_TEST(Mapper_Ini_HarnessKeys_MarcaAndNivel)
{
    MapperParams mapper;
    ThermalParams thermal;
    DebugFlags debug;
    Longwinter::Apply::ConsequenceParams consequences;
    Longwinter::Apply::VisualParams visual;
    auto result = ApplyIni(Ini::Parse("[Debug]\nsMarca = r20260924-1/passo 3\niNivel = 0\n"), mapper, thermal, consequences, debug, visual);
    LW_CHECK(debug.marca == "r20260924-1/passo 3");
    LW_CHECK_EQ(mapper.nivel, 0);
    LW_CHECK_EQ(result.applied, 2);
    LW_CHECK_EQ(result.rejected, 0);

    CellTemperatureState cells;
    Harvest harvest;
    LW_CHECK(Assemble(harvest, {}, cells, 3.0f, mapper, thermal).input.difficulty == Difficulty::Basico);
    mapper.nivel = 2;
    LW_CHECK(Assemble(harvest, {}, cells, 3.0f, mapper, thermal).input.difficulty == Difficulty::Realista);

    for (const char* bad : { "3", "-1", "1.5", "x" }) {
        MapperParams fresh;
        DebugFlags flags;
        const std::string text = std::string("[Debug]\niNivel = ") + bad + "\n";
        result = ApplyIni(Ini::Parse(text), fresh, thermal, consequences, flags, visual);
        LW_CHECK_EQ(fresh.nivel, 1);
        LW_CHECK_EQ(result.rejected, 1);
    }
    ClearMaterialOverrides();
}

// O despejo e o instrumento da Etapa C: TODO campo de entrada e de saida
// tem de aparecer, pelo nome, numa linha so. Campo que falta aqui e
// pergunta que a rodada em jogo nao responde.
LW_TEST(Mapper_Dump_CarriesEveryInputAndOutputField)
{
    MapperParams mapper;
    ThermalParams thermal;
    CellTemperatureState cells;
    Harvest harvest;
    harvest.heat = { { HeatTier::Medium, 70.0f } };
    const auto a = Assemble(harvest, {}, cells, 3.0f, mapper, thermal);
    const auto out = Tick(a.input, thermal);
    const std::string line = FormatTickDump(harvest, a, out);

    LW_CHECK(line.rfind("TICK ", 0) == 0);
    LW_CHECK(line.find('\n') == std::string::npos);
    for (const char* key : {
             "ambient_temp=", "wind_raw=", "clothing_insulation=", "clothing_sealing=", "clothing_volume=",
             "wetness=", "heat_sources=", "hot_food_bonus=", "hot_drink_bonus=", "magic_bonus=", "race=",
             "activity=", "actor_form=", "difficulty=", "prev_body_temp=", "prev_exposure_debt=",
             "prev_frostbite_marker=", "delta_seconds=",
             "body_temp=", "stage=", "stage_changed=", "stage_direction=", "exposure_debt=",
             "frostbite_marker=", "vp_movimento=", "vp_ataque=", "vp_arco=",
             "source=", "cell=", "heat=", "region_share=", "climate_share=", "vento_efetivo=",
             "lugar_mais_vento=",
             // Fase 3a: o abrigo, ou o harness nao consegue testa-lo.
             "shelter=", "shelter_material=", "shelter_floor=", "sheltered_ambient=", "shelters_near=",
             // Fase 5: the spell lines, active and applied, are two readings.
             "magic_skin_tier=", "magic_cooling_tier=", "magic_skin=", "magic_cooling=", "magic_env=" }) {
        if (line.find(std::string(" ") + key) == std::string::npos) {
            std::cerr << "  missing key: " << key << "\n";
            LW_CHECK(false);
        }
    }
}

// O modelo de .ini que vai no pacote documenta chaves com ";" na frente. Com
// todas descomentadas, nenhuma pode ser rejeitada - chave escrita errada no
// modelo e chave que o jogador edita e nada acontece.
LW_TEST(Mapper_Ini_ShippedTemplate_EveryKeyApplies)
{
    std::ifstream file(LW_INI_TEMPLATE);
    LW_CHECK(file.good());
    std::string text;
    std::string raw;
    int documented = 0;
    while (std::getline(file, raw)) {
        if (raw.size() > 2 && raw[0] == ';' && (raw[1] == 'f' || raw[1] == 'i' || raw[1] == 'b' || raw[1] == 's')
            && raw.find('=') != std::string::npos) {
            raw.erase(0, 1);
            ++documented;
        }
        text += raw;
        text += '\n';
    }
    const auto ini = Ini::Parse(text);
    MapperParams mapper;
    ThermalParams thermal;
    Longwinter::Apply::ConsequenceParams consequences;
    DebugFlags debug;
    Longwinter::Apply::VisualParams visual;
    const auto result = ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(result.rejected, 0);
    LW_CHECK_EQ(ini.MalformedLines(), 0);
    LW_CHECK(documented > 40);
    // 4 chaves de [Debug] ativas ([Agua] 2 + [Modelo] 2 contam em documented quando descomentadas)
    // Hoje o template ja traz Agua+Modelo como chaves comentadas, entao nao precisa +4 fixo.
    LW_CHECK(result.applied >= documented);

    // E o valor documentado E o padrao do codigo: descomentar uma linha sem
    // mudar o numero nao pode recalibrar o jogo. ThermalParams e so floats,
    // entao byte a byte equivale a campo a campo. MapperParams agora tem um
    // bool (Fase 8, CSF) e abre preenchimento - usar a serializacao do Dump,
    // que ja expande cada campo, e nao o memcmp que compara lixo de padding.
    static_assert(std::is_trivially_copyable_v<ThermalParams>);
    const MapperParams mapper_default;
    const ThermalParams thermal_default;
    // Thermal so floats: memcmp valido.
    LW_CHECK(std::memcmp(&thermal, &thermal_default, sizeof(ThermalParams)) == 0);
    // Mapper: a estrutura inteira, por valor (operator== = default) -
    // todo campo que o modelo do .ini documenta tem de bater com o padrao.
    LW_CHECK(mapper == mapper_default);
    LW_CHECK(mapper == MapperParams{});
    // Este tem um bool, e bool abre preenchimento: comparacao por campo.
    LW_CHECK(consequences == Longwinter::Apply::ConsequenceParams{});
    LW_CHECK(visual == Longwinter::Apply::VisualParams{});
    ClearMaterialOverrides();
}
