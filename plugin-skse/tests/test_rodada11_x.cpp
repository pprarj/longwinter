#include "TestFramework.h"

#include "Apply/StageEffect.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/CampPlan.h"

#include <cstdio>

namespace
{
    namespace M = Longwinter::Mapper;
    namespace T = Longwinter::Engine::Thermal;
    namespace A = Longwinter::Apply;

    M::Assembled Assemble(const M::Harvest& harvest, const M::MapperParams& mapper = {})
    {
        M::CellTemperatureState cells;
        return M::Assemble(harvest, { .body_temp = -12.0f }, cells, 3.0f, mapper, {});
    }

    M::Harvest Cold()
    {
        M::Harvest harvest;
        harvest.cell.weather_snow = true;
        harvest.cell.weather_wind_speed = 0.098f;
        harvest.cell.has_region_weather = true;
        harvest.cell.region_snow_share = 1.0f;
        return harvest;
    }
}

LW_TEST(Rodada11X_PhysicalCatalogShowsActualAirAndCapsTheFire)
{
    M::MapperParams mapper;
    mapper.nivel = 2;
    // Readings at 19:39:26 in the author's boot, sampled at one common point.
    M::Harvest exposed;
    exposed.cell.cell_id = 0x008ECC;
    exposed.cell.has_region_weather = true;
    exposed.cell.region_snow_share = 0.353f;
    exposed.cell.has_ground_snow = true;
    exposed.cell.ground_snow = 0.941f;
    exposed.cell.weather_pleasant = true;
    exposed.cell.weather_wind_speed = 0.098f;
    exposed.cell.game_hour = 14.82f;
    const auto sky = Assemble(exposed, mapper);
    int reviewed = 0;
    for (const auto& entry : M::CampCatalog()) {
        if (entry.kind != M::CampPieceKind::Tent) {
            continue;
        }
        auto pitched = exposed;
        pitched.shelters.push_back({ { entry.grade, entry.material, M::TentModel::Proprio }, 0.0f });
        const auto bare = Assemble(pitched, mapper);
        pitched.heat.push_back({ M::HeatTier::Large, 0.0f });
        const auto fire = Assemble(pitched, mapper);
        LW_CHECK_EQ(bare.thermometer_outdoor, sky.thermometer_ambient);
        const float wind_saved = bare.sheltered.wind_raw - sky.input.wind_raw;
        const float expected = bare.sheltered.ambient_temp > bare.place_ambient
            ? bare.sheltered.ambient_temp : bare.sheltered.ambient_temp + wind_saved;
        LW_CHECK_NEAR(bare.thermometer_ambient, expected, 0.01f);
        LW_CHECK(bare.thermometer_ambient > sky.thermometer_ambient);
        LW_CHECK(fire.thermometer_ambient > bare.thermometer_ambient);
        LW_CHECK(fire.thermometer_ambient <= T::ThermalParams{}.teto_fogo);
        LW_CHECK_EQ(bare.wet.wetting, 0.0f);
        if (entry.material == M::ShelterMaterial::Forrada) {
            const float log_expected = entry.grade == M::ShelterGrade::Especial ? -5.0f :
                entry.grade == M::ShelterGrade::Avancada ? -21.42857f : -35.71429f;
            LW_CHECK_NEAR(bare.thermometer_ambient, log_expected, 0.01f);
        }
        ++reviewed;
        std::printf("X physical %s outdoor=%.2f tent=%.2f fire=%.2f wetting=%.5f\n", entry.editor_id,
            sky.thermometer_ambient, bare.thermometer_ambient, fire.thermometer_ambient, bare.wet.wetting);
    }
    LW_CHECK_EQ(reviewed, 7);
}

LW_TEST(Rodada11X_WindShowsWithoutTheFloorOrPersonalInsulation)
{
    M::MapperParams mapper;
    mapper.abrigo_basica.piso = -200.0f;
    auto harvest = Cold();
    const auto open = Assemble(harvest, mapper);
    harvest.shelters.push_back({ { M::ShelterGrade::Basica, M::ShelterMaterial::Encerada, M::TentModel::Proprio }, 0.0f });
    auto tent = Assemble(harvest, mapper);
    LW_CHECK_EQ(tent.sheltered.ambient_temp, open.place_ambient);
    const float wind_saved = tent.sheltered.wind_raw - open.input.wind_raw;
    LW_CHECK(wind_saved > 0.0f);
    LW_CHECK_NEAR(tent.thermometer_ambient - open.thermometer_ambient, wind_saved, 0.002f);
    harvest.race_editor_id = "NordRace";
    harvest.activity.running = true;
    const auto moving = Assemble(harvest, mapper);
    LW_CHECK_EQ(moving.thermometer_ambient, tent.thermometer_ambient);
    harvest.shelters.clear();
    harvest.cell.interior = true;
    const auto indoor = Assemble(harvest, mapper);
    LW_CHECK_EQ(indoor.thermometer_ambient, indoor.thermometer_outdoor);
    std::printf("X wind only open=%.2f sheltered=%.2f persisted_wind=%.2f\n",
        open.thermometer_ambient, tent.thermometer_ambient, tent.sheltered.wind_raw);
}

LW_TEST(Rodada11X_LesserFieldProtectsBetweenCanvasAndVisibleWall)
{
    const auto fit = M::ConjuredBarrierOf(M::ShelterGrade::Avancada);
    LW_CHECK_NEAR(fit.Radius(), 346.4f, 0.01f);
    LW_CHECK(365.0f > fit.Radius());
    LW_CHECK(M::InsideLesserField(365, 0, 75));
    LW_CHECK(!M::InsideLesserField(387, 0, 75));
    LW_CHECK(M::InsideLesserField(0, -360, 75));
    LW_CHECK(M::InsideLesserField(130, 0, 0));
    LW_CHECK(M::InsideLesserField(350, 0, 0));
    LW_CHECK(!M::InsideLesserField(357, 0, 0));
    LW_CHECK(M::InsideLesserField(392, 0, fit.Height()));
    LW_CHECK(!M::InsideLesserField(402, 0, fit.Height()));
    LW_CHECK(!M::InsideLesserField(0, 0, fit.Height() + 1.0f));
    LW_CHECK(!M::InsideLesserField(0, 0, -71.0f));
    M::MapperParams mapper;
    mapper.abrigo_avancada.piso = -200.0f;
    auto harvest = Cold();
    const auto outside = Assemble(harvest, mapper);
    harvest.shelters.push_back({ { M::ShelterGrade::Avancada, M::ShelterMaterial::Encerada, M::TentModel::Conjurado }, fit.Radius() });
    const auto protected_air = Assemble(harvest, mapper);
    LW_CHECK(protected_air.thermometer_ambient > outside.thermometer_ambient);
    LW_CHECK(T::EffectiveEnvironment(protected_air.input, {}) > T::EffectiveEnvironment(outside.input, {}));
    LW_CHECK_EQ(protected_air.wet.wetting, 0.0f);
    LW_CHECK(protected_air.input.heat_sources.empty());
    harvest.shelters.clear();
    LW_CHECK_EQ(Assemble(harvest, mapper).thermometer_ambient, outside.thermometer_ambient);
    std::printf("X conjured no fire outdoor=%.2f field=%.2f body_gain=%.2f\n", outside.thermometer_ambient,
        protected_air.thermometer_ambient, T::EffectiveEnvironment(protected_air.input, {}) - T::EffectiveEnvironment(outside.input, {}));
}

LW_TEST(Rodada11X_MakeshiftBedFollowsTheSurveyedSlopeWithoutRotatingTheShell)
{
    const auto* item = M::FindCampKit(0x8EC);
    LW_CHECK(item != nullptr);
    M::MountPlan plan;
    plan.tent = M::MountTake{ item, 0 };
    plan.tent_model = M::TentModel::Proprio;
    const M::SiteAnchor anchor{ 0.0f, 0.0f, 0.0f };
    M::MapperParams mapper;
    auto laid = M::LayoutBlueprint(anchor, plan, mapper);
    M::SiteSurvey survey;
    survey.pieces.resize(laid.size());
    constexpr float grade = 0.3639702f; // tan(20 degrees)
    auto& surveyed_tent = survey.pieces.front();
    const auto points = M::FootprintSamples(laid.front());
    for (std::size_t i = 0; i < points.size(); ++i) {
        auto& sample = surveyed_tent.samples[i];
        sample.has_ground = true;
        sample.x = points[i].x;
        sample.y = points[i].y;
        sample.ground_z = sample.y * grade;
        sample.normal_z = 0.9396926f;
        sample.normal_y = -0.3420201f;
    }
    M::AssignSupports(laid, survey, plan, mapper);
    LW_CHECK(laid.front().floor.has_value());
    LW_CHECK_EQ(laid.front().tilt.x, 0.0f);
    auto bed = M::LayoutBeds(anchor, plan, mapper).front();
    const float lift = M::BedSpotLiftUnits(item->grade, plan.tent_model);
    M::SeatOnFloor(bed, *laid.front().floor, lift);
    LW_CHECK_EQ(bed.x, 0.0f);
    LW_CHECK_EQ(bed.y, 0.0f);
    LW_CHECK_NEAR(std::abs(bed.tilt.x), 0.34906585f, 0.001f);
    LW_CHECK_NEAR(*bed.support_z, lift, 0.01f);
    surveyed_tent.samples.back().ground_z += 12.0f;
    laid = M::LayoutBlueprint(anchor, plan, mapper);
    M::AssignSupports(laid, survey, plan, mapper);
    LW_CHECK(!laid.front().floor.has_value());
}

LW_TEST(Rodada11X_WalkingStickCarriesOneAbilityThroughCombatAndLoad)
{
    LW_CHECK(A::PlanCarry(true, false, true) == A::CarryAction::Add); // equip or reload a missing ability
    LW_CHECK(A::PlanCarry(true, true, true) == A::CarryAction::Keep); // carried and need no duplicate
    LW_CHECK(A::PlanCarry(true, true, false) == A::CarryAction::Remove); // unequip, combat, or load with no stick
    LW_CHECK(A::PlanCarry(true, false, false) == A::CarryAction::Keep);
    LW_CHECK(A::PlanCarry(true, false, true) == A::CarryAction::Add); // leave combat with stick in hand
}
