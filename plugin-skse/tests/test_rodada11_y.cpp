#include "TestFramework.h"

#include "Apply/StageEffect.h"
#include "Apply/WalkingStick.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/CampPlan.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace
{
    namespace M = Longwinter::Mapper;
    namespace T = Longwinter::Engine::Thermal;
    namespace A = Longwinter::Apply;

    M::Harvest Frost(float wind)
    {
        M::Harvest harvest;
        harvest.cell.cell_id = 0x008ECC;
        harvest.cell.has_region_weather = true;
        harvest.cell.region_snow_share = 0.353f;
        harvest.cell.has_ground_snow = true;
        harvest.cell.ground_snow = 0.941f;
        harvest.cell.weather_pleasant = true;
        harvest.cell.weather_wind_speed = wind;
        harvest.cell.game_hour = 14.82f;
        return harvest;
    }

    M::Assembled Read(const M::Harvest& harvest)
    {
        M::CellTemperatureState cells;
        M::MapperParams mapper;
        mapper.nivel = 2;
        return M::Assemble(harvest, { .body_temp = -12.0f }, cells, 3.0f, mapper, {});
    }

    M::SiteSample Ground(float x, float y, const M::SiteAnchor& anchor, float grade)
    {
        M::SiteSample point;
        point.has_ground = true;
        point.x = x;
        point.y = y;
        const float dx = std::sin(anchor.heading), dy = std::cos(anchor.heading);
        point.normal_z = 1.0f / std::hypot(1.0f, grade);
        point.normal_x = -grade * dx * point.normal_z;
        point.normal_y = -grade * dy * point.normal_z;
        point.ground_z = -12150.0f + grade * ((x - anchor.x) * dx + (y - anchor.y) * dy);
        point.land_z = point.solid_z = point.ground_z;
        return point;
    }

    M::SiteSurvey Survey(const M::SiteAnchor& anchor, const std::vector<M::LaidPiece>& pieces,
        float grade, bool spectral, bool fitted)
    {
        M::SiteSurvey survey;
        survey.lined_anchor = anchor;
        survey.fitted_floor = fitted;
        for (const auto& piece : pieces) {
            M::PieceSurvey samples;
            samples.role = piece.role;
            samples.footprint_m = piece.footprint_m;
            const auto points = M::FootprintSamples(piece);
            for (std::size_t i = 0; i < points.size(); ++i) {
                samples.samples[i] = Ground(points[i].x, points[i].y, anchor, grade);
            }
            samples.has_door = piece.has_door;
            samples.door = Ground(piece.door_x, piece.door_y, anchor, grade);
            survey.pieces.push_back(samples);
        }
        if (fitted) {
            for (const auto& point : M::LinedFloorPoints(anchor, pieces, spectral)) {
                survey.lined_floor.push_back(Ground(point.x, point.y, anchor, grade));
            }
            const auto approach = M::LinedApproachPoints(anchor, pieces.front().scale, spectral);
            for (std::size_t i = 0; i < approach.size(); ++i) {
                survey.lined_approach[i] = Ground(approach[i].x, approach[i].y, anchor, grade);
            }
        }
        return survey;
    }
}

LW_TEST(Rodada11Y_LesserShelterTwoLevelsUseLocalColdWithoutFireOrWind)
{
    for (const float wind : { 0.098f, 0.0f }) {
        auto harvest = Frost(wind);
        const auto outside = Read(harvest);
        harvest.shelters.push_back({ { M::ShelterGrade::Avancada, M::ShelterMaterial::Encerada,
            M::TentModel::Conjurado }, 290.0f });
        const auto field = Read(harvest);
        harvest.lesser_canvas = true;
        const auto canvas = Read(harvest);
        LW_CHECK_NEAR(outside.thermometer_ambient, -39.0f, 0.01f);
        LW_CHECK_NEAR(field.thermometer_ambient, -26.0f, 0.01f);
        LW_CHECK_NEAR(canvas.thermometer_ambient, -16.0f, 0.01f);
        LW_CHECK_EQ(field.input.ambient_temp, field.thermometer_ambient);
        LW_CHECK_EQ(canvas.input.ambient_temp, canvas.thermometer_ambient);
        LW_CHECK_EQ(canvas.wet.wetting, field.wet.wetting);
        LW_CHECK(canvas.input.heat_sources.empty());
        LW_CHECK(T::EffectiveEnvironment(field.input, {}) > T::EffectiveEnvironment(outside.input, {}));
        LW_CHECK(T::EffectiveEnvironment(canvas.input, {}) > T::EffectiveEnvironment(field.input, {}));
        std::printf("Y lesser wind=%.3f here=%.2f/%.2f/%.2f effective=%.2f/%.2f/%.2f\n",
            wind, outside.thermometer_ambient, field.thermometer_ambient, canvas.thermometer_ambient,
            T::EffectiveEnvironment(outside.input, {}), T::EffectiveEnvironment(field.input, {}),
            T::EffectiveEnvironment(canvas.input, {}));
        harvest.shelters.clear();
        LW_CHECK_EQ(Read(harvest).thermometer_ambient, outside.thermometer_ambient);
    }

    M::Harvest warm;
    warm.cell.weather_pleasant = true;
    warm.shelters.push_back({ { M::ShelterGrade::Avancada, M::ShelterMaterial::Encerada,
        M::TentModel::Conjurado }, 0.0f });
    const auto field = Read(warm);
    warm.lesser_canvas = true;
    LW_CHECK_EQ(Read(warm).thermometer_ambient, field.thermometer_ambient);
    warm = Frost(0.098f);
    warm.shelters.push_back({ { M::ShelterGrade::Especial, M::ShelterMaterial::Encerada,
        M::TentModel::Conjurado }, 0.0f });
    warm.heat.push_back({ M::HeatTier::Large, 150.0f });
    const auto greater = Read(warm);
    warm.lesser_canvas = true;
    LW_CHECK_EQ(Read(warm).thermometer_ambient, greater.thermometer_ambient);
    LW_CHECK_EQ(Read(warm).input.ambient_temp, greater.input.ambient_temp);
}

LW_TEST(Rodada11Y_LesserVeilExcludesTheApproachSidesAndRoof)
{
    LW_CHECK(M::UnderLesserCanvas(0.0f, 90.0f, 0.0f));
    LW_CHECK(M::UnderLesserCanvas(-75.0f, 140.0f, 0.0f));
    LW_CHECK(!M::UnderLesserCanvas(100.0f, 90.0f, 0.0f));
    LW_CHECK(!M::UnderLesserCanvas(0.0f, -15.0f, 0.0f));
    LW_CHECK(!M::UnderLesserCanvas(0.0f, 200.0f, 0.0f));
    LW_CHECK(!M::UnderLesserCanvas(0.0f, 90.0f, 169.0f));
    LW_CHECK(!M::UnderLesserCanvas(95.0f, 178.0f, 0.0f));
    LW_CHECK(M::UnderLesserCanvas(135.0f, 0.0f, 0.0f, 1.5707963f, 1.5f));
    LW_CHECK(!M::UnderLesserCanvas(-135.0f, 0.0f, 0.0f, 1.5707963f, 1.5f));
}

LW_TEST(Rodada11Y_WaxedApronSeatsClothAndBedsWithoutAdmittingSteps)
{
    const M::MapperParams params;
    M::MountPlan plan;
    for (const auto& entry : M::CampCatalog()) {
        if (entry.kind == M::CampPieceKind::Tent && entry.grade == M::ShelterGrade::Especial
            && entry.material == M::ShelterMaterial::Encerada) {
            plan.tent = M::MountTake{ &entry, 0 };
        }
    }
    plan.tent_model = M::TentModel::Proprio;
    LW_CHECK(M::HasFittedWaxedFloor(plan));
    LW_CHECK(!M::HasLinedFloor(plan));
    const M::SiteAnchor anchor{ 65509.8f, 99451.5f, -0.0933f };
    auto pieces = M::LayoutBlueprint(anchor, plan, params);
    LW_CHECK_EQ(pieces.size(), 5);
    const float run = std::hypot(pieces.front().door_x - anchor.x, pieces.front().door_y - anchor.y);
    const float grade = 0.62f * M::kUnitsPerMeter / run;
    const auto original = Survey(anchor, pieces, -grade, false, false);
    const auto old = M::ValidateSite(original, params);
    LW_CHECK(old.refusal == M::SiteRefusal::DoorSlope);
    LW_CHECK_NEAR(old.measured, -0.62f, 0.001f);
    const auto ramp = Survey(anchor, pieces, -grade, false, true);
    LW_CHECK(M::ValidateSite(ramp, params).Valid());
    M::AssignSupports(pieces, ramp, plan, params);
    for (const auto& piece : pieces) {
        LW_CHECK(piece.floor.has_value() && piece.support_z.has_value());
        LW_CHECK_NEAR(piece.floor->SlopeDegrees(), std::atan(grade) * 57.29578f, 0.05f);
    }
    std::printf("Y waxed raw_door=%.2f slope=%.2f fitted_step=%.4f beds=%zu\n", old.measured,
        pieces.front().floor->SlopeDegrees(), M::LinedEntrance(ramp, *pieces.front().floor, params).measured, pieces.size() - 1);

    auto step = ramp;
    for (auto& point : step.lined_approach) {
        point.ground_z -= 50.0f;
    }
    LW_CHECK(M::ValidateSite(step, params).refusal == M::SiteRefusal::DoorSlope);
    auto water = ramp;
    water.lined_floor[24].water_depth_m = 0.3f;
    LW_CHECK(M::ValidateSite(water, params).refusal == M::SiteRefusal::Water);
    auto blocked = ramp;
    blocked.lined_floor[24].obstacle_above_m = 1.0f;
    LW_CHECK(M::ValidateSite(blocked, params).refusal == M::SiteRefusal::Obstacle);
    LW_CHECK(M::ValidateSite(Survey(anchor, pieces, 0.5f, false, true), params).refusal == M::SiteRefusal::Slope);

    plan.campfire = true;
    plan.firewood_takes = { { 0, 2 } };
    for (const auto& entry : M::CampCatalog()) {
        if (entry.kind == M::CampPieceKind::Station && entry.station == M::StationKind::Alchemy) {
            plan.stations.push_back({ &entry, 0 });
            break;
        }
    }
    auto full = M::LayoutBlueprint(anchor, plan, params);
    const auto full_site = Survey(anchor, full, -grade, false, true);
    LW_CHECK(M::ValidateSite(full_site, params).Valid());
    M::AssignSupports(full, full_site, plan, params);
    const auto station = std::ranges::find(full, M::LaidRole::Station, &M::LaidPiece::role);
    LW_CHECK(station != full.end() && station->floor.has_value() && station->support_z.has_value());
    LW_CHECK(M::AlchemyArtPose(*station).support_z.has_value());
}

LW_TEST(Rodada11Y_GreaterCampOriginalPointAndDeterministicFallback)
{
    const M::MapperParams params;
    const M::Shelter camp{ M::ShelterGrade::Especial, M::ShelterMaterial::Encerada, M::TentModel::Conjurado };
    const auto original = M::ConjureAnchor(65523.6f, 98000.0f, 0.0f, camp, params, true);
    const auto candidates = M::ConjuredCampAnchors(original);
    const auto layout = M::LayoutConjured(original, camp, true, params);
    auto placed = std::vector{ layout.shell, *layout.fire, *layout.station, *layout.table_art };
    placed.insert(placed.end(), layout.bed_art.begin(), layout.bed_art.end());
    LW_CHECK_EQ(candidates.front().x, original.x);
    LW_CHECK_EQ(candidates.front().y, original.y);
    for (const auto& at : candidates) {
        LW_CHECK_NEAR(at.heading, original.heading, 0.0001f);
        LW_CHECK(std::hypot(at.x - original.x, at.y - original.y) <= 175.01f);
        LW_CHECK(at.y >= original.y - 0.01f);
    }
    const float run = std::hypot(layout.shell.door_x - original.x, layout.shell.door_y - original.y);
    for (const float requested : { -0.48f, -0.41f, 0.41f, 0.40f }) {
        const float grade = requested * M::kUnitsPerMeter / run;
        const auto old = M::ValidateSite(Survey(original, { layout.shell }, grade, true, false), params);
        LW_CHECK(old.refusal == M::SiteRefusal::DoorSlope);
        LW_CHECK_NEAR(old.measured, requested, 0.001f);
        const auto fit = Survey(original, placed, grade, true, true);
        LW_CHECK(M::ValidateSite(fit, params).Valid());
        const auto floor = M::MeasureLinedSeat(fit).plane;
        LW_CHECK_NEAR(floor.SlopeDegrees(), std::atan(std::abs(grade)) * 57.29578f, 0.03f);
        std::printf("Y conjured raw_door=%.2f slope=%.2f fitted_step=%.4f\n", old.measured, floor.SlopeDegrees(),
            M::LinedEntrance(fit, floor, params).measured);
    }
    auto first = Survey(original, placed, 0.15f, true, true);
    first.pieces[1].samples[0].water_depth_m = 0.5f;
    LW_CHECK(M::ValidateSite(first, params).refusal == M::SiteRefusal::Water);
    const auto second = candidates[1];
    const auto alt = M::LayoutConjured(second, camp, true, params);
    auto alternative = std::vector{ alt.shell, *alt.fire, *alt.station, *alt.table_art };
    alternative.insert(alternative.end(), alt.bed_art.begin(), alt.bed_art.end());
    auto good = Survey(second, alternative, 0.15f, true, true);
    LW_CHECK(M::ValidateSite(good, params).Valid());
    auto supported = alt;
    M::SeatConjuredCamp(supported, good);
    LW_CHECK(supported.shell.floor && supported.shell.support_z);
    LW_CHECK_EQ(*supported.barrier.support_z, good.lined_floor[24].ground_z);
    LW_CHECK_EQ(*supported.fire->support_z, good.pieces[1].samples[0].ground_z);
    LW_CHECK_NEAR(*supported.table_art->support_z - supported.shell.floor->At(supported.table_art->x,
        supported.table_art->y), supported.table_lift_units, 0.01f);
    for (std::size_t i = 0; i < supported.beds.size(); ++i) {
        const auto& art = supported.bed_art[i];
        const auto expected = M::BedMarkerPose(art, M::BedArt::Spectral);
        LW_CHECK_EQ(supported.beds[i].x, expected.x);
        LW_CHECK_EQ(*supported.beds[i].support_z, *expected.support_z);
    }
    std::printf("Y conjured fallback moved=%.2fm fire_z=%.2f shell_z=%.2f beds=%zu\n",
        std::hypot(second.x - original.x, second.y - original.y) / M::kUnitsPerMeter,
        *supported.fire->support_z, *supported.shell.support_z, supported.beds.size());
    good.distance_to_player_m = params.blueprint_distancia_maxima_metros + 0.01f;
    LW_CHECK(M::ValidateSite(good, params).refusal == M::SiteRefusal::TooFar);
}

LW_TEST(Rodada11Y_ExactWornFormAndAnIndependentStaminaAbility)
{
    constexpr std::uint32_t core = 0xFE0B4977;
    constexpr std::uint32_t studio = 0xFE0B783C;
    constexpr std::uint32_t ability = 0xFE0B497E;
    constexpr std::uint32_t other = 0x00091F6D;
    LW_CHECK(A::WornWalkingStick(core, core, studio, 1, true));
    LW_CHECK(A::WornWalkingStick(studio, core, studio, 1, true));
    LW_CHECK(!A::WornWalkingStick(studio, core, 0, 1, true));
    LW_CHECK(!A::WornWalkingStick(0x012EB6, core, studio, 1, true));
    LW_CHECK(!A::WornWalkingStick(core, core, studio, 1, false));
    LW_CHECK(!A::WornWalkingStick(core, core, studio, 0, true));
    A::WalkingStickEffects worn;
    worn.Observe(other, ability, 27.0f);
    worn.Observe(ability, ability, 10.0f);
    LW_CHECK_EQ(worn.active, 1);
    LW_CHECK_EQ(worn.magnitude, 10.0f);
    A::WalkingStickEffects after_combat;
    after_combat.Observe(other, ability, 27.0f);
    LW_CHECK_EQ(after_combat.active, 0);
    LW_CHECK_EQ(after_combat.magnitude, 0.0f);
    LW_CHECK(A::PlanCarry(true, true, false) == A::CarryAction::Remove);
    LW_CHECK(A::PlanCarry(true, false, true) == A::CarryAction::Add);
    LW_CHECK(A::PlanCarry(true, true, true) == A::CarryAction::Keep);
}
