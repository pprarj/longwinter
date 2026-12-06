#include "TestFramework.h"

#include "Apply/StageEffect.h"
#include "Mapper/CampPlan.h"
#include "Mapper/CampWheel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace
{
    namespace M = Longwinter::Mapper;
    const M::MapperParams params;
    constexpr float rad = 0.01745329252f;

    M::MountPlan Plan(M::ShelterGrade grade, bool full, bool original_size = true,
        M::ShelterMaterial material = M::ShelterMaterial::Forrada)
    {
        M::MountPlan plan;
        plan.tent_model = M::TentModel::Proprio;
        plan.original_size = original_size;
        plan.campfire = full;
        for (const auto& entry : M::CampCatalog()) {
            if (!entry.permanent) {
                continue;
            }
            if (entry.kind == M::CampPieceKind::Tent && entry.material == material && entry.grade == grade) {
                plan.tent = { &entry, 0 };
            }
            if (full && entry.kind == M::CampPieceKind::Station &&
                (entry.station == M::StationKind::Cooking || entry.station == M::StationKind::Alchemy ||
                    entry.station == M::StationKind::Tanning)) {
                plan.stations.push_back({ &entry, 0 });
            }
        }
        return plan;
    }

    M::FloorPlane Plane(M::SiteAnchor anchor, float z, float cross_grade, float along_grade)
    {
        const float c = std::cos(anchor.heading);
        const float s = std::sin(anchor.heading);
        return { anchor.x, anchor.y, z, c * cross_grade + s * along_grade, -s * cross_grade + c * along_grade };
    }

    M::SiteSurvey Survey(M::SiteAnchor anchor, const std::vector<M::LaidPiece>& laid, const M::FloorPlane& terrain,
        bool lined, bool grounded = false)
    {
        const auto sample = [&](M::FootprintPoint point) {
            M::SiteSample hit{ true, terrain.At(point.x, point.y), 0.0f, point.x, point.y };
            hit.land_z = hit.solid_z = hit.ground_z;
            const float n = std::hypot(terrain.grade_x, terrain.grade_y, 1.0f);
            hit.normal_x = -terrain.grade_x / n;
            hit.normal_y = -terrain.grade_y / n;
            hit.normal_z = 1.0f / n;
            return hit;
        };
        M::SiteSurvey survey;
        survey.lined_anchor = anchor;
        survey.grounded_lined = grounded;
        for (const auto& piece : laid) {
            M::PieceSurvey pad;
            pad.role = piece.role;
            pad.footprint_m = piece.footprint_m;
            const auto points = M::FootprintSamples(piece);
            std::ranges::transform(points, pad.samples.begin(), sample);
            pad.has_door = piece.has_door;
            pad.door = sample({ piece.door_x, piece.door_y });
            if (grounded && piece.on_planned_floor) {
                pad.has_grounded_alchemy = true;
                const auto art = M::AlchemyArtPose(piece);
                auto feet = art;
                feet.footprint_m = 0.4f;
                std::ranges::transform(M::FootprintSamples(feet), pad.alchemy_art.begin(), sample);
            }
            survey.pieces.push_back(pad);
        }
        if (lined) {
            for (const auto& point : M::LinedFloorPoints(anchor, laid)) {
                survey.lined_floor.push_back(sample(point));
            }
            const auto approach = M::LinedApproachPoints(anchor, laid.front().scale);
            std::ranges::transform(approach, survey.lined_approach.begin(), sample);
            if (grounded) {
                survey.lined_clutter = sample(M::GroundedClutterPoint(laid.front()));
            }
        }
        return survey;
    }

    M::FloorPlane OldHorizontalFloor(const M::SiteSurvey& site, float& gap)
    {
        float low = site.pieces[0].samples[0].ground_z;
        float high = low;
        for (std::size_t i = 0; i < site.lined_floor.size(); ++i) {
            if (i < 52 && (i >= 49 || i / 7 == 0 || i / 7 == 6 || i % 7 == 0 || i % 7 == 6)) {
                continue;
            }
            low = std::min(low, site.lined_floor[i].ground_z);
            high = std::max(high, site.lined_floor[i].ground_z);
        }
        gap = high - low;
        return { site.lined_anchor.x, site.lined_anchor.y, high };
    }

    void CheckReferenceNormal(const M::LaidPiece& piece, const M::FloorPlane& plane)
    {
        // Column 2 in CommonLib NiMatrix3::EulerAnglesToAxesZXY.
        const float sx = std::sin(piece.tilt.x), cx = std::cos(piece.tilt.x);
        const float sy = std::sin(piece.tilt.y), cy = std::cos(piece.tilt.y);
        const float sz = std::sin(piece.angle_z), cz = std::cos(piece.angle_z);
        const float len = std::hypot(plane.grade_x, plane.grade_y, 1.0f);
        LW_CHECK_NEAR(-cz * sy + sz * sx * cy, -plane.grade_x / len, 0.00001f);
        LW_CHECK_NEAR(sz * sy + cz * sx * cy, -plane.grade_y / len, 0.00001f);
        LW_CHECK_NEAR(cx * cy, 1.0f / len, 0.00001f);
    }
}

LW_TEST(Rodada19_LinedSlopeSharesPoseAndLegacyBedMatcher)
{
    const auto plan = Plan(M::ShelterGrade::Especial, true);
    LW_CHECK(M::HasLinedFloor(plan));
    for (const auto heading : { 0.0f, 0.7f, 1.57079633f, 3.3f }) {
        const M::SiteAnchor anchor{ 65506.0f, 99770.0f, heading };
        for (const auto degrees : { -12.0f, -8.0f, 0.0f, 8.0f, 12.0f }) {
            for (const bool longitudinal : { false, true }) {
                const float g = std::tan(degrees * rad);
                const auto terrain = Plane(anchor, -12109.0f, longitudinal ? 0.0f : g, longitudinal ? g : 0.0f);
                auto laid = M::LayoutBlueprint(anchor, plan, params);
                const auto site = Survey(anchor, laid, terrain, true);
                LW_CHECK(M::ValidateSite(site, params).Valid());
                const auto seat = M::MeasureLinedSeat(site);
                LW_CHECK_NEAR(seat.plane.SlopeDegrees(), std::abs(degrees), 0.001f);
                LW_CHECK_NEAR(seat.bearing_gap_units, 0.0f, 0.01f);
                LW_CHECK_NEAR(M::LinedEntrance(site, seat.plane, params).measured, 0.0f, 0.01f);
                M::AssignSupports(laid, site, plan, params);
                const auto& tent = laid.front();
                LW_CHECK(tent.floor && tent.support_z);
                CheckReferenceNormal(tent, terrain);
                const auto recovered = M::LinedFloorFromRef(tent.x + tent.ref_dx, tent.y + tent.ref_dy, *tent.support_z,
                    tent.tilt.x, tent.tilt.y, tent.angle_z, true);
                LW_CHECK_NEAR(recovered.x, anchor.x, 0.02f);
                LW_CHECK_NEAR(recovered.y, anchor.y, 0.02f);
                LW_CHECK_NEAR(recovered.z, terrain.z, 0.02f);
                LW_CHECK_NEAR(recovered.grade_x, terrain.grade_x, 0.00001f);
                LW_CHECK_NEAR(recovered.grade_y, terrain.grade_y, 0.00001f);
                const auto fire = std::ranges::find(laid, M::LaidRole::Campfire, &M::LaidPiece::role);
                LW_CHECK(fire != laid.end() && fire->support_z && !fire->floor);
                const auto marker_tent_z = *tent.support_z;
                int beds = 0;
                for (const auto& piece : laid) {
                    if (piece.role == M::LaidRole::Bed) {
                        ++beds;
                        LW_CHECK_NEAR(*piece.support_z, terrain.At(piece.x, piece.y) + 2.0f, 0.02f);
                        CheckReferenceNormal(piece, terrain);
                        const auto actual_marker = M::BedMarkerPose(piece, M::BedArt::Normal);
                        auto legacy_bed = piece;
                        M::SeatOnFloor(legacy_bed, recovered, 2.0f);
                        const auto expected_marker = M::BedMarkerPose(legacy_bed, M::BedArt::Normal);
                        LW_CHECK(M::FitsBedArt(legacy_bed, piece));
                        LW_CHECK(M::FitsBedArt(expected_marker, actual_marker));
                        LW_CHECK(M::FitsBedMarker(piece, actual_marker, M::BedArt::Normal));
                        if (longitudinal && std::abs(degrees) == 12.0f && piece.index == 3 && heading == 0.0f) {
                            const float old_delta = *actual_marker.support_z - marker_tent_z;
                            LW_CHECK(degrees < 0.0f ? old_delta > 100.0f : old_delta < -60.0f);
                            std::printf("LINED bed back %.0f deg old_dz=%.2f expected=%.2f actual=%.2f\n",
                                degrees, old_delta, *expected_marker.support_z, *actual_marker.support_z);
                        }
                    } else if (piece.on_planned_floor) {
                        const auto art = M::AlchemyArtPose(piece);
                        LW_CHECK_NEAR(*piece.support_z, terrain.At(piece.x, piece.y) + 2.0f, 0.02f);
                        LW_CHECK_NEAR(*art.support_z, terrain.At(art.x, art.y) + 2.0f, 0.02f);
                        LW_CHECK(M::FitsAlchemyArt(piece.x, piece.y, *piece.support_z, piece.angle_z,
                            art.x, art.y, *art.support_z, art.angle_z));
                    } else if (piece.follows_fire) {
                        LW_CHECK_NEAR(*piece.support_z, *fire->support_z, 0.001f);
                    } else if (piece.role != M::LaidRole::Tent) {
                        LW_CHECK(!piece.floor && piece.tilt.x == 0.0f && piece.tilt.y == 0.0f);
                        LW_CHECK_NEAR(*piece.support_z, terrain.At(piece.x, piece.y), 0.02f);
                    }
                }
                LW_CHECK_EQ(beds, 4);
            }
        }
    }
}

LW_TEST(Rodada19_LinedReconstructsTwoTerrainVetoesAndKeepsIceObstacle)
{
    const auto plan = Plan(M::ShelterGrade::Especial, false);
    // Log 21:55:15.546. Reconstruct the remaining contacts as a ramp
    // through the reported grid point (-265,-220) and bearing span.
    const M::SiteAnchor gap_anchor{ 65309.6f, 99487.6f, 9.154f };
    const float grade = 78.1f / 440.0f;
    auto site = Survey(gap_anchor, M::LayoutBlueprint(gap_anchor, plan, params),
        Plane(gap_anchor, -12187.8f + grade * 220.0f, 0.0f, grade), true);
    float old_gap;
    const auto old_floor = OldHorizontalFloor(site, old_gap);
    LW_CHECK_NEAR(old_floor.z, -12109.7f, 0.02f);
    LW_CHECK_NEAR(site.lined_floor[8].ground_z, -12187.8f, 0.02f);
    LW_CHECK_NEAR(old_gap / 70.0f, 1.12f, 0.01f);
    LW_CHECK(M::LinedEntrance(site, old_floor, params).Valid());
    LW_CHECK(M::ValidateSite(site, params).Valid());
    auto seat = M::MeasureLinedSeat(site);
    std::printf("LINED replay 21:55:15.546 gap old=%.2f m new=%.3f m slope=%.2f deg\n",
        old_gap / 70.0f, seat.bearing_gap_units / 70.0f, seat.plane.SlopeDegrees());

    // Log 21:55:18.801. Reconstruct a transverse ramp through the left
    // sill (-44,+314) with the logged old floor 32.1 units higher.
    const M::SiteAnchor door{ 66086.0f, 99821.2f, 3.864f };
    const float cross = -32.1f / 221.0f;
    site = Survey(door, M::LayoutBlueprint(door, plan, params), Plane(door, -12146.0f + cross * 44.0f, cross, 0.0f), true);
    // A bed corner projects a little farther across the ramp than the inner
    // grid. Pin the old bearing maximum to the logged floor height.
    for (std::size_t i = 52; i < site.lined_floor.size(); ++i) {
        site.lined_floor[i].ground_z = std::min(site.lined_floor[i].ground_z, -12113.9f);
    }
    const auto old_door = M::LinedEntrance(site, OldHorizontalFloor(site, old_gap), params);
    const auto new_door = M::LinedEntrance(site, M::MeasureLinedSeat(site).plane, params);
    LW_CHECK(old_door.refusal == M::SiteRefusal::DoorSlope);
    LW_CHECK_NEAR(old_door.measured, 0.46f, 0.01f);
    LW_CHECK(M::ValidateSite(site, params).Valid());
    std::printf("LINED replay 21:55:18.801 door old=%.2f m new=%.3f m\n", old_door.measured, new_door.measured);

    // Log 21:55:12.542. Keep the known rim contact and old core height.
    const M::SiteAnchor ice{ 66412.9f, 98444.8f, 5.281f };
    site = Survey(ice, M::LayoutBlueprint(ice, plan, params), Plane(ice, -11914.6f, 0.0f, 0.0f), true);
    auto& hit = site.lined_floor.front();
    hit.land_z = hit.ground_z = -11847.8f;
    M::ApplySiteContact(hit, { M::SiteContactKind::FixedSurface, -11799.6f, 0.939f, 1, 0xF5C57, 0xCC75E }, false, params);
    const auto blocked = M::ValidateSite(site, params);
    LW_CHECK(blocked.refusal == M::SiteRefusal::Obstacle);
    LW_CHECK_NEAR(blocked.measured, 1.64f, 0.01f);
    std::printf("LINED replay 21:55:12.542 IcePileM02 old=1.64 m new=%.2f m\n", blocked.measured);
}

LW_TEST(Rodada19_LinedFloorRejectsQuinaWaterVoidAndUnstableIce)
{
    const auto plan = Plan(M::ShelterGrade::Especial, true);
    const M::SiteAnchor anchor{ 1000.0f, 5000.0f, 0.65f };
    const auto layout = M::LayoutBlueprint(anchor, plan, params);
    const auto terrain = Plane(anchor, 100.0f, 0.0f, std::tan(10.0f * rad));
    const auto good = Survey(anchor, layout, terrain, true);
    auto site = good;
    site.pieces[0].samples[0].ground_z += 80.0f; // generic centre picked a discarded hit
    LW_CHECK_NEAR(M::MeasureLinedSeat(site).plane.z, 100.0f, 0.01f);
    LW_CHECK(M::ValidateSite(site, params).Valid());
    site = good;
    site.lined_floor[24].has_ground = false;
    LW_CHECK(M::ValidateSite(site, params).refusal == M::SiteRefusal::NoGround);
    site = good;
    site.lined_floor[24].water_depth_m = 0.2f;
    LW_CHECK(M::ValidateSite(site, params).refusal == M::SiteRefusal::Water);
    site = good;
    site.lined_floor[24].ground_z -= 40.0f; // a step inside the core
    LW_CHECK(M::ValidateSite(site, params).refusal == M::SiteRefusal::FoundationGap);
    site = good;
    site.lined_floor[24].ground_z -= 86.0f;
    LW_CHECK(M::ValidateSite(site, params).refusal == M::SiteRefusal::FoundationGap);
    site = good;
    for (std::size_t i = 3; i < 6; ++i) {
        site.lined_approach[i].ground_z -= 25.0f;
    }
    LW_CHECK(M::ValidateSite(site, params).refusal == M::SiteRefusal::DoorSlope);
    site.lined_approach[4] = good.lined_approach[4];
    LW_CHECK(M::ValidateSite(site, params).Valid());
    auto lower_cap = params;
    lower_cap.blueprint_inclinacao_maxima_graus = 8.0f;
    LW_CHECK(M::ValidateSite(good, lower_cap).refusal == M::SiteRefusal::Slope);
    const auto steep = Survey(anchor, layout, Plane(anchor, 100.0f, 0.0f, std::tan(15.0f * rad)), true);
    LW_CHECK(M::ValidateSite(steep, params).refusal == M::SiteRefusal::Slope);

    for (const auto base : { 0x060D86u, 0x09D999u, 0x06021Fu }) {
        site = good;
        auto& point = site.lined_floor[24];
        // Try an upward face as a single discontinuous piece, then as
        // a real continuation of the surrounding walking surface.
        M::ApplySiteContact(point, { M::SiteContactKind::FixedSurface, point.ground_z + 50.0f, 0.985f, 13, 1, base }, false, params);
        M::ConfirmLinedSupports(site.lined_floor, params);
        LW_CHECK(!point.fixed_support);
        LW_CHECK(M::ValidateSite(site, params).refusal == M::SiteRefusal::Obstacle);
        M::ApplySiteContact(point, { M::SiteContactKind::FixedSurface, point.land_z, 0.985f, 13, 1, base,
            -terrain.grade_x * 0.985f, -terrain.grade_y * 0.985f }, false, params);
        M::ConfirmLinedSupports(site.lined_floor, params);
        LW_CHECK(point.fixed_support);
        LW_CHECK(M::ValidateSite(site, params).Valid());
    }
}

LW_TEST(Rodada19_BlockedAccessOffersSameTentAndMediumKeepsOwnSupport)
{
    const M::SiteAnchor anchor{ 66137.4f, 98459.9f, 5.682f };
    const auto large = Plan(M::ShelterGrade::Especial, true);
    const auto terrain = Plane(anchor, 150.0f, 0.14f, 0.0f);
    auto full = Survey(anchor, M::LayoutBlueprint(anchor, large, params), terrain, true);
    const auto full_fit = M::MeasureLinedSeat(full);
    full.pieces[1].samples[0].obstacle_above_m = 1.0f;
    auto refused = M::ValidateSite(full, params);
    LW_CHECK(refused.refusal == M::SiteRefusal::Obstacle && refused.piece == 1);
    LW_CHECK(M::CanPitchTentAlone(full, refused, params));
    const auto only = Plan(M::ShelterGrade::Especial, false);
    auto laid = M::LayoutBlueprint(anchor, only, params);
    const auto reduced = Survey(anchor, laid, terrain, true);
    M::AssignSupports(laid, reduced, only, params);
    LW_CHECK(M::ValidateSite(reduced, params).Valid());
    LW_CHECK_EQ(laid.size(), 5U);
    LW_CHECK_NEAR(laid.front().floor->z, full_fit.plane.z, 0.01f);

    const auto medium = Plan(M::ShelterGrade::Avancada, true);
    LW_CHECK(!M::HasLinedFloor(medium));
    laid = M::LayoutBlueprint(anchor, medium, params);
    const auto site = Survey(anchor, laid, terrain, false);
    LW_CHECK(M::ValidateSite(site, params).Valid());
    M::AssignSupports(laid, site, medium, params);
    LW_CHECK(!laid.front().floor && laid.front().tilt.x == 0.0f && laid.front().tilt.y == 0.0f);
    LW_CHECK_NEAR(*laid.front().support_z, terrain.z, 0.01f);
}

LW_TEST(Rodada20_GroundedLinedStaysUprightOnRecordedGradeAndBidirectionalRamps)
{
    const M::SiteAnchor anchor{ 66047.9f, 98545.3f, 6.353f };
    const auto full = Plan(M::ShelterGrade::Especial, true);
    const auto only = Plan(M::ShelterGrade::Especial, false);
    const float tan10 = std::tan(10.0f * rad);
    const M::FloorPlane recorded{ anchor.x, anchor.y, -11990.5f, -0.0275f, -0.0606f };
    for (const auto& terrain : { recorded, Plane(anchor, 150.0f, 0.0f, 0.0f), Plane(anchor, 150.0f, 0.0f, tan10),
             Plane(anchor, 150.0f, 0.0f, -tan10), Plane(anchor, 150.0f, tan10, 0.0f), Plane(anchor, 150.0f, -tan10, 0.0f) }) {
        auto laid = M::LayoutBlueprint(anchor, full, params);
        auto survey = Survey(anchor, laid, terrain, true, true);
        const auto verdict = M::ValidateSite(survey, params);
        LW_CHECK(verdict.Valid());
        M::AssignSupports(laid, survey, full, params);
        const auto& shell = laid.front();
        const auto sill = M::GroundedLinedEntrance(survey, params);
        LW_CHECK(sill.Valid() && sill.sample && shell.support_z && shell.companion_support_z);
        LW_CHECK(shell.grounded_lined && !shell.floor);
        LW_CHECK_NEAR(shell.tilt.x, 0.0f, 0.00001f);
        LW_CHECK_NEAR(shell.tilt.y, 0.0f, 0.00001f);
        // The old tilted installation projected the 315u offset by cos(pitch).
        LW_CHECK_NEAR(shell.x + shell.ref_dx, anchor.x + 315.0f * std::sin(anchor.heading), 0.02f);
        LW_CHECK_NEAR(shell.y + shell.ref_dy, anchor.y + 315.0f * std::cos(anchor.heading), 0.02f);
        LW_CHECK_NEAR(*shell.support_z, sill.sample->ground_z, 0.01f);
        const auto rear = M::GroundedClutterPoint(shell);
        LW_CHECK_NEAR(*shell.companion_support_z, terrain.At(rear.x, rear.y), 0.01f);
        const auto alchemy = std::ranges::find(laid, true, &M::LaidPiece::on_planned_floor);
        LW_CHECK(alchemy != laid.end() && alchemy->support_z && alchemy->companion_support_z);
        const auto art = M::AlchemyArtPose(*alchemy);
        LW_CHECK_NEAR(*alchemy->support_z, terrain.At(alchemy->x, alchemy->y) + 2.0f, 0.02f);
        LW_CHECK(*art.support_z >= terrain.At(art.x, art.y) + 1.99f);
        LW_CHECK(art.tilt.x == 0.0f && art.tilt.y == 0.0f);
        LW_CHECK(M::FitsAlchemyArt(alchemy->x, alchemy->y, *alchemy->support_z, alchemy->angle_z,
            art.x, art.y, *art.support_z, art.angle_z));
        for (const auto& piece : laid) {
            if (piece.role == M::LaidRole::Bed) {
                LW_CHECK_NEAR(*piece.support_z, terrain.At(piece.x, piece.y) + 2.0f, 0.03f);
                CheckReferenceNormal(piece, terrain);
                const auto marker = M::BedMarkerPose(piece, M::BedArt::Normal);
                LW_CHECK(M::FitsBedMarker(piece, marker, M::BedArt::Normal));
                const auto beds = M::LayoutBeds(anchor, full, params, true);
                auto authored_slot = beds[static_cast<std::size_t>(piece.index)];
                LW_CHECK(M::FitsBedArt(authored_slot, piece));
                authored_slot.tilt = marker.tilt;
                LW_CHECK(M::FitsBedArt(M::BedMarkerPose(authored_slot, M::BedArt::Normal), marker));
                const float pad = *marker.support_z - terrain.At(marker.x, marker.y);
                LW_CHECK(pad >= 17.0f && pad <= 19.0f);
            }
        }
        const auto alch_idx = static_cast<std::size_t>(alchemy - laid.begin());
        survey.pieces[alch_idx].alchemy_art[0].obstacle_above_m = 0.6f;
        const auto alch_blocked = M::ValidateSite(survey, params);
        LW_CHECK(alch_blocked.refusal == M::SiteRefusal::Obstacle && alch_blocked.piece == alch_idx);
        LW_CHECK(M::CanPitchTentAlone(survey, alch_blocked, params));
        survey.pieces[alch_idx].alchemy_art[0].obstacle_above_m = 0.0f;
        const auto fire = std::ranges::find(laid, M::LaidRole::Campfire, &M::LaidPiece::role);
        survey.pieces[static_cast<std::size_t>(fire - laid.begin())].samples[0].obstacle_above_m = 1.0f;
        LW_CHECK(M::CanPitchTentAlone(survey, M::ValidateSite(survey, params), params));
        auto reduced = M::LayoutBlueprint(anchor, only, params);
        const auto reduced_survey = Survey(anchor, reduced, terrain, true, true);
        LW_CHECK(M::ValidateSite(reduced_survey, params).Valid());
        M::AssignSupports(reduced, reduced_survey, only, params);
        LW_CHECK_EQ(reduced.size(), 5U);
        LW_CHECK_NEAR(*reduced.front().support_z, *shell.support_z, 0.01f);
        LW_CHECK_NEAR(*reduced.front().companion_support_z, *shell.companion_support_z, 0.01f);
        std::printf("GROUNDED slope=%.2f shell=%.2f pitch=%.2f roll=%.2f rear=%.2f rear_delta=%.2f step=%.3f alchemy=%.2f art=%.2f\n",
            terrain.SlopeDegrees(), *shell.support_z, shell.tilt.x, shell.tilt.y, *shell.companion_support_z,
            *shell.companion_support_z - *shell.support_z, sill.measured, *alchemy->support_z, *art.support_z);
    }
}

LW_TEST(Rodada20_GroundedSillDistinguishesContinuousRiseFromARealLedge)
{
    const M::SiteAnchor anchor{ 0, 0, 0 };
    const auto only = Plan(M::ShelterGrade::Especial, false);
    const auto laid = M::LayoutBlueprint(anchor, only, params);
    const auto terrain = Plane(anchor, 0.0f, 0.0f, std::tan(12.0f * rad));
    auto survey = Survey(anchor, laid, terrain, true, true);
    for (std::size_t i = 0; i < 3; ++i) {
        auto& far = survey.lined_approach[i + 3];
        far.y = survey.lined_approach[i].y + 120.0f;
        far.ground_z = terrain.At(far.x, far.y);
    }
    LW_CHECK_NEAR((survey.lined_approach[4].ground_z - survey.lined_approach[1].ground_z) / M::kUnitsPerMeter, 0.364f, 0.001f);
    const auto smooth = M::GroundedLinedEntrance(survey, params);
    LW_CHECK(smooth.Valid());
    LW_CHECK_NEAR(smooth.measured, 0.0f, 0.001f);
    const auto good = survey;
    for (std::size_t i = 3; i < 6; ++i) {
        survey.lined_approach[i].ground_z += 35.0f;
    }
    const auto ledge = M::ValidateSite(survey, params);
    LW_CHECK(ledge.refusal == M::SiteRefusal::DoorSlope);
    LW_CHECK_NEAR(ledge.measured, 0.50f, 0.001f);
    survey.lined_approach[3] = good.lined_approach[3];
    LW_CHECK(M::ValidateSite(survey, params).Valid());
    survey = good;
    survey.lined_floor[24].water_depth_m = 0.21f;
    LW_CHECK(M::ValidateSite(survey, params).refusal == M::SiteRefusal::Water);
    survey = good;
    survey.lined_floor[24].has_ground = false;
    LW_CHECK(M::ValidateSite(survey, params).refusal == M::SiteRefusal::NoGround);
    survey = good;
    survey.lined_floor[24].ground_z += 35.0f;
    LW_CHECK(M::ValidateSite(survey, params).refusal == M::SiteRefusal::FoundationGap);
    survey = good;
    survey.lined_floor[24].obstacle_above_m = 0.6f;
    LW_CHECK(M::ValidateSite(survey, params).refusal == M::SiteRefusal::Obstacle);
    survey = good;
    survey.lined_floor[61].obstacle_above_m = 0.6f;
    LW_CHECK(M::ValidateSite(survey, params).refusal == M::SiteRefusal::Obstacle);
    std::printf("GROUNDED sill raw=0.364m residual=%.3fm ledge=%.3fm\n", smooth.measured, ledge.measured);
}

LW_TEST(Rodada20_WheelLabelsAllPermanentTentSizesAndModes)
{
    int checked = 0;
    for (const auto& entry : M::CampCatalog()) {
        if (entry.kind != M::CampPieceKind::Tent) {
            continue;
        }
        M::WheelSlice slice;
        slice.entry = &entry;
        slice.count = 1;
        if (!entry.permanent) {
            LW_CHECK(M::WheelSliceLabel(slice) == "Makeshift tent, single use");
            continue;
        }
        const char* size = entry.grade == M::ShelterGrade::Basica ? "Small" : entry.grade == M::ShelterGrade::Avancada ? "Medium" : "Large";
        const char* material = entry.material == M::ShelterMaterial::Forrada ? "lined" : "waxed";
        const auto base = std::string(size) + " tent, " + material;
        for (const auto mode : { M::MountOption::Full, M::MountOption::TentOnly }) {
            slice.option = mode;
            const std::string suffix = mode == M::MountOption::TentOnly ? ", tent only" : "";
            LW_CHECK(M::WheelSliceLabel(slice) == base + suffix);
            slice.count = 2;
            LW_CHECK(M::WheelSliceLabel(slice) == base + " x2" + suffix);
            slice.count = 1;
            ++checked;
        }
    }
    LW_CHECK_EQ(checked, 12);
    LW_CHECK(M::WheelSliceLabel({}) == "Campfire");
}

LW_TEST(Rodada21_PreservesGroundContactWithTheResizedLargeLinedTent)
{
    const M::SiteAnchor anchor{ 65463.8f, 99272.2f, 6.426f };
    // Reconstruct the continuous grade from centre/entry of the 16:47:21 log.
    const auto terrain = Plane(anchor, -12113.9f, 0.0f, -20.2f / (314.0f * M::kLargeTentScale));
    for (const bool original : {true, false}) {
        const auto plan = Plan(M::ShelterGrade::Especial, true, original);
        auto laid = M::LayoutBlueprint(anchor, plan, params);
        auto site = Survey(anchor, laid, terrain, true, true);
        LW_CHECK(M::ValidateSite(site, params).Valid());
        M::AssignSupports(laid, site, plan, params);
        const auto& shell = laid.front();
        LW_CHECK_NEAR(shell.footprint_m, original ? 6.22f : 4.24f, 0.001f);
        LW_CHECK_NEAR(shell.tilt.x, 0.0f, 0.001f);
        LW_CHECK_NEAR(shell.tilt.y, 0.0f, 0.001f);
        const auto kind = M::BedArtOf(M::ShelterGrade::Especial, M::TentModel::Proprio, original);
        LW_CHECK(kind == (original ? M::BedArt::Normal : M::BedArt::Compact));
        for (const auto& bed : laid) {
            if (bed.role == M::LaidRole::Bed) {
                const auto marker = M::BedMarkerPose(bed, kind);
                LW_CHECK(M::FitsBedMarker(bed, marker, kind));
                LW_CHECK_NEAR(*bed.support_z - terrain.At(bed.x, bed.y), 2.0f, 0.03f);
            }
        }
        auto rough = site;
        const auto high = rough.lined_floor[52].ground_z + 12.0f;
        rough.lined_floor[52].ground_z = high;
        LW_CHECK(M::ValidateSite(rough, params).Valid());
        const float shell_z = *shell.support_z;
        M::AssignSupports(laid, rough, plan, params);
        const auto bed = std::ranges::find(laid, M::LaidRole::Bed, &M::LaidPiece::role);
        const auto& corner = rough.lined_floor[52];
        const auto& opposite = rough.lined_floor[60];
        const float high_gap = bed->floor->At(corner.x, corner.y) + 2.0f - high;
        const float low_gap = bed->floor->At(opposite.x, opposite.y) + 2.0f - opposite.ground_z;
        LW_CHECK_NEAR(high_gap, 2.0f, 0.03f);
        LW_CHECK_NEAR(low_gap, 14.0f, 0.03f);
        LW_CHECK_NEAR(*laid.front().support_z, shell_z, 0.001f);
        const auto marker = M::BedMarkerPose(*bed, kind);
        LW_CHECK(M::FitsBedMarker(*bed, marker, kind));
        auto obstructed = site;
        obstructed.lined_floor[24].water_depth_m = 0.2f;
        LW_CHECK(M::ValidateSite(obstructed, params).refusal == M::SiteRefusal::Water);
        obstructed = site;
        obstructed.lined_floor[24].obstacle_above_m = 0.3f;
        LW_CHECK(M::ValidateSite(obstructed, params).refusal == M::SiteRefusal::Obstacle);
        std::printf("V Lined original=%d radius=%.2fm shell_z=%.2f bed_corner_up=%.2fu other=%.2fu\n",
            original, shell.footprint_m, shell_z, high_gap, low_gap);
    }
}

LW_TEST(Rodada21_LayoutsUseAuthoredFurnishingOffsetsInBothMaterials)
{
    const M::SiteAnchor anchor{ 0.0f, 0.0f, 0.0f };
    for (const auto material : {M::ShelterMaterial::Forrada, M::ShelterMaterial::Encerada}) {
        for (const auto grade : {M::ShelterGrade::Avancada, M::ShelterGrade::Especial}) {
            const bool large = grade == M::ShelterGrade::Especial;
            const auto plan = Plan(grade, true, false, material);
            const auto layout = M::LayoutBlueprint(anchor, plan, params);
            const auto& shell = layout.front();
            LW_CHECK_NEAR(shell.scale, large ? 0.68167203f : 0.71256039f, 0.000001f);
            LW_CHECK_NEAR(shell.footprint_m, large ? 4.24f : 2.95f, 0.001f);
            LW_CHECK_EQ(std::ranges::count(layout, M::LaidRole::Bed, &M::LaidPiece::role), large ? 4 : 2);
            const auto first = std::ranges::find(layout, M::LaidRole::Bed, &M::LaidPiece::role);
            LW_CHECK_NEAR(first->x, large ? 117.0f : 100.0f, 0.001f);
            LW_CHECK_NEAR(shell.ref_dy - first->y, large ? 156.72669f : -15.0f, 0.01f);
            const auto table = std::ranges::find_if(layout, [&](const auto& piece) {
                return piece.role == M::LaidRole::Station && plan.stations[piece.index].entry->station == M::StationKind::Alchemy;
            });
            const auto art = M::AlchemyArtPose(*table);
            LW_CHECK_NEAR(shell.ref_dy - art.y, large ? 363.42669f : 135.4f, 0.01f);
            const auto fire = std::ranges::find(layout, M::LaidRole::Campfire, &M::LaidPiece::role);
            LW_CHECK(fire->y > shell.ref_dy + 75.0f);
        }
    }
}

LW_TEST(Rodada21_WalkingStickAbilityReconcilesSavedAndCurrentEquipment)
{
    namespace A = Longwinter::Apply;
    using enum A::CarryAction;
    LW_CHECK(A::PlanCarry(true, false, true) == Add);
    LW_CHECK(A::PlanCarry(true, true, true) == Keep);
    LW_CHECK(A::PlanCarry(true, true, false) == Remove);
    LW_CHECK(A::PlanCarry(true, false, false) == Keep);
    LW_CHECK(A::PlanCarry(false, false, true) == Skip);
}
