// test_mapper_perks.cpp
// D153 - each CSF perk works only in the context its name promises. Every
// perk is checked with and without its context, on the same harvest, so a
// "no bonus" result is the context at work and not a harvest that never
// carried the perk.

#include "TestFramework.h"

#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/Magic.h"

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
