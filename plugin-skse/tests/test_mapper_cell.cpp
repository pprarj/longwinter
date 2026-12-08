// test_mapper_cell.cpp
// Fase 2, Etapa A - a temperatura do lugar, derivada da celula. Os quatro
// casos da cadeia de fallback (M8), e a escala que precisa alcancar -150.

#include "TestFramework.h"

#include "Engine/Thermal/DifficultyTable.h"
#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/CellClimate.h"
#include "Mapper/Clothing.h"
#include "Mapper/HeatSeed.h"
#include "Runtime/RegionWeatherCache.h"

#include <cmath>
#include <limits>

using namespace Longwinter::Mapper;
using namespace Longwinter::Engine::Thermal;

// Caso 1: interior com Location tipada.
LW_TEST(Mapper_Cell_Interior_ByLocation)
{
    MapperParams params;
    CellSnapshot cell;
    cell.interior = true;
    cell.location_chain = { { "LocTypeInn", "LocTypeHabitation" } };
    cell.has_lighting_template = true; // presente, mas a Location vence
    cell.ambient_b = 255;

    const auto out = DeriveCellClimate(cell, params);
    LW_CHECK(out.source == CellSource::InteriorLocation);
    LW_CHECK_NEAR(out.ambient_temp, params.interior_habitado, 1e-4);
    LW_CHECK_NEAR(out.wind_raw, 0.0, 1e-6);
}

// A Location propria vence a mae; e dentro da mesma, frio vence habitado.
LW_TEST(Mapper_Cell_Interior_OwnLocationBeatsParent_ColdBeatsWarm)
{
    MapperParams params;
    CellSnapshot ratway;
    ratway.interior = true;
    ratway.location_chain = { { "LocTypeDungeon" }, { "LocTypeCity" } };
    LW_CHECK_NEAR(DeriveCellClimate(ratway, params).ambient_temp, params.interior_frio, 1e-4);

    CellSnapshot mixed;
    mixed.interior = true;
    mixed.location_chain = { { "LocTypeDwelling", "LocTypeDungeon" } };
    LW_CHECK_NEAR(DeriveCellClimate(mixed, params).ambient_temp, params.interior_frio, 1e-4);

    // Casa de cidade sem tipo proprio: a mae decide.
    CellSnapshot house;
    house.interior = true;
    house.location_chain = { {}, { "LocTypeCity" } };
    const auto out = DeriveCellClimate(house, params);
    LW_CHECK(out.source == CellSource::InteriorLocation);
    LW_CHECK_NEAR(out.ambient_temp, params.interior_habitado, 1e-4);
}

// Caso 2: interior sem Location casada, com lighting template. Luz fria
// esfria, luz quente aquece.
LW_TEST(Mapper_Cell_Interior_ByLightingTemplate)
{
    MapperParams params;
    CellSnapshot cold;
    cold.interior = true;
    cold.location_chain = { { "LocTypeHoldMinor" } }; // existe, mas nao diz o que o lugar e
    cold.has_lighting_template = true;
    cold.ambient_r = 40;
    cold.ambient_b = 200;

    CellSnapshot warm = cold;
    warm.ambient_r = 200;
    warm.ambient_b = 40;

    const auto out_cold = DeriveCellClimate(cold, params);
    const auto out_warm = DeriveCellClimate(warm, params);
    LW_CHECK(out_cold.source == CellSource::InteriorLighting);
    LW_CHECK(out_cold.ambient_temp < params.interior_padrao);
    LW_CHECK(out_warm.ambient_temp > params.interior_padrao);
}

// Sem nada: o padrao de pedra fechada.
LW_TEST(Mapper_Cell_Interior_Default)
{
    MapperParams params;
    CellSnapshot cell;
    cell.interior = true;
    const auto out = DeriveCellClimate(cell, params);
    LW_CHECK(out.source == CellSource::InteriorDefault);
    LW_CHECK_NEAR(out.ambient_temp, params.interior_padrao, 1e-4);
}

// Caso 3: exterior com regiao - a fracao de neve da regiao decide a base.
LW_TEST(Mapper_Cell_Exterior_ByRegion)
{
    MapperParams params;
    CellSnapshot tundra;
    tundra.has_region_weather = true;
    tundra.region_snow_share = 0.0f;
    tundra.has_climate_weather = true;
    tundra.climate_snow_share = 1.0f; // presente, mas a regiao vence

    CellSnapshot winterhold = tundra;
    // D023/D025: a Region de Winterhold (prio 65) le 0.99 em jogo; era 0.85.
    winterhold.region_snow_share = 0.99f;

    const auto a = DeriveCellClimate(tundra, params);
    const auto b = DeriveCellClimate(winterhold, params);
    LW_CHECK(a.source == CellSource::ExteriorRegion);
    LW_CHECK_NEAR(a.ambient_temp, params.exterior_ameno, 1e-4);
    LW_CHECK(b.ambient_temp < a.ambient_temp);
}

// Caso 4: exterior sem regiao - o clima; e sem clima, o tempo corrente.
LW_TEST(Mapper_Cell_Exterior_NoRegion_FallsToClimateThenWeather)
{
    MapperParams params;
    CellSnapshot by_climate;
    by_climate.has_climate_weather = true;
    by_climate.climate_snow_share = 0.5f;
    const auto a = DeriveCellClimate(by_climate, params);
    LW_CHECK(a.source == CellSource::ExteriorClimate);
    LW_CHECK_NEAR(a.ambient_temp, params.exterior_ameno - 0.5f * params.exterior_amplitude_neve, 1e-3);

    CellSnapshot by_weather;
    by_weather.weather_snow = true;
    const auto b = DeriveCellClimate(by_weather, params);
    LW_CHECK(b.source == CellSource::ExteriorWeatherOnly);
    LW_CHECK_NEAR(b.ambient_temp, params.exterior_ameno - params.exterior_amplitude_neve + params.tempo_neve, 1e-3);
}

// Noite e vento so no exterior; o vento sai negativo e proporcional.
LW_TEST(Mapper_Cell_Exterior_NightAndWind)
{
    MapperParams params;
    CellSnapshot day;
    day.has_region_weather = true;
    day.game_hour = 12.0f;
    day.weather_wind_speed = 0.5f;

    CellSnapshot night = day;
    night.game_hour = 23.0f;

    const auto d = DeriveCellClimate(day, params);
    const auto n = DeriveCellClimate(night, params);
    LW_CHECK_NEAR(n.ambient_temp - d.ambient_temp, params.noite, 1e-4);
    LW_CHECK_NEAR(d.wind_raw, -0.5f * params.vento_max, 1e-4);

    CellSnapshot inside = night;
    inside.interior = true;
    LW_CHECK_NEAR(DeriveCellClimate(inside, params).wind_raw, 0.0, 1e-6);
}

// A ESCADA (D015, 2026-09-24), os SEIS casos:
// no pior lugar vanilla - regiao de neve (0.990, medida em jogo na Fase 2;
// a D015 supunha 0.85, e a D023 baixou a amplitude de 100 para 86 para o
// produto voltar a ~85: 86 * 0.99 = 85.14), a nevasca SkyrimStormSnow
// (windSpeed 0.698, o maior dos masters base), de noite -, pelado morre nos
// tres niveis; com um conjunto de inverno completo e seco, o equipamento
// basta no Basico, precisa de fogo no Intermediario, e mata no Realista.
// Passa pelo mapeador inteiro (celula + roupa) e pelo nucleo, com o alvo
// alcancado - e a escada que tem de valer, nao um numero.
namespace
{
    CellSnapshot WorstVanillaBlizzard()
    {
        CellSnapshot blizzard;
        blizzard.has_region_weather = true;
        blizzard.region_snow_share = 0.99f; // D023: medida em DLC1VampireCastleExterior01
        blizzard.weather_snow = true;
        blizzard.weather_wind_speed = 0.698f;
        blizzard.game_hour = 2.0f;
        return blizzard;
    }

    std::vector<ClothingPiece> WinterSet()
    {
        std::vector<ClothingPiece> set;
        for (const std::uint32_t slots : { Slot::kBody, Slot::kHead | Slot::kHair, Slot::kHands, Slot::kFeet }) {
            ClothingPiece piece;
            piece.keyword_editor_ids = { "ArmorMaterialHide" };
            piece.armor_class = ArmorClass::Light;
            piece.slot_mask = slots;
            set.push_back(piece);
        }
        return set;
    }

    Stage SettledStage(const CellClimate& cell, const ClothingTotals& clothing, Difficulty difficulty, float& body)
    {
        ThermalParams thermal;
        ThermalInput input;
        input.ambient_temp = cell.ambient_temp;
        input.wind_raw = cell.wind_raw;
        input.clothing_insulation = clothing.insulation;
        input.clothing_sealing = clothing.sealing;
        input.clothing_volume = clothing.volume;
        input.difficulty = difficulty;
        input.delta_seconds = 3.0f * 100000.0f; // o alvo, sem esperar
        const auto out = Tick(input, thermal);
        body = out.body_temp;
        return out.stage;
    }
}

LW_TEST(Mapper_Ladder_WorstVanillaCold_TheTwoAnchors)
{
    MapperParams params;
    const auto cell = DeriveCellClimate(WorstVanillaBlizzard(), params);
    const auto winter = MapClothing(WinterSet(), params);

    // D040: T_lugar = 10 - 59.74 * 0.99 - 43 - 20 = -112.14. A D023 dava
    // -138.14 (amplitude 86); o deslocamento casado subiu o ambiente os
    // mesmos 26 que tirou do isolamento.
    LW_CHECK_NEAR(cell.ambient_temp, -112.14, 0.01);
    // Ancora 1: T_lugar + Vento_efetivo = -144 para quem veste o conjunto
    // (era -170 na D015).
    const float effective = cell.ambient_temp + cell.wind_raw * (1.0f - winter.sealing);
    LW_CHECK_NEAR(effective, -143.55, 0.05);
    // Ancora 2: isolamento do conjunto completo e seco = +64 (era +90).
    LW_CHECK_NEAR(winter.insulation, 64.0, 0.5);
    // O que a D040 preserva e a SOMA, e nao cada lado: equipado, na
    // severidade 1, o alvo continua onde a D015 o pos (-169.6 + 90).
    LW_CHECK_NEAR(effective + winter.insulation, -169.55 + 90.0, 0.1);
    // Pelado o vento entra inteiro: mais frio que a ancora.
    LW_CHECK(cell.ambient_temp + cell.wind_raw < effective);
}

LW_TEST(Mapper_Ladder_WorstVanillaCold_NakedDiesOnAllThree)
{
    MapperParams params;
    const auto cell = DeriveCellClimate(WorstVanillaBlizzard(), params);
    const ClothingTotals naked{};
    for (const Difficulty difficulty : { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista }) {
        float body = 0.0f;
        LW_CHECK(SettledStage(cell, naked, difficulty, body) == Stage::Morte);
    }
}

LW_TEST(Mapper_Ladder_WorstVanillaCold_EquippedEnoughThenFireThenDeath)
{
    MapperParams params;
    const auto cell = DeriveCellClimate(WorstVanillaBlizzard(), params);
    const auto winter = MapClothing(WinterSet(), params);
    float body = 0.0f;

    // Basico: o equipamento resolve - desconforto, nao ameaca.
    LW_CHECK(SettledStage(cell, winter, Difficulty::Basico, body) == Stage::Fresco);
    // Intermediario: Hipotermia - precisa de fogo ou abrigo.
    LW_CHECK(SettledStage(cell, winter, Difficulty::Intermediario, body) == Stage::Hipotermia);
    // E com FOLGA dos dois lados (D015, adendo): o degrau do meio e o
    // apertado, e a margem de ~10 ate -70 e -90 e o que o deixa sobreviver a
    // um ajuste pequeno de material ou de vento. Recalibrar sem ela quebra
    // aqui, e nao no jogo.
    LW_CHECK(body < -70.0f - 8.0f);
    LW_CHECK(body > -90.0f + 8.0f);
    // Realista: morre assim mesmo.
    LW_CHECK(SettledStage(cell, winter, Difficulty::Realista, body) == Stage::Morte);
}

// A projecao do despejo (ProjectSettled, D021) tem de ser o ponto em que a
// SERIE de tiques de 3 s realmente para - e nao so a conta de um tique. E a
// armadilha de D013/D014: um passo le uma diferenca, nunca o limite. Os tres
// niveis equipados, cada um andado 3000 tiques (2,5 h de jogo parado) a
// partir do corpo em 0, contra a projecao lida no PRIMEIRO tique.
LW_TEST(Mapper_ProjectSettled_IsWhereTheSeriesStops)
{
    MapperParams params;
    ThermalParams thermal;
    const auto cell = DeriveCellClimate(WorstVanillaBlizzard(), params);
    const auto winter = MapClothing(WinterSet(), params);
    for (const Difficulty difficulty : { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista }) {
        ThermalInput input;
        input.ambient_temp = cell.ambient_temp;
        input.wind_raw = cell.wind_raw;
        input.clothing_insulation = winter.insulation;
        input.clothing_sealing = winter.sealing;
        input.clothing_volume = winter.volume;
        input.difficulty = difficulty;
        input.delta_seconds = thermal.tique_segundos;

        ThermalOutput out = Tick(input, thermal);
        const ThermalOutput projected = ProjectSettled(input, out, thermal);
        for (int i = 0; i < 3000; ++i) {
            input.prev_body_temp = out.body_temp;
            input.prev_exposure_debt = out.exposure_debt;
            input.prev_frostbite_marker = out.frostbite_marker;
            out = Tick(input, thermal);
        }
        LW_CHECK_NEAR(out.body_temp, projected.body_temp, 0.05);
        LW_CHECK(out.stage == projected.stage);
        // E a projecao nao andou o estado: o primeiro tique continua perto de 0.
        float body = 0.0f;
        LW_CHECK(SettledStage(cell, winter, difficulty, body) == projected.stage);
    }
}

// E o "precisa de fogo" do Intermediario tem de ser verdade: uma fogueira
// grande ao lado tira o equipado da Hipotermia. Com a queda quadratica a
// Large a 1.5 m entrega 60 / (1 + 0.125 * 2.25) = 46.83, e o equipado
// assenta em -79.55 + 46.83 = -32.72: ComFrio.
LW_TEST(Mapper_Ladder_Intermediario_FireRescuesTheEquipped)
{
    MapperParams params;
    ThermalParams thermal;
    const auto cell = DeriveCellClimate(WorstVanillaBlizzard(), params);
    const auto winter = MapClothing(WinterSet(), params);
    ThermalInput input;
    input.ambient_temp = cell.ambient_temp;
    input.wind_raw = cell.wind_raw;
    input.clothing_insulation = winter.insulation;
    input.clothing_sealing = winter.sealing;
    input.difficulty = Difficulty::Intermediario;
    input.heat_sources = BuildHeatSources({ { HeatTier::Large, 70.0f * 1.5f } }, params);
    input.delta_seconds = 3.0f * 100000.0f;
    const auto out = Tick(input, thermal);
    LW_CHECK(static_cast<int>(out.stage) > static_cast<int>(Stage::Congelando));
    LW_CHECK_NEAR(SumHeatSources(input.heat_sources, thermal), 46.83, 0.01);
    LW_CHECK_NEAR(out.body_temp, -32.72, 0.01);
}

// Interior habitado nao presume a lareira. No hall de Heljarchen, sem
// fonte no alcance, Intermediario, Nord (+3): pelado assenta em 0 + 3 = 3.0
// (Morno), e com o kit de inverno medido la (isolamento 22.1) continua Morno.
// Com um ambiente de 15 o pelado dava 18 - fogo onde nao havia fogo.
LW_TEST(Mapper_Cell_InhabitedInterior_NoHearthAssumed_D024)
{
    MapperParams params;
    ThermalParams thermal;
    CellSnapshot hall;
    hall.interior = true;
    hall.location_chain = { { "LocTypePlayerHouse", "LocTypeHouse" } };
    const auto cell = DeriveCellClimate(hall, params);
    LW_CHECK_NEAR(cell.ambient_temp, 0.0, 1e-6);

    ThermalInput input;
    input.ambient_temp = cell.ambient_temp;
    input.wind_raw = cell.wind_raw;
    input.race = PlayableRace::Nord;
    input.difficulty = Difficulty::Intermediario;
    input.delta_seconds = 3.0f * 100000.0f;
    const auto naked = Tick(input, thermal);
    LW_CHECK_NEAR(naked.body_temp, 3.0, 0.01);
    LW_CHECK(naked.stage == Stage::Morno);

    // Dressed, the clothing only traps the little warmth there is - the
    // race's own - and adds none: 3 * (1 + retention(22.1)), still Morno.
    // When clothing was a flat addend this kit gave 25.1, Quente, in a room
    // with no fire in reach.
    input.clothing_insulation = 22.1f;
    const auto kit = Tick(input, thermal);
    LW_CHECK_NEAR(kit.body_temp, 3.0f * (1.0f + HeatRetention(22.1f, thermal)), 0.01);
    LW_CHECK(kit.stage == Stage::Morno);
}

// E a outra ponta: a tundra num dia claro fica em conforto sem roupa.
LW_TEST(Mapper_Cell_MildDay_IsComfortable)
{
    MapperParams params;
    CellSnapshot tundra;
    tundra.has_region_weather = true;
    tundra.region_snow_share = 0.05f;
    tundra.weather_pleasant = true;
    tundra.weather_wind_speed = 0.1f;
    tundra.game_hour = 13.0f;
    const auto cell = DeriveCellClimate(tundra, params);
    const float felt = cell.ambient_temp + cell.wind_raw;
    LW_CHECK(felt > -25.0f);
    LW_CHECK(felt < 25.0f);
}

// Degenerado: NaN em qualquer campo de numero nao produz NaN.
LW_TEST(Mapper_Cell_NaNInputs_StayFinite)
{
    MapperParams params;
    const float nan_v = std::numeric_limits<float>::quiet_NaN();
    CellSnapshot cell;
    cell.has_region_weather = true;
    cell.region_snow_share = nan_v;
    cell.weather_wind_speed = nan_v;
    cell.game_hour = nan_v;
    const auto out = DeriveCellClimate(cell, params);
    LW_CHECK(std::isfinite(out.ambient_temp));
    LW_CHECK(std::isfinite(out.wind_raw));
}

// Estado por celula: instantaneo por padrao; com relaxamento, anda em
// direcao a derivada sem ultrapassar, e cada celula e independente.
LW_TEST(Mapper_CellState_InstantByDefault_RelaxesWhenConfigured)
{
    MapperParams params;
    CellTemperatureState state;
    LW_CHECK_NEAR(state.Update(1, 10.0f, 3.0f, params), 10.0, 1e-6);
    LW_CHECK_NEAR(state.Update(1, -20.0f, 3.0f, params), -20.0, 1e-6);

    params.celula_relaxamento_por_segundo = 0.1f;
    CellTemperatureState slow;
    slow.Update(7, 0.0f, 3.0f, params);
    const float step = slow.Update(7, 30.0f, 3.0f, params);
    LW_CHECK(step > 0.0f);
    LW_CHECK(step < 30.0f);
    const float later = slow.Update(7, 30.0f, 1000.0f, params);
    LW_CHECK_NEAR(later, 30.0, 1e-3);
    LW_CHECK_NEAR(slow.Update(8, -5.0f, 3.0f, params), -5.0, 1e-6); // celula nova parte da derivada
    LW_CHECK_EQ(slow.Size(), static_cast<std::size_t>(2));
}

// A tick harvests every actor near the player, and the cell they share is one
// place: it must move ONCE per tick, whether one actor or ten stand in it.
// Without the gate the ten-actor town drifts ten steps a tick and ends far
// from the one-actor road - this case fails the day someone relaxes per actor.
LW_TEST(Mapper_CellState_MovesOncePerTick_HoweverManyActorsShareTheCell)
{
    MapperParams params;
    params.celula_relaxamento_por_segundo = 0.1f;

    const auto run = [&](int actors_in_cell) {
        CellTemperatureState cells;
        cells.Update(1, 0.0f, 3.0f, params); // the cell is known, at 0
        float first = 0.0f;
        float last = 0.0f;
        for (int tick = 0; tick < 5; ++tick) {
            cells.BeginTick();
            for (int actor = 0; actor < actors_in_cell; ++actor) {
                const float value = cells.Update(1, 30.0f, 3.0f, params);
                if (actor == 0) {
                    first = value;
                }
                last = value;
            }
            cells.EndTick();
            LW_CHECK_NEAR(last, first, 1e-6); // everyone in the tick reads the same place
        }
        return last;
    };

    const float alone = run(1);
    LW_CHECK(alone > 0.0f);
    LW_CHECK(alone < 30.0f); // it is relaxing, not jumping - the gate has something to hold
    LW_CHECK_NEAR(run(2), alone, 1e-6);
    LW_CHECK_NEAR(run(10), alone, 1e-6);

    // Two cells in one tick move independently, each once.
    CellTemperatureState cells;
    cells.Update(1, 0.0f, 3.0f, params);
    cells.Update(2, 0.0f, 3.0f, params);
    cells.BeginTick();
    const float a = cells.Update(1, 30.0f, 3.0f, params);
    const float b = cells.Update(2, 30.0f, 3.0f, params);
    LW_CHECK_NEAR(cells.Update(1, 30.0f, 3.0f, params), a, 1e-6);
    cells.EndTick();
    LW_CHECK_NEAR(a, b, 1e-6);
    LW_CHECK(a > 0.0f);

    // Outside a tick window each Update is its own tick, as before: the
    // planner's scratch copies and the bench keep their behaviour.
    const float next = cells.Update(1, 30.0f, 3.0f, params);
    LW_CHECK(next > a);
}

// D042 (a D025 estreitada): havendo Region com flag Override,
// manda a de maior prioridade entre elas; sem nenhuma, soma. Os numeros sao
// os de Winterhold medidos no T012: Winterhold (prio 65) com 0.99 e
// WeatherSnow (prio 60) com 0.45 somam 0.72.
LW_TEST(Mapper_Cell_RegionalWeatherChanceUsesLiveGlobal)
{
    LW_CHECK(RegionWeatherWeight(35, std::nullopt) == 35.0f);
    LW_CHECK(RegionWeatherWeight(35, 8.9f) == 8.0f);
    LW_CHECK(RegionWeatherWeight(35, 125.99f) == 125.0f);
    LW_CHECK(RegionWeatherWeight(35, 0.99f) == 0.0f);
    LW_CHECK(RegionWeatherWeight(35, 0.0f) == 0.0f);
    LW_CHECK(RegionWeatherWeight(35, -4.5f) == 0.0f);
    LW_CHECK(RegionWeatherWeight(35, std::numeric_limits<float>::quiet_NaN()) == 0.0f);
    LW_CHECK(RegionWeatherWeight(35, std::numeric_limits<float>::infinity()) == 0.0f);
    LW_CHECK(RegionWeatherWeight(35, 4294967296.0f) == 0.0f);
}

LW_TEST(Mapper_Cell_RegionalWeatherCacheFollowsEffectiveWeights)
{
    constexpr std::uint32_t region = 0x02A72D;
    float snow = 80.0f;
    float clear = 35.0f;
    Longwinter::Runtime::RegionWeatherCacheEntry cached;
    LW_CHECK(!cached.ChangedRegion()); // static lists stay cached
    cached.globals = { { region, &snow, 80.0f }, { region, &clear, 35.0f } };
    LW_CHECK(!cached.ChangedRegion());
    // A month boundary before the framework writes its globals changes nothing.
    clear = 35.9f;
    LW_CHECK(!cached.ChangedRegion());
    // January -> July. One write can occur before the rest of the script runs.
    snow = 0.0f;
    LW_CHECK(cached.ChangedRegion().value_or(0) == region);
    cached.globals[0].weight = RegionWeatherWeight(20, snow);
    clear = 75.0f;
    LW_CHECK(cached.ChangedRegion().value_or(0) == region);
    cached.globals[1].weight = RegionWeatherWeight(35, clear);
    LW_CHECK(!cached.ChangedRegion());
    // An edit within July invalidates the same entry without a calendar change.
    snow = 15.0f;
    LW_CHECK(cached.ChangedRegion().value_or(0) == region);
}

LW_TEST(Mapper_Cell_RegionWeather_OverridePriorityElseSum_D042)
{
    const RegionWeatherList winterhold{ false, 65, 100.0f, 99.0f };
    const RegionWeatherList weather_snow{ false, 60, 100.0f, 45.0f };

    // Sem Override nenhuma: a soma, como antes da D042.
    auto sum = CombineRegionWeather({ winterhold, weather_snow });
    LW_CHECK(sum.has);
    LW_CHECK(!sum.from_override);
    LW_CHECK_NEAR(sum.snow, 0.72, 1e-5);

    // Override na de maior prioridade: so ela.
    auto top = winterhold;
    top.override_flag = true;
    auto one = CombineRegionWeather({ top, weather_snow });
    LW_CHECK(one.from_override);
    LW_CHECK_NEAR(one.snow, 0.99, 1e-5);

    // Override so na de MENOR prioridade: ela manda assim mesmo - a
    // prioridade so se compara entre as que tem Override.
    auto low = weather_snow;
    low.override_flag = true;
    LW_CHECK_NEAR(CombineRegionWeather({ winterhold, low }).snow, 0.45, 1e-5);

    // Duas com Override: a de maior prioridade. Empate soma as empatadas.
    LW_CHECK_NEAR(CombineRegionWeather({ top, low }).snow, 0.99, 1e-5);
    auto tie = low;
    tie.priority = 65;
    LW_CHECK_NEAR(CombineRegionWeather({ top, tie }).snow, 0.72, 1e-5);

    // Override sem chance nenhuma nao conta, e nao apaga a soma das outras.
    RegionWeatherList empty_override{ true, 99, 0.0f, 0.0f };
    auto ignored = CombineRegionWeather({ winterhold, weather_snow, empty_override });
    LW_CHECK(!ignored.from_override);
    LW_CHECK_NEAR(ignored.snow, 0.72, 1e-5);

    // Nada: sem fonte.
    LW_CHECK(!CombineRegionWeather({}).has);
    LW_CHECK(!CombineRegionWeather({ empty_override }).has);
}
