// test_mapper_perks.cpp
// D153 - each CSF perk works only in the context its name promises. Every
// perk is checked with and without its context, on the same harvest, so a
// "no bonus" result is the context at work and not a harvest that never
// carried the perk.

#include "TestFramework.h"

#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/Food.h"
#include "Mapper/Magic.h"
#include "Mapper/Rest.h"

using namespace Longwinter::Mapper;
using namespace Longwinter::Engine::Thermal;

namespace
{
    constexpr std::uint32_t kTentBasicaEncerada = 0x810; // a tent of ours in the camp catalog

    // Outside in a snowstorm: the cold side.
    Harvest Cold()
    {
        Harvest h;
        h.cell.cell_id = 7;
        h.cell.has_region_weather = true;
        h.cell.region_snow_share = 0.8f;
        h.cell.weather_snow = true;
        h.cell.weather_wind_speed = 0.5f;
        return h;
    }

    // Indoors next to a forge: the warm side.
    Harvest Hot()
    {
        Harvest h;
        h.cell.cell_id = 8;
        h.cell.interior = true;
        h.heat = { { HeatTier::Large, 40.0f }, { HeatTier::Large, 60.0f } };
        return h;
    }

    void GiveAllPerks(Harvest& h, const MapperParams& m)
    {
        h.perk.tenacity = m.perk_survival_tenacity;
        h.perk.sealing = m.perk_survival_sealing;
        h.perk.warm_sip = m.perk_survival_warm_sip;
        h.perk.hearth = m.perk_camping_hearth;
        h.perk.rest = m.perk_camping_rest;
        h.perk.conjure = m.perk_camping_conjure;
    }

    Assembled Run(const Harvest& h, const MapperParams& m, const ThermalParams& t)
    {
        CellTemperatureState cells;
        return Assemble(h, {}, cells, 3.0f, m, t);
    }

    float Env(const Assembled& a, const ThermalParams& t)
    {
        return EnvironmentWithoutMagic(a.input, a.sheltered, t);
    }
}

// The two harvests really are on the two sides - the control for every test.
LW_TEST(Mapper_Perks_Control_TheHarvestsAreColdAndHot)
{
    const MapperParams m;
    const ThermalParams t;
    LW_CHECK(Env(Run(Cold(), m, t), t) < 0.0f);
    LW_CHECK(Env(Run(Hot(), m, t), t) > 0.0f);
}

LW_TEST(Perks_RainwiseAffectsRainOnCoveredTorsoOnly)
{
    MapperParams m;
    ThermalParams t;
    Harvest h = Cold();
    h.cell.weather_rain = true;
    h.cell.weather_snow = false;
    ClothingPiece coat;
    coat.armor_class = ArmorClass::Clothing;
    coat.slot_mask = Slot::kBody;
    h.clothing.push_back(coat);
    const auto before = Run(h, m, t);
    h.perk.rainwise = m.perk_rainwise;
    const auto after = Run(h, m, t);
    LW_CHECK(before.wet.wetting > 0.0f);
    LW_CHECK_NEAR(after.wet.wetting, before.wet.wetting * 0.85f, 1e-6);
    LW_CHECK_NEAR(after.wet.rainwise_stopped, before.wet.wetting * 0.15f, 1e-6);
    LW_CHECK_EQ(before.input.clothing_insulation, after.input.clothing_insulation);
    LW_CHECK_EQ(before.input.clothing_sealing, after.input.clothing_sealing);
    h.clothing.clear();
    LW_CHECK_EQ(Run(h, m, t).wet.rainwise_stopped, 0.0f);
    coat.outer_cloak = true;
    coat.slot_mask = Slot::kCloakSlot;
    h.clothing.push_back(coat);
    LW_CHECK(Run(h, m, t).wet.rainwise_stopped > 0.0f);
    h.cell.weather_rain = false;
    h.cell.weather_snow = true;
    LW_CHECK_EQ(Run(h, m, t).wet.rainwise_stopped, 0.0f);
    h.activity.swimming = true;
    LW_CHECK_EQ(Run(h, m, t).wet.wetness, 1.0f);
    LW_CHECK_EQ(Run(h, m, t).wet.rainwise_stopped, 0.0f);
    h.activity.swimming = false;
    h.water_depth = 0.50f * kUnitsPerMeter;
    const auto wading = Run(h, m, t);
    h.perk.rainwise = 0.0f;
    LW_CHECK_NEAR(wading.wet.water_wetting, Run(h, m, t).wet.water_wetting, 1e-6);
}

LW_TEST(Perks_DryGearLeavesAirMagicAndHeatAlone)
{
    const MapperParams m;
    WetnessEnvironment env;
    env.heat_received = 60.0f;
    env.magic_heat = 12.0f;
    env.own_fire_heat = 30.0f;
    const auto before = StepWetnessDetailed(0.8f, 0.3f, env, 3.0f, m);
    env.dry_gear = m.perk_dry_gear;
    const auto after = StepWetnessDetailed(0.8f, 0.3f, env, 3.0f, m);
    const auto expected = before.dry_heat * (30.0f / 72.0f) * 0.25f;
    LW_CHECK_NEAR(after.dry_gear_added, expected, 1e-6);
    LW_CHECK_NEAR(after.drying - before.drying, expected, 1e-6);
    LW_CHECK_EQ(after.dry_air, before.dry_air);
    LW_CHECK_EQ(after.evaporation, before.evaporation);
    env.own_fire_heat = 0.0f;
    LW_CHECK_EQ(StepWetnessDetailed(0.8f, 0.3f, env, 3.0f, m).drying, before.drying);
    env.own_fire_heat = 30.0f;
    env.exposed_rain = true;
    LW_CHECK_EQ(StepWetnessDetailed(0.8f, 0.3f, env, 3.0f, m).dry_gear_added, 0.0f);

    Harvest harvest = Hot();
    const ThermalParams thermal;
    const auto heat_before = Run(harvest, m, thermal);
    harvest.perk.dry_gear = m.perk_dry_gear;
    LW_CHECK_EQ(Run(harvest, m, thermal).wet.dry_gear_added, 0.0f);
    harvest.heat[0].own_lit_fire = true;
    const auto own_fire = Run(harvest, m, thermal);
    LW_CHECK(own_fire.wet.dry_gear_added > 0.0f);
    LW_CHECK_EQ(SumHeatSources(heat_before.input.heat_sources, thermal), SumHeatSources(own_fire.input.heat_sources, thermal));
}

LW_TEST(Perks_TrailCookBoostsOnlyTheFoodImpulseAndHonorsItsCeiling)
{
    MapperParams m;
    m.comida_impulso_quente = 8.0f;
    m.comida_impulso_teto = 20.0f;
    constexpr auto level = Difficulty::Intermediario;
    LW_CHECK_EQ(AfterFoodImpulse(0.0f, HotKind::Food, false, level, m), 8.0f);
    LW_CHECK_EQ(AfterFoodImpulse(0.0f, HotKind::Food, false, level, m, m.perk_trail_cook), 10.0f);
    LW_CHECK_EQ(AfterFoodImpulse(17.0f, HotKind::Food, false, level, m, m.perk_trail_cook), 20.0f);
    LW_CHECK_EQ(AfterFoodImpulse(24.0f, HotKind::Food, false, level, m, m.perk_trail_cook), 24.0f);
    for (const auto kind : { HotKind::None, HotKind::Drink, HotKind::Alcohol, HotKind::Refreshing }) {
        LW_CHECK_EQ(AfterFoodImpulse(16.0f, kind, true, level, m, m.perk_trail_cook),
            AfterFoodImpulse(16.0f, kind, true, level, m));
    }
    m.comida_impulso_ligado = false;
    LW_CHECK_EQ(AfterFoodImpulse(0.0f, HotKind::Food, false, level, m, m.perk_trail_cook), 0.0f);
}

LW_TEST(Perks_SeasonedRestScalesAnExistingCapAndLeavesDecayAlone)
{
    const MapperParams m;
    const auto base = RestCapSeconds(10.0f, m, 20.0f);
    const auto advanced = RestCapSeconds(10.0f, m, 20.0f, m.perk_seasoned_rest);
    LW_CHECK(base > 0.0f);
    LW_CHECK_NEAR(advanced, base * 1.2f, 1e-4);
    LW_CHECK_NEAR(RestCapSeconds(10.0f, m, 20.0f, 2.0f), advanced, 1e-6);
    LW_CHECK_EQ(RestCapSeconds(0.0f, m, 20.0f, m.perk_seasoned_rest), 0.0f);
    const auto after_sleep = RestOnSleep(0.0f, true, advanced);
    LW_CHECK_EQ(after_sleep, advanced);
    LW_CHECK_EQ(StepRest(after_sleep, false, 0.0f, 1.0f, m), after_sleep - 1.0f);
}

// Tenacidade ao Frio: insulation on the cold side, none on the warm side
// (there insulation RETAINS heat).
LW_TEST(Mapper_Perks_Tenacity_ColdSideOnly)
{
    const MapperParams m;
    const ThermalParams t;
    Harvest cold = Cold();
    const float base_cold = Run(cold, m, t).input.clothing_insulation;
    cold.perk.tenacity = m.perk_survival_tenacity;
    LW_CHECK_NEAR(Run(cold, m, t).input.clothing_insulation, base_cold + m.perk_survival_tenacity, 1e-5);

    Harvest hot = Hot();
    const float base_hot = Run(hot, m, t).input.clothing_insulation;
    hot.perk.tenacity = m.perk_survival_tenacity;
    LW_CHECK_NEAR(Run(hot, m, t).input.clothing_insulation, base_hot, 1e-6);
}

// Costura Vedada: sealing on the cold side only (sealing blocks the wind,
// and on the warm side the wind is what cools).
LW_TEST(Mapper_Perks_Sealing_ColdSideOnly)
{
    const MapperParams m;
    const ThermalParams t;
    Harvest cold = Cold();
    const float base_cold = Run(cold, m, t).input.clothing_sealing;
    cold.perk.sealing = m.perk_survival_sealing;
    LW_CHECK_NEAR(Run(cold, m, t).input.clothing_sealing, base_cold + m.perk_survival_sealing, 1e-5);

    Harvest hot = Hot();
    const float base_hot = Run(hot, m, t).input.clothing_sealing;
    hot.perk.sealing = m.perk_survival_sealing;
    LW_CHECK_NEAR(Run(hot, m, t).input.clothing_sealing, base_hot, 1e-6);
}

// Gole Aquecido: only with a hot drink active. D280 (Fase 15): the drink
// has its own heat now, and the perk adds to it.
LW_TEST(Mapper_Perks_WarmSip_OnlyWithAHotDrink)
{
    const MapperParams m;
    const ThermalParams t;
    Harvest h = Cold();
    h.perk.warm_sip = m.perk_survival_warm_sip;
    LW_CHECK_NEAR(Run(h, m, t).input.hot_drink_bonus, 0.0, 1e-6);
    h.hot_drink_active = true;
    LW_CHECK_NEAR(Run(h, m, t).input.hot_drink_bonus, m.bebida_calor + m.perk_survival_warm_sip, 1e-4);
}

// Fogueira Duradoura: insulation only with our campfire inside the camp
// radius, and only on the cold side.
LW_TEST(Mapper_Perks_Hearth_OnlyByTheCampfire)
{
    const MapperParams m;
    const ThermalParams t;
    Harvest h = Cold();
    const float base = Run(h, m, t).input.clothing_insulation;
    h.perk.hearth = m.perk_camping_hearth;
    LW_CHECK_NEAR(Run(h, m, t).input.clothing_insulation, base, 1e-6); // no campfire
    h.campfire_distance_units = (m.acampamento_raio_metros + 5.0f) * kUnitsPerMeter;
    LW_CHECK_NEAR(Run(h, m, t).input.clothing_insulation, base, 1e-6); // out of the radius
    h.campfire_distance_units = 2.0f * kUnitsPerMeter;
    const Assembled near = Run(h, m, t);
    LW_CHECK(Env(near, t) < 0.0f); // the distance alone adds no heat term here
    LW_CHECK_NEAR(near.input.clothing_insulation, base + m.perk_camping_hearth, 1e-5);

    Harvest hot = Hot();
    const float base_hot = Run(hot, m, t).input.clothing_insulation;
    hot.perk.hearth = m.perk_camping_hearth;
    hot.campfire_distance_units = 2.0f * kUnitsPerMeter;
    LW_CHECK_NEAR(Run(hot, m, t).input.clothing_insulation, base_hot, 1e-6);
}

// Descanso Revigorante: sealing only in camp (a tent of ours in the camp
// radius), and only on the cold side.
LW_TEST(Mapper_Perks_Rest_OnlyInCamp)
{
    const MapperParams m;
    const ThermalParams t;
    Harvest h = Cold();
    const float base = Run(h, m, t).input.clothing_sealing;
    h.perk.rest = m.perk_camping_rest;
    LW_CHECK_NEAR(Run(h, m, t).input.clothing_sealing, base, 1e-6);
    h.camp_pieces = { { kTentBasicaEncerada, 3.0f * kUnitsPerMeter } };
    LW_CHECK_NEAR(Run(h, m, t).input.clothing_sealing, base + m.perk_camping_rest, 1e-5);
}

// The perk follows the same boundary as the field's thermal protection.
LW_TEST(Mapper_Perks_Conjure_OnlyInsideAConjuredShelter)
{
    const MapperParams m;
    const ThermalParams t;
    const auto perk_part = [](const Assembled& a) { return a.input.magic_bonus - a.shelter_heat_offset - a.magic.bonus; };
    Harvest h = Cold();
    h.perk.conjure = m.perk_camping_conjure;
    LW_CHECK_NEAR(perk_part(Run(h, m, t)), 0.0, 1e-5); // no shelter at all
    h.conjured = { { ConjuredShelter::Menor, 1.0f * kUnitsPerMeter } };
    LW_CHECK_NEAR(perk_part(Run(h, m, t)), 0.0, 1e-5); // a conjured piece, but no shelter applied
    Shelter tent;
    tent.grade = ShelterGrade::Basica;
    h.shelters = { { tent, 1.0f * kUnitsPerMeter } };
    LW_CHECK_NEAR(perk_part(Run(h, m, t)), 0.0, 1e-5); // the actor is in a physical tent
    const Shelter field{ ShelterGrade::Avancada, ShelterMaterial::Encerada, TentModel::Conjurado };
    h.shelters.push_back({ field, 1.0f * kUnitsPerMeter });
    LW_CHECK_NEAR(perk_part(Run(h, m, t)), m.perk_camping_conjure, 1e-4);
    h.shelters.back().distance_units = 500.0f * kUnitsPerMeter;
    LW_CHECK_NEAR(perk_part(Run(h, m, t)), 0.0, 1e-5);
}

// Item 2's instrument: a MapperParams that differs in one field is not equal
// to the default - the whole-struct comparison does see a change.
LW_TEST(Mapper_Params_Equality_SeesOneField)
{
    MapperParams changed;
    LW_CHECK(changed == MapperParams{});
    changed.perk_camping_rest += 0.01f;
    LW_CHECK(!(changed == MapperParams{}));
    MapperParams flag;
    flag.csf_ligado = !flag.csf_ligado;
    LW_CHECK(!(flag == MapperParams{}));
}
