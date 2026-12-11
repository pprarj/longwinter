// test_fase15.cpp
// Longwinter - Fase 15: comida e bebida quente (D280-D284).
//
// The lists of what is hot (D281), the clock that renews and never stacks
// (D282), the heat that only fills the cold the body misses and so never
// leads to Exhaustion (D280), the Basic level (D282), Gole Aquecido with and
// without the perk, the Warm Inside text and the reading line (D283), and the
// .ini keys.

#include "TestFramework.h"

#include "Apply/Reading.h"
#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/Food.h"
#include "Mapper/FoodCardPolicy.h"
#include "Mapper/Ini.h"
#include "Mapper/Magic.h"
#include "Mapper/SettingsCatalog.h"

#include <cstdio>
#include <limits>
#include <string>

LW_TEST(FoodCard_UsesTheSameImpulseAndColdRoomAsConsumption)
{
    namespace M = Longwinter::Mapper;
    namespace E = Longwinter::Engine::Thermal;
    M::MapperParams params;
    M::FoodCardContext context{
        .difficulty = E::Difficulty::Realista, .body = -26.0f, .cold_room = 19.0f,
        .clocks = {.now = 100.0f, .food = 0.0f, .drink = 0.0f, .alcohol = 0.0f}
    };
    LW_CHECK(M::FoodCardLine(M::HotKind::Food, context, params) ==
        "Longwinter: +4 body warmth now; cold relief +10 for 2 game h.");
    context.cold_room = 2.0f;
    context.trail_cook = 0.25f;
    LW_CHECK(M::FoodCardLine(M::HotKind::Food, context, params) ==
        "Longwinter: +5 body warmth now (Trail Cook); cold relief +2 here, up to +10 for 2 game h.");
    context.body = 63.0f;
    context.cold_room = 0.0f;
    LW_CHECK(M::FoodCardLine(M::HotKind::Food, context, params) ==
        "Longwinter: +1 body warmth now (Trail Cook); cold relief +0 here, up to +10 for 2 game h.");
    context.body = 77.0f;
    LW_CHECK(M::FoodCardLine(M::HotKind::Food, context, params).contains("0 body warmth now"));

    M::Harvest harvest{};
    harvest.cell.interior = true;
    harvest.cell.cell_id = 1;
    M::ActorThermalState state{};
    M::CellTemperatureState preview_cells{}, consumption_cells{};
    const auto preview = M::Assemble(harvest, state, preview_cells, 0.0f, params, {}, true);
    const auto plain = M::Assemble(harvest, state, consumption_cells, 0.0f, params, {});
    LW_CHECK_NEAR(preview.input.hot_food_bonus, 0.0f, 1e-6);
    LW_CHECK_NEAR(E::EffectiveEnvironment(preview.input, {}), E::EffectiveEnvironment(plain.input, {}), 1e-6);
    harvest.hot_food_active = true;
    const auto used = M::Assemble(harvest, state, consumption_cells, 0.0f, params, {});
    LW_CHECK_NEAR(used.input.hot_food_bonus, M::LimitHotHeat(params.comida_calor, 0.0f, preview.food_cold_room).food, 1e-6);
}

LW_TEST(FoodCard_DrinkAndAlcoholShowTheirEffectiveClocksAndPriority)
{
    namespace M = Longwinter::Mapper;
    using Longwinter::Engine::Thermal::Difficulty;
    M::MapperParams params;
    M::FoodCardContext context{
        .difficulty = Difficulty::Intermediario, .body = -25.0f, .cold_room = 22.0f, .trail_cook = 0.25f,
        .clocks = {.now = 100.0f, .food = 0.0f, .drink = 0.0f, .alcohol = 0.0f}
    };
    LW_CHECK(M::FoodCardLine(M::HotKind::Drink, context, params) ==
        "Longwinter: +3 body warmth now; cold relief +5 for 1 game h.");
    LW_CHECK(M::FoodCardLine(M::HotKind::Alcohol, context, params) ==
        "Longwinter: +2 body warmth now; alcohol cold relief +2 for 0.5 game h.");
    context.warm_sip = 8.0f;
    context.clocks.drink = 100.75f;
    context.clocks.food = 101.0f;
    context.cold_room = 15.0f;
    params.bebida_calor = 7.0f;
    params.bebida_horas = 1.5f;
    params.bebida_teto_horas = 2.0f;
    LW_CHECK(M::FoodCardLine(M::HotKind::Drink, context, params) ==
        "Longwinter: +3 body warmth now; cold relief +5 here, up to +15 for 2 game h (Warm Sip).");
    LW_CHECK(M::FoodCardLine(M::HotKind::Alcohol, context, params) ==
        "Longwinter: +2 body warmth now; alcohol cold relief +0 here, up to +2 for 0.5 game h.");
    params.comida_impulso_ligado = false;
    const auto lasting_only = M::FoodCardLine(M::HotKind::Drink, context, params);
    LW_CHECK(!lasting_only.contains("body warmth now"));
    context.clocks.drink.reset();
    LW_CHECK(M::FoodCardLine(M::HotKind::Drink, context, params).empty());
}

LW_TEST(FoodCard_OnlyEligibleItemsAndOnlyWhenEnabled)
{
    namespace M = Longwinter::Mapper;
    using Longwinter::Engine::Thermal::Difficulty;
    M::MapperParams params;
    M::FoodCardContext context{.difficulty = Difficulty::Basico, .body = -30.0f};
    LW_CHECK(M::FoodCardLine(M::HotKind::Food, context, params).empty());
    params.comida_no_basico = true;
    LW_CHECK(!M::FoodCardLine(M::HotKind::Food, context, params).empty());
    LW_CHECK(M::FoodCardLine(M::HotKind::None, context, params).empty());
    LW_CHECK(M::FoodCardLine(M::HotKind::Refreshing, context, params).empty());
    Longwinter::Engine::Thermal::ThermalParams thermal;
    Longwinter::Apply::ConsequenceParams consequences;
    M::DebugFlags debug;
    Longwinter::Apply::VisualParams visual;
    M::ApplyIni(M::Ini::Parse("[Comida]\nbCartaoCalor = 0\n"), params, thermal, consequences, debug, visual);
    LW_CHECK(!params.comida_cartao);
    LW_CHECK(M::FoodCardLine(M::HotKind::Food, context, params).empty());
    LW_CHECK(M::FindSetting("Comida", "bCartaoCalor") != nullptr);
}

LW_TEST(FoodCard_IdentityRejectsWrongMalformedAndAmbiguousCards)
{
    namespace C = Longwinter::Mapper::FoodCard;
    LW_CHECK(!C::FormId(std::numeric_limits<double>::quiet_NaN()));
    LW_CHECK(!C::FormId(42.75));
    LW_CHECK(!C::FormId(0.0));
    LW_CHECK(!C::FormId(4294967296.0));
    LW_CHECK(C::FormId(-16777215.0) == 0xFF000001u);
    LW_CHECK(C::FormId(4261414913.0) == 0xFE000801u);
    LW_CHECK(C::Matches(42, true, 42, "Stew", "", false));
    LW_CHECK(!C::Matches(42, true, 43, "Stew", "Stew", true));
    LW_CHECK(!C::Matches(42, true, {}, "Stew", "Stew", true));
    LW_CHECK(!C::Matches(42, true, 42, "Stew", "Wine", true));
    LW_CHECK(C::Matches(42, false, {}, "Stew", "Stew", true));
    LW_CHECK(!C::Matches(42, false, {}, "Stew", "Stew", false));
    LW_CHECK(!C::Matches(42, false, {}, "", "", true));
}

LW_TEST(FoodCard_TextSurvivesRecyclingSwitchingAndReopening)
{
    namespace C = Longwinter::Mapper::FoodCard;
    constexpr std::string_view native = "<font>Restore health.</font><br>Regenerate stamina.<br>";
    constexpr std::string_view food = "Longwinter: 4 body warmth now.";
    constexpr std::string_view drink = "Longwinter: 3 body warmth now.";
    const auto first = C::ReplaceLine(native, food);
    LW_CHECK(first == std::string(native) + "<br>" + std::string(food));
    LW_CHECK(!C::ReplaceLine(*first, food));
    const auto switched = C::ReplaceLine(*first, drink);
    LW_CHECK(switched == std::string(native) + "<br>" + std::string(drink));
    LW_CHECK(C::ReplaceLine(*switched, {}) == native);
    LW_CHECK(!C::ReplaceLine(native, {}));
    LW_CHECK(C::ReplaceLine(native, food) == first);
    LW_CHECK(C::ReplaceLine(food, {}) == "");
    LW_CHECK(C::ReplaceLine("Health.<br>Longwinter: 4 body warmth now.<br>Stamina.", {}) == "Health.<br>Stamina.");
    LW_CHECK(!C::ReplaceLine("Adds Longwinter: text.<br>Longwinter: native label.", {}));
}

LW_TEST(FoodImpulse_WarmsInColdAndHeat)
{
    namespace E = Longwinter::Engine::Thermal;
    namespace M = Longwinter::Mapper;
    M::MapperParams m;
    LW_CHECK_NEAR(M::AfterFoodImpulse(-71.0f, M::HotKind::Food, false, E::Difficulty::Realista, m), -67.0f, 1e-6);
    LW_CHECK_NEAR(M::AfterFoodImpulse(40.0f, M::HotKind::Drink, true, E::Difficulty::Intermediario, m), 43.0f, 1e-6);
    LW_CHECK_NEAR(M::AfterFoodImpulse(40.0f, M::HotKind::Alcohol, true, E::Difficulty::Intermediario, m), 42.0f, 1e-6);
}

LW_TEST(FoodImpulse_RepetitionStopsAtTheCapAndCannotReachExhaustion)
{
    namespace E = Longwinter::Engine::Thermal;
    namespace M = Longwinter::Mapper;
    M::MapperParams m;
    float body = 60.0f;
    for (int i = 0; i < 15; ++i) {
        body = M::AfterFoodImpulse(body, M::HotKind::Alcohol, true, E::Difficulty::Realista, m);
    }
    LW_CHECK_NEAR(body, 64.0f, 1e-6);
    m.comida_impulso_teto = 100.0f;
    m.comida_impulso_quente = 200.0f;
    body = M::AfterFoodImpulse(-98.0f, M::HotKind::Food, true, E::Difficulty::Realista, m);
    LW_CHECK(E::ClassifyStage(body) == E::Stage::Superaquecido);
    LW_CHECK_NEAR(M::AfterFoodImpulse(85.0f, M::HotKind::Food, true, E::Difficulty::Realista, m), 85.0f, 1e-6);
}

LW_TEST(FoodImpulse_RefreshingItemsRequireHeatAndDoNotOvercool)
{
    namespace E = Longwinter::Engine::Thermal;
    namespace M = Longwinter::Mapper;
    const M::MapperParams m;
    const float body = 49.0f;
    const float refreshed = M::AfterFoodImpulse(body, M::HotKind::Refreshing, true, E::Difficulty::Realista, m);
    const auto chilled = M::ColdDrink(body, 0.0f, m);
    LW_CHECK_NEAR(refreshed, 47.0f, 1e-6);
    LW_CHECK_NEAR(chilled.body_temp, 29.0f, 1e-6);
    LW_CHECK(chilled.body_temp < refreshed);
    LW_CHECK_NEAR(M::AfterFoodImpulse(26.0f, M::HotKind::Refreshing, true, E::Difficulty::Realista, m), 25.0f, 1e-6);
    LW_CHECK_NEAR(M::AfterFoodImpulse(24.0f, M::HotKind::Refreshing, true, E::Difficulty::Realista, m), 24.0f, 1e-6);
    LW_CHECK_NEAR(M::AfterFoodImpulse(49.0f, M::HotKind::Refreshing, false, E::Difficulty::Realista, m), 49.0f, 1e-6);
    LW_CHECK_NEAR(M::AfterFoodImpulse(49.0f, M::HotKind::None, true, E::Difficulty::Realista, m), 49.0f, 1e-6);
}

LW_TEST(FoodImpulse_FollowsTheFeatureAndBasicDifficultySwitches)
{
    namespace E = Longwinter::Engine::Thermal;
    namespace M = Longwinter::Mapper;
    M::MapperParams m;
    LW_CHECK_NEAR(M::AfterFoodImpulse(-30.0f, M::HotKind::Food, false, E::Difficulty::Basico, m), -30.0f, 1e-6);
    m.comida_no_basico = true;
    LW_CHECK_NEAR(M::AfterFoodImpulse(-30.0f, M::HotKind::Food, false, E::Difficulty::Basico, m), -26.0f, 1e-6);
    m.comida_impulso_ligado = false;
    LW_CHECK_NEAR(M::AfterFoodImpulse(-30.0f, M::HotKind::Food, false, E::Difficulty::Basico, m), -30.0f, 1e-6);
    m.comida_impulso_ligado = true;
    m.comida_ligado = false;
    LW_CHECK_NEAR(M::AfterFoodImpulse(49.0f, M::HotKind::Refreshing, true, E::Difficulty::Realista, m), 49.0f, 1e-6);
}

namespace
{
    namespace A = Longwinter::Apply;
    namespace E = Longwinter::Engine::Thermal;
    namespace M = Longwinter::Mapper;

    // Outside in a snowstorm: the cold side (the perks bench uses the same).
    M::Harvest Cold()
    {
        M::Harvest h;
        h.cell.cell_id = 7;
        h.cell.has_region_weather = true;
        h.cell.region_snow_share = 0.8f;
        h.cell.weather_snow = true;
        h.cell.weather_wind_speed = 0.5f;
        return h;
    }

    // Indoors next to a forge: the warm side.
    M::Harvest Hot()
    {
        M::Harvest h;
        h.cell.cell_id = 8;
        h.cell.interior = true;
        h.heat = { { M::HeatTier::Large, 40.0f }, { M::HeatTier::Large, 60.0f } };
        return h;
    }

    M::Assembled Run(const M::Harvest& h, const M::MapperParams& m, const E::ThermalParams& t)
    {
        M::CellTemperatureState cells;
        return M::Assemble(h, {}, cells, 3.0f, m, t);
    }

    E::ThermalInput Plain(float ambient, E::Difficulty level)
    {
        E::ThermalInput in;
        in.ambient_temp = ambient;
        in.difficulty = level;
        return in;
    }
}

LW_TEST(Fase15_WarmInsideDisplayFollowsTheGameClock)
{
    LW_CHECK_NEAR(M::WarmInsideDisplaySeconds(2.0f, 20.0f), 360.0f, 1.0e-4f);
    LW_CHECK_NEAR(M::WarmInsideDisplaySeconds(0.5f, 10.0f), 180.0f, 1.0e-4f);
    LW_CHECK_NEAR(M::WarmInsideDisplaySeconds(0.5f, 0.0f), 90.0f, 1.0e-4f);
    LW_CHECK_EQ(M::WarmInsideDisplaySeconds(0.0f, 20.0f), 0.0f);
    LW_CHECK_EQ(M::WarmInsideText(1.0f, 0.0f, std::nullopt, true), "Hot food.");
}

LW_TEST(Fase15_AlcoholUsesItsOwnWeakerWarmth)
{
    const auto catalog = M::ParseHotList(M::kVanillaAlcohol);
    LW_CHECK_EQ(catalog.rejected, 0);
    LW_CHECK_EQ(catalog.forms.size(), static_cast<std::size_t>(30));
    bool honningbrew = false;
    for (const auto& ref : catalog.forms) {
        honningbrew = honningbrew || (ref.plugin == "Skyrim.esm" && ref.local_id == 0x0508CA);
        LW_CHECK(!(ref.plugin == "Skyrim.esm" && ref.local_id == 0x064B2E));
    }
    LW_CHECK(honningbrew);

    M::MapperParams mapper;
    mapper.nivel = 2;
    auto harvest = Cold();
    harvest.alcohol_active = true;
    harvest.perk.warm_sip = 8.0f;
    LW_CHECK_NEAR(Run(harvest, mapper, {}).input.hot_drink_bonus, 2.0f, 1.0e-4f);
    harvest.hot_drink_active = true;
    LW_CHECK_NEAR(Run(harvest, mapper, {}).input.hot_drink_bonus, 13.0f, 1.0e-4f);
    LW_CHECK_EQ(M::RenewHotUntil(10.4f, 10.0f, M::kAlcoholHours, M::kAlcoholHours), 10.5f);
    LW_CHECK(M::WarmInsideText(0.0f, 0.0f, 2.0f, true, 0.5f).find("Alcohol warmth") != std::string::npos);
    LW_CHECK_EQ(M::WarmInsideText(0.0f, 1.0f, 13.0f, true, 0.5f).find("Alcohol warmth"), std::string::npos);
}

LW_TEST(Fase15_List_DefaultsRead)
{
    const M::MapperParams m;
    const M::HotList food = M::ParseHotList(m.comida_lista);
    LW_CHECK_EQ(food.rejected, 0);
    LW_CHECK_EQ(food.forms.size(), static_cast<std::size_t>(12));
    bool soup = false;
    bool ash_yam = false;
    bool chowder = false;
    for (const auto& ref : food.forms) {
        soup = soup || (ref.plugin == "Skyrim.esm" && ref.local_id == 0x0F431E);
        ash_yam = ash_yam || (ref.plugin == "Dragonborn.esm" && ref.local_id == 0x03CD5B);
        chowder = chowder || (ref.plugin == "HearthFires.esm" && ref.local_id == 0x00353E);
    }
    LW_CHECK(soup);
    LW_CHECK(ash_yam);
    LW_CHECK(chowder);
    const M::HotList drink = M::ParseHotList(m.bebida_lista);
    LW_CHECK_EQ(drink.rejected, 0);
    LW_CHECK_EQ(drink.forms.size(), static_cast<std::size_t>(1));
    LW_CHECK(drink.forms[0].plugin == "Longwinter_Core.esp");
    LW_CHECK_EQ(drink.forms[0].local_id, static_cast<std::uint32_t>(0x929));
}

LW_TEST(Fase15_List_BadEntryIsCounted)
{
    const M::HotList list = M::ParseHotList("Skyrim.esm|0F431E, nonsense, , HearthFires.esm|00353D");
    LW_CHECK_EQ(list.forms.size(), static_cast<std::size_t>(2));
    LW_CHECK_EQ(list.rejected, 1);
    LW_CHECK_EQ(M::ParseHotList("").forms.size(), static_cast<std::size_t>(0));
    LW_CHECK_EQ(M::ParseHotList("").rejected, 0);
}

// D282: eating again renews and never stacks; the cap is a parameter.
LW_TEST(Fase15_Clock_RenewsAndNeverStacks)
{
    LW_CHECK_NEAR(M::RenewHotUntil(0.0f, 100.0f, 2.0f, 2.0f), 102.0, 1e-4);  // first meal
    LW_CHECK_NEAR(M::RenewHotUntil(102.0f, 101.0f, 2.0f, 2.0f), 103.0, 1e-4); // 1 h left -> full again, not 3 h
    LW_CHECK_NEAR(M::RenewHotUntil(102.0f, 101.0f, 2.0f, 4.0f), 104.0, 1e-4); // a higher cap lets it add up to it
    LW_CHECK_NEAR(M::RenewHotUntil(104.0f, 101.0f, 2.0f, 4.0f), 105.0, 1e-4); // ... and no further
    LW_CHECK_NEAR(M::RenewHotUntil(50.0f, 100.0f, 2.0f, 2.0f), 102.0, 1e-4);  // an old clock starts from now
    LW_CHECK_NEAR(M::RenewHotUntil(0.0f, 100.0f, 2.0f, 1.0f), 102.0, 1e-4);   // a cap below the duration reads as it
    LW_CHECK_NEAR(M::RenewHotUntil(42.0f, 100.0f, 0.0f, 2.0f), 42.0, 1e-6);   // no duration: the clock as it was
    LW_CHECK_NEAR(M::HotHoursLeft(102.0f, 101.0f), 1.0, 1e-6);
    LW_CHECK_NEAR(M::HotHoursLeft(100.0f, 101.0f), 0.0, 1e-6);
}

// D280: the food fills the cold, at its full value in a snowstorm.
LW_TEST(Fase15_Food_WarmsTheCold)
{
    const M::MapperParams m;
    const E::ThermalParams t;
    M::Harvest h = Cold();
    const M::Assembled before = Run(h, m, t);
    LW_CHECK_NEAR(before.input.hot_food_bonus, 0.0, 1e-6);
    h.hot_food_active = true;
    const M::Assembled after = Run(h, m, t);
    LW_CHECK_NEAR(after.input.hot_food_bonus, m.comida_calor, 1e-4);
    LW_CHECK(E::EffectiveEnvironment(after.input, t) > E::EffectiveEnvironment(before.input, t));
}

// D280: on the warm side the food gives nothing.
LW_TEST(Fase15_Food_NothingWhenWarm)
{
    const M::MapperParams m;
    const E::ThermalParams t;
    M::Harvest h = Hot();
    h.hot_food_active = true;
    h.hot_drink_active = true;
    h.perk.warm_sip = m.perk_survival_warm_sip;
    const M::Assembled a = Run(h, m, t);
    LW_CHECK_NEAR(a.input.hot_food_bonus, 0.0, 1e-6);
    LW_CHECK_NEAR(a.input.hot_drink_bonus, 0.0, 1e-6);
}

// D280: only the room the cold leaves, food first, then the drink; the
// magic already filled counts; the severity is undone per degree.
LW_TEST(Fase15_Food_FillsOnlyTheRoom)
{
    const E::ThermalParams t;
    const M::CellClimate open;
    E::ThermalInput in = Plain(-4.0f, E::Difficulty::Intermediario);
    M::HotTaken taken = M::CapHotHeat(10.0f, 5.0f, in, open, t);
    LW_CHECK_NEAR(taken.room, 4.0, 1e-4);
    LW_CHECK_NEAR(taken.food, 4.0, 1e-4);
    LW_CHECK_NEAR(taken.drink, 0.0, 1e-6);
    in.magic_bonus = 2.0f;
    taken = M::CapHotHeat(10.0f, 5.0f, in, open, t);
    LW_CHECK_NEAR(taken.food, 2.0, 1e-4);
    in = Plain(-12.0f, E::Difficulty::Intermediario);
    taken = M::CapHotHeat(10.0f, 5.0f, in, open, t);
    LW_CHECK_NEAR(taken.food, 10.0, 1e-4);
    LW_CHECK_NEAR(taken.drink, 2.0, 1e-4);
    // Realista: -14 x 1.4 = -19.6 of environment, 14 degrees of bonus.
    in = Plain(-14.0f, E::Difficulty::Realista);
    taken = M::CapHotHeat(10.0f, 5.0f, in, open, t);
    LW_CHECK_NEAR(taken.room, 14.0, 1e-3);
    LW_CHECK_NEAR(taken.food, 10.0, 1e-4);
    LW_CHECK_NEAR(taken.drink, 4.0, 1e-3);
}

// D280 (rule of 11-18 for the fire, the same here): hot food and drink never
// take the body to Exhaustion - the environment they leave is never above
// neutral, and the settled body stays below Warm.
LW_TEST(Fase15_Food_NeverLeadsToExhaustion)
{
    const E::ThermalParams t;
    const M::CellClimate open;
    for (const float ambient : { -30.0f, -12.0f, -6.0f, -1.0f }) {
        E::ThermalInput in = Plain(ambient, E::Difficulty::Realista);
        const M::HotTaken taken = M::CapHotHeat(50.0f, 50.0f, in, open, t);
        in.hot_food_bonus = taken.food;
        in.hot_drink_bonus = taken.drink;
        LW_CHECK(E::EffectiveEnvironment(in, t) <= 1e-4f);
        in.prev_body_temp = 0.0f;
        in.delta_seconds = t.tique_segundos * 100000.0f;
        const E::ThermalOutput settled = E::Tick(in, t);
        LW_CHECK(settled.body_temp < E::kStageBorders[4]);
        LW_CHECK(settled.stage != E::Stage::Exaustao);
    }
}

// D282: nothing at the Basic level unless bNoBasico; nothing with the switch off.
LW_TEST(Fase15_Basico_AndTheSwitch)
{
    const E::ThermalParams t;
    M::MapperParams m;
    M::Harvest h = Cold();
    h.hot_food_active = true;
    h.hot_drink_active = true;
    LW_CHECK(M::HotCounts(E::Difficulty::Intermediario, m));
    LW_CHECK(!M::HotCounts(E::Difficulty::Basico, m));
    m.nivel = 0;
    LW_CHECK_NEAR(Run(h, m, t).input.hot_food_bonus, 0.0, 1e-6);
    LW_CHECK_NEAR(Run(h, m, t).input.hot_drink_bonus, 0.0, 1e-6);
    m.comida_no_basico = true;
    LW_CHECK(M::HotCounts(E::Difficulty::Basico, m));
    LW_CHECK(Run(h, m, t).input.hot_food_bonus > 0.0f);
    m = M::MapperParams{};
    m.comida_ligado = false;
    LW_CHECK_NEAR(Run(h, m, t).input.hot_food_bonus, 0.0, 1e-6);
    LW_CHECK_NEAR(Run(h, m, t).input.hot_drink_bonus, 0.0, 1e-6);
}

// Gole Aquecido: the drink alone, the drink with the perk, the perk alone.
LW_TEST(Fase15_WarmSip_WithAndWithoutThePerk)
{
    const M::MapperParams m;
    const E::ThermalParams t;
    M::Harvest h = Cold();
    h.hot_drink_active = true;
    LW_CHECK_NEAR(Run(h, m, t).input.hot_drink_bonus, m.bebida_calor, 1e-4);
    h.perk.warm_sip = m.perk_survival_warm_sip;
    LW_CHECK_NEAR(Run(h, m, t).input.hot_drink_bonus, m.bebida_calor + m.perk_survival_warm_sip, 1e-4);
    h.hot_drink_active = false;
    LW_CHECK_NEAR(Run(h, m, t).input.hot_drink_bonus, 0.0, 1e-6);
}

// D283: the Warm Inside text.
LW_TEST(Fase15_WarmInsideText)
{
    LW_CHECK(M::WarmInsideText(0.0f, 0.0f, 10.0f, true).empty());
    LW_CHECK_EQ(M::WarmInsideText(1.5f, 0.0f, 10.0f, true), std::string("Hot food. Warming you from the inside by 10."));
    LW_CHECK_EQ(M::WarmInsideText(0.0f, 0.5f, 0.0f, true),
        std::string("Hot drink. It only eases the cold, and you are not cold now."));
    LW_CHECK_EQ(M::WarmInsideText(2.0f, 1.0f, 13.0f, false),
        std::string("Hot food and hot drink. It does nothing at this difficulty."));
    LW_CHECK_EQ(M::WarmInsideText(2.0f, 0.0f, 12.0f, true, 0.5f),
        std::string("Hot food and alcohol warmth. Warming you from the inside by 12."));
}

// D283: the seventh line of the reading, only while one runs.
LW_TEST(Fase15_Reading_WarmInsideLine)
{
    A::ReadingInput in;
    const A::ThermometerParams thermometer;
    LW_CHECK_EQ(A::ReadingLines(in, A::ReadingParams{}, thermometer).size(), static_cast<std::size_t>(A::kReadingLines));
    in.hot_food_hours = 1.5f;
    auto lines = A::ReadingLines(in, A::ReadingParams{}, thermometer);
    LW_CHECK_EQ(lines.size(), static_cast<std::size_t>(A::kReadingLines + 1));
    LW_CHECK_EQ(lines.back(), std::string("Warm inside: hot food, 1.5 h left."));
    in.hot_drink_hours = 1.0f / 3.0f;
    lines = A::ReadingLines(in, A::ReadingParams{}, thermometer);
    LW_CHECK_EQ(lines.back(), std::string("Warm inside: hot food (1.5 h) and a hot drink (20 min)."));
    in.hot_food_hours = 0.0f;
    lines = A::ReadingLines(in, A::ReadingParams{}, thermometer);
    LW_CHECK_EQ(lines.back(), std::string("Warm inside: a hot drink, 20 min left."));
}

LW_TEST(Fase15_Ini_Keys)
{
    const auto ini = M::Ini::Parse(
        "[Comida]\nbLigado = 1\nbNoBasico = 1\nfComidaCalor = 12\nfComidaHoras = 3\nfComidaTetoHoras = 4\n"
        "fBebidaCalor = 6\nfBebidaHoras = 1.5\nfBebidaTetoHoras = 2\n"
        "sComidas = Skyrim.esm|0F431E\nsBebidas = Longwinter_Core.esp|000929, Skyrim.esm|0F4314\n");
    M::MapperParams mapper;
    E::ThermalParams thermal;
    A::ConsequenceParams consequences;
    M::DebugFlags debug;
    A::VisualParams visual;
    const auto result = M::ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(result.rejected, 0);
    LW_CHECK(mapper.comida_no_basico);
    LW_CHECK_NEAR(mapper.comida_calor, 12.0, 1e-6);
    LW_CHECK_NEAR(mapper.comida_horas, 3.0, 1e-6);
    LW_CHECK_NEAR(mapper.comida_teto_horas, 4.0, 1e-6);
    LW_CHECK_NEAR(mapper.bebida_calor, 6.0, 1e-6);
    LW_CHECK_NEAR(mapper.bebida_horas, 1.5, 1e-6);
    LW_CHECK_NEAR(mapper.bebida_teto_horas, 2.0, 1e-6);
    LW_CHECK_EQ(mapper.comida_lista, std::string("Skyrim.esm|0F431E"));
    LW_CHECK_EQ(mapper.bebida_lista, std::string("Longwinter_Core.esp|000929, Skyrim.esm|0F4314"));

    const auto bad = M::Ini::Parse("[Comida]\nsComidas = Skyrim.esm|0F431E, nonsense\n");
    M::MapperParams kept;
    const auto refused = M::ApplyIni(bad, kept, thermal, consequences, debug, visual);
    LW_CHECK_EQ(refused.rejected, 1);
    LW_CHECK_EQ(kept.comida_lista, M::MapperParams{}.comida_lista);
}

LW_TEST(FoodImpulse_PreferencesAreOptionalAndRefreshingListsAreValidated)
{
    M::MapperParams mapper;
    E::ThermalParams thermal;
    A::ConsequenceParams consequences;
    M::DebugFlags debug;
    A::VisualParams visual;
    const auto ini = M::Ini::Parse("[Comida]\nbImpulsoLigado = 0\nfImpulsoAlcool = 1.5\nsRefrescantes = Skyrim.esm|064B2E\n");
    const auto result = M::ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(result.rejected, 0);
    LW_CHECK(!mapper.comida_impulso_ligado);
    LW_CHECK_NEAR(mapper.comida_impulso_alcool, 1.5f, 1e-6);
    LW_CHECK_EQ(mapper.comida_refrescante_lista, "Skyrim.esm|064B2E");
    LW_CHECK_EQ(mapper.comida_lista, M::MapperParams{}.comida_lista);

    const auto invalid = M::Ini::Parse("[Comida]\nsRefrescantes = Skyrim.esm|064B2E, broken\n");
    const auto rejected = M::ApplyIni(invalid, mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(rejected.rejected, 1);
    LW_CHECK_EQ(mapper.comida_refrescante_lista, "Skyrim.esm|064B2E");
}

LW_TEST(FoodImpulse_ExposureStillCoolsOnTheNextTick)
{
    M::MapperParams mapper;
    mapper.nivel = 2;
    E::ThermalParams thermal;
    M::ActorThermalState state;
    const float before_meal = -71.0f;
    state.body_temp = M::AfterFoodImpulse(before_meal, M::HotKind::Food, false, E::Difficulty::Realista, mapper);
    LW_CHECK(E::ClassifyStage(before_meal) != E::ClassifyStage(state.body_temp));
    LW_CHECK(E::ClassifyStage(state.body_temp) == E::Stage::Congelando);
    M::CellTemperatureState cells;
    auto harvest = Cold();
    harvest.cell.region_snow_share = 1.0f;
    const auto storm = M::Assemble(harvest, state, cells, 3.0f, mapper, thermal);
    const auto in_air = E::Tick(storm.input, thermal);
    LW_CHECK(in_air.body_temp < state.body_temp);

    harvest.is_swimming = true;
    harvest.activity.swimming = true;
    harvest.water_depth = 90.0f;
    harvest.has_water_flag = true;
    const auto submerged = M::Assemble(harvest, state, cells, 3.0f, mapper, thermal);
    const auto in_water = E::Tick(submerged.input, thermal);
    LW_CHECK(in_water.body_temp < in_air.body_temp);
}
LW_TEST(Fase15_Upgrade_ReleasedSaveStartsWithEmptyClocks)
{
    const M::MapperParams mapper;
    const E::ThermalParams thermal;
    auto harvest = Cold();
    const float now = 11753.5f;
    const float legacy_food_clock = 0.0f;
    const float legacy_drink_clock = 0.0f;
    const float food_left = M::HotHoursLeft(legacy_food_clock, now);
    const float drink_left = M::HotHoursLeft(legacy_drink_clock, now);
    harvest.hot_food_active = food_left > 0.0f;
    harvest.hot_drink_active = drink_left > 0.0f;
    const auto loaded = Run(harvest, mapper, thermal);
    LW_CHECK_NEAR(loaded.input.hot_food_bonus, 0.0f, 1e-6f);
    LW_CHECK_NEAR(loaded.input.hot_drink_bonus, 0.0f, 1e-6f);
    LW_CHECK(M::WarmInsideText(food_left, drink_left, 0.0f, true).empty());
    LW_CHECK_NEAR(M::HotHoursLeft(legacy_food_clock, -1.0f), 0.0f, 1e-6f);
    LW_CHECK_NEAR(M::HotHoursLeft(now + 2.0f, std::numeric_limits<float>::quiet_NaN()), 0.0f, 1e-6f);
    const float renewed = M::RenewHotUntil(legacy_food_clock, now, mapper.comida_horas, mapper.comida_teto_horas);
    harvest.hot_food_active = M::HotHoursLeft(renewed, now) > 0.0f;
    const auto ate = Run(harvest, mapper, thermal);
    const float saved_left = M::HotHoursLeft(renewed, now + 0.5f);
    LW_CHECK_NEAR(ate.input.hot_food_bonus, 10.0f, 1e-6f);
    LW_CHECK_NEAR(saved_left, 1.5f, 1e-6f);
    LW_CHECK_NEAR(M::HotHoursLeft(renewed, now + 2.0f), 0.0f, 1e-6f);
    std::printf("Fase15 legacy: food/drink before=%.1f/%.1f, first meal=+%.1f, reload remaining=%.1f hours\n",
        food_left, drink_left, ate.input.hot_food_bonus, saved_left);
}

LW_TEST(Fase15_Food_RecognizesAnOptionalFireBeforeApplyingWarmth)
{
    const M::MapperParams mapper;
    const E::ThermalParams thermal;
    auto harvest = Hot();
    harvest.external_fires = harvest.heat;
    harvest.heat.clear();
    const auto before = Run(harvest, mapper, thermal);
    harvest.hot_food_active = true;
    harvest.hot_drink_active = true;
    harvest.perk.warm_sip = mapper.perk_survival_warm_sip;
    const auto after = Run(harvest, mapper, thermal);
    const float environment = E::EffectiveEnvironment(before.input, thermal);
    LW_CHECK(environment > 0.0f);
    LW_CHECK_NEAR(after.input.hot_food_bonus, 0.0f, 1e-6f);
    LW_CHECK_NEAR(after.input.hot_drink_bonus, 0.0f, 1e-6f);
    LW_CHECK_NEAR(E::EffectiveEnvironment(after.input, thermal), environment, 1e-6f);
    std::printf("Fase15 optional fire: effective=%.1f, food=%.1f, drink=%.1f\n", environment,
        after.input.hot_food_bonus, after.input.hot_drink_bonus);
}
