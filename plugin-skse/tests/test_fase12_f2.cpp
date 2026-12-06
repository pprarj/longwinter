// test_fase12_f2.cpp
// Longwinter - Fase 12 etapa F2 (the conjured shelters on the ethereal art,
// the force field, the stations of each camp).
//
// D354: the lesser shelter is lw_ethereal_shelter_small alone; the greater
// is the large Spectral shell at 1.5 with the four bedrolls and the table of
// INTEGRACAO.txt at their offsets, never rescaled. D355: the Eye of Magnus
// barrier around each, one GLOB per piece so it goes with the shelter.
// D356: no kit installs a station by a conjured shelter. D357: each station
// counts for the tent nearest it.

#include "TestFramework.h"

#include "Mapper/Camp.h"
#include "Mapper/CampPlan.h"
#include "Mapper/CampPluginIds.inc"
#include "Mapper/MagicCatalog.h"
#include "Mapper/MapperParams.h"

#include <cmath>
#include <vector>

namespace
{
    namespace M = Longwinter::Mapper;

    const M::Shelter kMaior{ M::ShelterGrade::Especial, M::ShelterMaterial::Encerada, M::TentModel::Conjurado };
    const M::Shelter kMenor{ M::ShelterGrade::Avancada, M::ShelterMaterial::Encerada, M::TentModel::Conjurado };

    M::SiteAnchor Anchor()
    {
        M::SiteAnchor a;
        a.x = 1000.0f;
        a.y = 2000.0f;
        a.heading = 0.0f;
        return a;
    }

    // INTEGRACAO.txt (Spectral-Consolidado-2026-11-27), the frame of the
    // shell mesh: origin at the entrance, the interior along +Y, the final
    // offsets of the furniture at scale 1.
    struct Offset
    {
        float x, y, heading_deg;
    };
    const Offset kIntegracaoBeds[] = { { -126.0f, 175.0f, -90.0f }, { -126.0f, 290.0f, -90.0f }, { 126.0f, 175.0f, 90.0f },
        { 126.0f, 290.0f, 90.0f } };
    const Offset kIntegracaoTable = { 0.0f, 420.0f, 0.0f };
    const Offset kIntegracaoTableUse = { 0.0f, 347.0f, 0.0f };
    constexpr float kMaiorCenter = 234.0f; // 156 (the hulls) x 1.5, medida.txt

    // The mesh frame to the camp frame (medir.py, the shell turned by pi
    // with its camp point kMaiorCenter inside the entrance): the furniture
    // offsets are NOT multiplied by the shell scale.
    M::GroundPoint ToCamp(const Offset& o)
    {
        return { -o.x, kMaiorCenter - o.y };
    }
}

// --- D354: the greater shelter, four bedrolls and the table, no rescale ---

LW_TEST(Fase12F2_Maior_BedSpots_AreIntegracaoOffsets)
{
    const auto spots = M::BedSpotsOf(M::ShelterGrade::Especial, M::TentModel::Conjurado);
    LW_CHECK_EQ(static_cast<int>(spots.size()), 4);
    for (const auto& o : kIntegracaoBeds) {
        const M::GroundPoint c = ToCamp(o);
        bool found = false;
        for (const auto& s : spots) {
            if (std::abs(s.x - c.x) < 0.01f && std::abs(s.y - c.y) < 0.01f) {
                found = true;
                // The heading turns with the shell (pi): -90 reads 90, 90 reads 270.
                const float want = (o.heading_deg + 180.0f) * 3.14159265f / 180.0f;
                LW_CHECK_NEAR(s.angle, want, 0.001f);
            }
        }
        LW_CHECK(found);
    }
    LW_CHECK(M::BedArtOf(M::ShelterGrade::Especial, M::TentModel::Conjurado) == M::BedArt::Spectral);
    LW_CHECK_NEAR(M::BedSpotLiftUnits(M::ShelterGrade::Especial, M::TentModel::Conjurado), 1.5f, 0.001f);
}

LW_TEST(Fase12F2_Maior_Table_AtIntegracao_StationAtUseHint)
{
    const auto spot = M::InsideStationSpot(M::ShelterGrade::Especial, M::TentModel::Conjurado);
    LW_CHECK(spot.has_value());
    const M::GroundPoint use = ToCamp(kIntegracaoTableUse);
    LW_CHECK_NEAR(spot->x, use.x, 0.01f);
    LW_CHECK_NEAR(spot->y, use.y, 0.01f);
    const M::ConjuredLayout lay = M::LayoutConjured(Anchor(), kMaior, true, M::MapperParams{});
    LW_CHECK(lay.table_art.has_value());
    LW_CHECK(lay.station.has_value());
    const M::GroundPoint table = ToCamp(kIntegracaoTable);
    LW_CHECK_NEAR(lay.table_art->x, 1000.0f + table.x, 0.05f);
    LW_CHECK_NEAR(lay.table_art->y, 2000.0f + table.y, 0.05f);
    LW_CHECK_NEAR(lay.table_lift_units, 1.5f, 0.001f);
    LW_CHECK(!M::LanternSpotOf(M::ShelterGrade::Especial, M::TentModel::Conjurado).has_value());
}

LW_TEST(Fase12F2_Maior_Layout_FurnitureNotScaled_ShellIs)
{
    const M::ConjuredLayout lay = M::LayoutConjured(Anchor(), kMaior, true, M::MapperParams{});
    LW_CHECK_NEAR(lay.shell.scale, 1.5f, 0.001f);
    LW_CHECK_EQ(static_cast<int>(lay.bed_art.size()), 4);
    LW_CHECK_EQ(static_cast<int>(lay.beds.size()), 4);
    // Heading 0: the camp frame is the world frame, the offsets as written.
    LW_CHECK_NEAR(lay.bed_art[0].x, 1126.0f, 0.05f);
    LW_CHECK_NEAR(lay.bed_art[0].y, 2059.0f, 0.05f);
    // The invisible bed 34 along the bedroll (its angle pi/2 is +X), 11.5 up.
    LW_CHECK_NEAR(lay.beds[0].x, 1160.0f, 0.05f);
    LW_CHECK_NEAR(lay.beds[0].y, 2059.0f, 0.05f);
    LW_CHECK_NEAR(lay.bed_lift_units, 13.0f, 0.001f);
    LW_CHECK(lay.fire.has_value());
    // The ref at the entrance: 234 toward +Y of the camp point, turned by pi.
    LW_CHECK_NEAR(lay.shell.ref_dx, 0.0f, 0.05f);
    LW_CHECK_NEAR(lay.shell.ref_dy, 234.0f, 0.05f);
    LW_CHECK_NEAR(lay.shell.angle_z, 3.14159265f, 0.001f);
}

LW_TEST(Fase12F2_Geometry_FromTheEtherealMeshes)
{
    const M::MapperParams params;
    LW_CHECK_NEAR(M::TentRadiusMeters(kMaior, params), 4.24f, 0.001f);
    LW_CHECK_NEAR(M::TentFrontMeters(kMaior, params), 3.71f, 0.001f);
    LW_CHECK_NEAR(M::TentRadiusMeters(kMenor, params), 1.44f, 0.001f);
    LW_CHECK_NEAR(M::OwnTentArtCenterUnits(kMenor), 90.0f, 0.001f);
    LW_CHECK_NEAR(M::OwnTentArtCenterUnits(kMaior), 234.0f, 0.001f);
    LW_CHECK_NEAR(M::TentArtTurn(M::TentModel::Conjurado), 3.14159265f, 0.001f);
    // The .ini never picks it (iModeloTenda is 0 or 1).
    LW_CHECK(M::TentModelOf(2) == M::TentModel::Atual);
}

// --- D354: the lesser shelter carries nothing beyond INTEGRACAO ---

LW_TEST(Fase12F2_Menor_ShellAlone)
{
    const M::ConjuredLayout lay = M::LayoutConjured(Anchor(), kMenor, false, M::MapperParams{});
    LW_CHECK_NEAR(lay.shell.scale, 1.0f, 0.001f);
    LW_CHECK(lay.bed_art.empty());
    LW_CHECK(lay.beds.empty());
    LW_CHECK(!lay.station.has_value());
    LW_CHECK(!lay.table_art.has_value());
    LW_CHECK(!lay.fire.has_value());
    LW_CHECK(M::BedSpotsOf(M::ShelterGrade::Avancada, M::TentModel::Conjurado).empty());
    LW_CHECK(!M::InsideStationSpot(M::ShelterGrade::Avancada, M::TentModel::Conjurado).has_value());
    LW_CHECK(!M::LanternSpotOf(M::ShelterGrade::Avancada, M::TentModel::Conjurado).has_value());
    const auto* menor = M::FindConjured(M::ConjuredShelter::Menor);
    LW_CHECK(menor != nullptr);
    LW_CHECK_EQ(menor->bed_local, 0u);
}

// --- D356: no installed station in a conjured shelter ---

LW_TEST(Fase12F2_Conjured_BasesOutOfTheCatalog_KitRefused)
{
    for (const auto& entry : M::ConjuredShelterCatalog()) {
        LW_CHECK(M::FindCampPlaced(entry.tent_local) == nullptr);
        LW_CHECK(M::FindCampPlaced(entry.bed_local == 0 ? 0xFFFFFFu : entry.bed_local) == nullptr);
    }
    LW_CHECK(M::FindCampPlaced(LW_CONJURED_STATION_ALCHEMY) == nullptr);
    LW_CHECK(M::FindCampPlaced(LW_CONJURED_ART_TABLE) == nullptr);
    // By a conjured shelter the camp sees no tent of ours (CampTentNearby
    // reads the catalog), so a station kit used there is refused.
    const M::CampCatalogEntry* kit = nullptr;
    for (const auto& entry : M::CampCatalog()) {
        if (entry.kind == M::CampPieceKind::Station && entry.station == M::StationKind::Alchemy && entry.permanent) {
            kit = &entry;
        }
    }
    LW_CHECK(kit != nullptr);
    M::MountRequest request;
    request.kits = { { kit->kit_local, 0, 1 } };
    request.chosen_kit = kit->kit_local;
    request.camp_nearby = M::CampTentNearby({}, M::MapperParams{});
    const auto plan = M::PlanMount(request, M::MapperParams{});
    LW_CHECK(plan.refusal == M::MountRefusal::NeedsTent);
}

// --- D355: the barrier, fitted outside the shell, one GLOB per piece ---

LW_TEST(Fase12F2_Barrier_FitsOutsideTheShell)
{
    // medida-barreira.txt: the inner wall (433 small, 3623 large) times the
    // scale clears the reach of the shell (137, 300) by the 35 of the fit.
    const M::BarrierFit small = M::ConjuredBarrierOf(M::ShelterGrade::Avancada);
    const M::BarrierFit large = M::ConjuredBarrierOf(M::ShelterGrade::Especial);
    LW_CHECK(small.mesh == M::BarrierMesh::Small);
    LW_CHECK(large.mesh == M::BarrierMesh::Large);
    LW_CHECK(433.0f * small.scale >= 137.0f + 34.0f);
    LW_CHECK(3623.0f * large.scale >= 300.0f + 33.0f);
    LW_CHECK_NEAR(small.lift_units, 189.0f * small.scale, 0.5f);
    LW_CHECK_NEAR(large.lift_units, 2402.0f * large.scale, 0.5f);
    // A whole percent: what the reference keeps (refScale, uint16 / 100).
    LW_CHECK_NEAR(small.scale * 100.0f, std::round(small.scale * 100.0f), 0.001f);
    LW_CHECK_NEAR(large.scale * 100.0f, std::round(large.scale * 100.0f), 0.001f);
    const M::ConjuredLayout lay = M::LayoutConjured(Anchor(), kMaior, true, M::MapperParams{});
    LW_CHECK_NEAR(lay.barrier.x, 1000.0f, 0.01f);
    LW_CHECK_NEAR(lay.barrier.y, 2000.0f, 0.01f);
    LW_CHECK_NEAR(lay.barrier.scale, large.scale, 0.0001f);
}

LW_TEST(Rodada11_ConjuredProtectionEndsAtTheVisibleField)
{
    const M::MapperParams params;
    for (const auto shelter : { kMenor, kMaior }) {
        const auto field = M::ConjuredBarrierOf(shelter.grade);
        const float wall = (field.mesh == M::BarrierMesh::Small ? 433.0f : 3623.0f) * field.scale;
        const bool small = field.mesh == M::BarrierMesh::Small;
        LW_CHECK_NEAR(field.scale, small ? 0.8f : 0.2f, 1e-5f);
        LW_CHECK_NEAR(small ? 226.8f + field.Relift(1.20f) : 720.6f + field.Relift(0.30f), field.lift_units, 0.001f);
        LW_CHECK(M::ResolveShelter({ { shelter, 0.0f } }, params).grade == shelter.grade);
        LW_CHECK(M::ResolveShelter({ { shelter, wall - 1.0f } }, params).grade == shelter.grade);
        LW_CHECK(M::ResolveShelter({ { shelter, wall + 1.0f } }, params).grade == M::ShelterGrade::None);
        LW_CHECK(M::WithinConjuredHeight(shelter.grade, field.Height() - 1.0f));
        LW_CHECK(!M::WithinConjuredHeight(shelter.grade, field.Height() + 1.0f));
        LW_CHECK(!M::WithinConjuredHeight(shelter.grade, -71.0f));
    }
}

LW_TEST(Rodada12_ConjuredCrossingOverlapsPhysicalCoverAndSeedsSilently)
{
    const M::MapperParams params;
    const M::Shelter physical{ M::ShelterGrade::Especial, M::ShelterMaterial::Forrada, M::TentModel::Proprio };
    LW_CHECK(M::ResolveShelter({ { physical, 0.0f }, { kMenor, 340.0f } }, params).model == M::TentModel::Conjurado);
    LW_CHECK(M::ResolveShelter({ { physical, 0.0f }, { kMenor, 350.0f } }, params).model == M::TentModel::Proprio);
    M::ConjuredCrossing crossing;
    LW_CHECK(crossing.Update(1, true) == nullptr);
    LW_CHECK(crossing.Update(1, false) == nullptr);
    LW_CHECK(crossing.Update(1, true) == nullptr);
    LW_CHECK(crossing.Update(1, false) == nullptr);
    LW_CHECK(crossing.Update(1, false) != nullptr);
    LW_CHECK(crossing.Update(1, false) == nullptr);
    LW_CHECK(crossing.Update(1, true) == nullptr);
    LW_CHECK(crossing.Update(1, true) != nullptr);
    LW_CHECK(crossing.Update(1, true) == nullptr);
    LW_CHECK(crossing.Update(0, false) == nullptr); // dismissal or expiry
    LW_CHECK(crossing.Update(0, false) == nullptr);
    LW_CHECK(crossing.Update(2, true) == nullptr); // new field cast over the actor
}

LW_TEST(Rodada12_LinedFloorChecksFourBedFootprintsInTheRotatedFrame)
{
    const M::MapperParams params;
    M::MountPlan plan;
    plan.tent_model = M::TentModel::Proprio;
    for (const auto& entry : M::CampCatalog()) {
        if (entry.kind == M::CampPieceKind::Tent && entry.material == M::ShelterMaterial::Forrada
            && entry.grade == M::ShelterGrade::Especial) {
            plan.tent = { &entry, 0 };
            break;
        }
    }
    LW_CHECK(M::HasLinedFloor(plan));
    auto turned = Anchor();
    turned.heading = 1.57079633f;
    const auto laid = M::LayoutBlueprint(turned, plan, params);
    LW_CHECK_EQ(laid.size(), 5U);
    LW_CHECK(laid.front().role == M::LaidRole::Tent && laid.back().role == M::LaidRole::Bed);
    const auto points = M::LinedFloorPoints(turned, laid);
    LW_CHECK_EQ(points.size(), 92U);
    for (std::size_t i = 0; i < 4; ++i) {
        const auto& bed = laid[i + 1];
        LW_CHECK_NEAR(points[52 + i * 10 + 4].x, bed.x, 0.001f);
        LW_CHECK_NEAR(points[52 + i * 10 + 4].y, bed.y, 0.001f);
        const auto marker = M::AheadOf(bed.x, bed.y, bed.angle_z, M::BedMarkerOffsetOf(M::BedArt::Compact).forward);
        LW_CHECK_NEAR(points[52 + i * 10 + 9].x, marker.x, 0.001f);
        LW_CHECK_NEAR(points[52 + i * 10 + 9].y, marker.y, 0.001f);
    }
    M::SiteSurvey site;
    site.pieces.resize(1);
    site.pieces[0].samples.fill({ true, 100.0f, 0.0f });
    site.pieces[0].has_door = true;
    site.pieces[0].door = { true, 100.0f, 0.0f };
    site.lined_floor.resize(points.size(), { true, 100.0f, 0.0f });
    site.lined_approach.fill({ true, 100.0f, 0.0f });
    site.lined_floor[76].ground_z = 104.0f;
    LW_CHECK(M::ValidateSite(site, params).Valid());
    LW_CHECK_NEAR(M::MeasureLinedSeat(site).floor_z, 104.0f, 0.01f);
    site.lined_floor[76].obstacle_above_m = 0.20f;
    LW_CHECK(M::ValidateSite(site, params).refusal == M::SiteRefusal::Obstacle);
    site.lined_floor[76].obstacle_above_m = 0.0f;
    site.lined_floor[76].ground_z = 140.0f + params.blueprint_porta_desnivel_metros * M::kUnitsPerMeter;
    LW_CHECK(M::ValidateSite(site, params).refusal == M::SiteRefusal::DoorSlope);
}

LW_TEST(Rodada13_FoundationAcceptsModerateGapsWithASafeThreshold)
{
    const M::MapperParams params;
    M::SiteSurvey site;
    site.pieces.resize(1);
    site.pieces.front().samples.fill({ true, 100.0f, 0.0f });
    site.pieces.front().door = { true, 130.0f, 0.0f };
    site.pieces.front().has_door = true;
    site.lined_floor = { { true, 100.0f, 0.0f }, { true, 100.0f, 0.0f } };
    site.lined_approach.fill({ true, 100.0f, 0.0f });
    LW_CHECK(M::ValidateSite(site, params).Valid());

    site.lined_floor = { { true, 80.0f, 0.0f }, { true, 130.0f, 0.0f } };
    site.lined_approach.fill({ true, 118.0f, 0.0f });
    const auto moderate = M::MeasureLinedSeat(site);
    LW_CHECK(M::ValidateSite(site, params).Valid());
    LW_CHECK_NEAR(moderate.floor_z, 130.0f, 0.01f);
    LW_CHECK_NEAR(moderate.gap_units, 50.0f, 0.01f);
    LW_CHECK_NEAR(M::LinedEntrance(site, moderate.plane, params).measured * M::kUnitsPerMeter, 12.0f, 0.01f);

    site.lined_approach[0].obstacle_above_m = 0.21f;
    site.lined_approach[1].obstacle_above_m = 0.21f;
    LW_CHECK(M::ValidateSite(site, params).Valid()); // third route is clear
    site.lined_approach[2].obstacle_above_m = 0.21f;
    LW_CHECK(M::ValidateSite(site, params).refusal == M::SiteRefusal::Obstacle);
    site.lined_approach.fill({ true, 100.0f, 0.0f });
    LW_CHECK(M::ValidateSite(site, params).refusal == M::SiteRefusal::DoorSlope);
    site.lined_approach.fill({ true, 118.0f, 0.0f });
    site.lined_floor[0].ground_z = 65.0f;
    LW_CHECK(M::ValidateSite(site, params).refusal == M::SiteRefusal::FoundationGap);
    site.has_water = true;
    site.water_z = 70.0f;
    LW_CHECK(M::ValidateSite(site, params).refusal == M::SiteRefusal::Water);
}

LW_TEST(Rodada13_AlchemyPairSurvivesEitherAttachmentOrder)
{
    const auto fits = [](float x, float y, float yaw) {
        return M::FitsAlchemyArt(1000.0f, 1200.0f, 119.0f, yaw, x, y, 119.0f, yaw);
    };
    LW_CHECK(fits(1000.0f, 1273.0f, 0.0f));
    LW_CHECK(fits(1073.0f, 1200.0f, 1.57079633f));
    LW_CHECK(!fits(1000.0f, 1273.0f, 1.57079633f));
    LW_CHECK(!fits(1000.0f, 1127.0f, 0.0f));
    using V = M::AlchemyVisibility;
    LW_CHECK(M::AlchemyVisibilityOf(false, true) == V::NoBench);
    LW_CHECK(M::AlchemyVisibilityOf(true, false) == V::ShowBench);
    LW_CHECK(M::AlchemyVisibilityOf(true, true) == V::HideBench);
    LW_CHECK(M::AlchemyVisibilityOf(false, false) == V::NoBench);
    LW_CHECK(M::AlchemyVisibilityOf(true, false) == V::ShowBench); // unload art first, or a legacy bench
    LW_CHECK(M::AlchemyVisibilityOf(true, true) == V::HideBench); // return to the cell

    M::MountPlan single;
    single.station_tent = M::NearbyTent{ 1000.0f, 1200.0f, 3.14159265f, M::ShelterGrade::Especial,
        M::TentModel::Proprio, M::ShelterMaterial::Forrada, 0.0f, 173.0f };
    for (const auto& entry : M::CampCatalog()) {
        if (entry.station == M::StationKind::Alchemy && entry.permanent) {
            single.stations.push_back({ &entry, 0 });
            break;
        }
    }
    const auto laid = M::LayoutCamp(Anchor(), single, M::MapperParams{});
    LW_CHECK_EQ(laid.size(), 1U);
    LW_CHECK(laid.front().on_existing_floor);
    LW_CHECK(laid.front().support_z && *laid.front().support_z == 175.0f);
}

LW_TEST(Rodada14_LandSupportsThePadButSeparateSolidAndWaterStillReject)
{
    const M::MapperParams params;
    M::SiteSurvey site;
    site.pieces.resize(2);
    site.pieces[0].samples.fill({ true, 100.0f, 0.0f });
    auto& fire = site.pieces[1];
    fire.role = M::LaidRole::Campfire;
    fire.footprint_m = 107.0f / M::kUnitsPerMeter;
    fire.samples.fill({ true, 100.0f, 0.0f });
    auto& contact = fire.samples[0];
    contact.land_z = 65.0f;
    contact.ground_z = 65.0f;
    contact.solid_z = 100.0f;
    M::ApplyGroundHit(contact, false);
    const auto solid = M::ValidateSite(site, params);
    LW_CHECK(solid.refusal == M::SiteRefusal::Obstacle);
    LW_CHECK_EQ(solid.piece, 1);
    LW_CHECK(M::CanPitchTentAlone(site, solid, params));
    LW_CHECK(solid.sample && solid.sample->land_z == 65.0f && solid.sample->solid_z == 100.0f);
    contact.obstacle_above_m = 0.0f;
    M::ApplyGroundHit(contact, true);
    LW_CHECK(M::ValidateSite(site, params).Valid());
    LW_CHECK_NEAR(contact.ground_z, 100.0f, 0.001f);
    contact.water_depth_m = 0.14f;
    LW_CHECK(M::ValidateSite(site, params).refusal == M::SiteRefusal::Water);
    site.pieces[0].samples[0].obstacle_above_m = 0.62f;
    LW_CHECK(!M::CanPitchTentAlone(site, M::ValidateSite(site, params), params));
}

LW_TEST(Rodada14_LinedTentsShareOneEntranceFireUnderCanvasOnly)
{
    const float distance = 3.96f * M::kUnitsPerMeter;
    for (const auto grade : { M::ShelterGrade::Avancada, M::ShelterGrade::Especial }) {
        const auto center = M::LinedCanvasCoverage(grade, 0.0f, 0.0f, 0.0f);
        const auto back = M::LinedCanvasCoverage(grade, 0.0f, -180.0f, 0.0f);
        const auto doorway = M::LinedCanvasCoverage(grade, 0.0f, 275.0f, 0.0f);
        const auto outside = M::LinedCanvasCoverage(grade, 0.0f, 400.0f, 0.0f);
        LW_CHECK_NEAR(M::LinedFireDistance(distance, center) / M::kUnitsPerMeter, 2.4f, 0.001f);
        LW_CHECK_NEAR(M::LinedFireDistance(distance, back) / M::kUnitsPerMeter, 2.4f, 0.001f);
        LW_CHECK(M::LinedFireDistance(distance, doorway) < distance);
        LW_CHECK_NEAR(M::LinedFireDistance(distance, outside), distance, 0.001f);
        LW_CHECK_NEAR(M::LinedFireDistance(50.0f, center), 50.0f, 0.001f);
    }
}

LW_TEST(Rodada15_PreviewAndActorContactsLeaveTheRealSurfaceOrObstacle)
{
    using Kind = M::SiteContactKind;
    const M::MapperParams params;
    std::optional<M::SiteContact> picked;
    M::SiteSample sample{ true, -11983.2f };
    sample.land_z = sample.ground_z;
    // Recorded first contacts. Normals and the deeper contact are fixtures.
    M::ConsiderSiteContact(picked, sample, { Kind::Ignore, -11814.5f, 1.0f, 15, 0xFF0009EA, 0xFE0B3922 });
    M::ConsiderSiteContact(picked, sample, { Kind::Ignore, -11940.8f, 1.0f, 57, 0xB9988, 0xB9981 });
    M::ConsiderSiteContact(picked, sample, { Kind::Land, -11983.2f, 1.0f, 17, 0, 0 });
    M::ConsiderSiteContact(picked, sample, { Kind::FixedSurface, -11926.3f, 0.98f, 1, 0xD4FE7, 0x6021D });
    LW_CHECK(picked && picked->base == 0x6021D && sample.ignored_hits == 2);
    M::ApplySiteContact(sample, *picked, false, params);
    LW_CHECK_NEAR(sample.ground_z, -11926.3f, 0.01f);
    LW_CHECK_EQ(sample.obstacle_above_m, 0.0f);

    M::SiteSurvey site;
    site.pieces.resize(2);
    site.pieces.front().samples.fill({ true, -11930.0f });
    auto& fire = site.pieces.back();
    fire.role = M::LaidRole::Campfire;
    fire.footprint_m = 107.0f / M::kUnitsPerMeter;
    fire.samples.fill(sample);
    for (std::size_t i = 0; i < fire.samples.size(); ++i) {
        fire.samples[i].x = 30.0f * static_cast<float>(i);
    }
    M::ConfirmSiteSupports(fire.samples, params);
    LW_CHECK(M::ValidateSite(site, params).Valid());
    // A short, isolated lip over LAND retains its obstruction.
    for (std::size_t i = 1; i < fire.samples.size(); ++i) {
        fire.samples[i].fixed_support = false;
        fire.samples[i].ground_z = sample.land_z;
    }
    M::ConfirmSiteSupports(fire.samples, params);
    auto verdict = M::ValidateSite(site, params);
    LW_CHECK(verdict.refusal == M::SiteRefusal::Obstacle);
    LW_CHECK(M::CanPitchTentAlone(site, verdict, params));
    M::ApplySiteContact(fire.samples[0], { Kind::FixedSurface, -11897.2f, 0.5f, 13, 0x9C9A1, 0x60D86 }, false, params);
    LW_CHECK(M::ValidateSite(site, params).refusal == M::SiteRefusal::Obstacle);
    fire.samples[0].water_depth_m = 0.20f;
    LW_CHECK(M::ValidateSite(site, params).refusal == M::SiteRefusal::Water);
}

LW_TEST(Rodada15_LinedFloorAllowsRimGapWithBedsAndThresholdSupported)
{
    M::SiteSurvey site;
    site.pieces.resize(1);
    site.pieces.front().samples.fill({ true, 100.0f });
    site.lined_floor.resize(92, { true, 100.0f });
    site.lined_approach.fill({ true, 100.0f });
    site.lined_floor[0].ground_z = 25.0f;
    const auto fit = M::MeasureLinedSeat(site);
    LW_CHECK_NEAR(fit.gap_units, 75.0f, 0.001f);
    LW_CHECK_NEAR(fit.bearing_gap_units, 0.0f, 0.001f);
    LW_CHECK(M::ValidateSite(site, M::MapperParams{}).Valid());
    site.lined_floor[76].ground_z = 25.0f;
    LW_CHECK(M::ValidateSite(site, M::MapperParams{}).refusal == M::SiteRefusal::FoundationGap);
}

LW_TEST(Rodada15_ReconstructedDoorAndAcceptedSiteUseCoreHeight)
{
    const M::MapperParams params;
    M::SiteSurvey site;
    site.pieces.resize(1);
    site.pieces.front().samples.fill({ true, -12077.4f });
    site.lined_floor.resize(92, { true, -12077.4f });
    site.lined_floor[0].ground_z = -12036.8f; // reconstructed peak at the rim
    site.lined_floor[6].ground_z = -12110.1f;
    site.lined_floor[10].ground_z = -12087.4f;
    site.lined_floor[76].ground_z = -12046.4f;
    site.lined_floor[49].ground_z = site.lined_floor[50].ground_z = site.lined_floor[51].ground_z = -12046.4f;
    site.lined_approach.fill({ true, -12049.5f });
    auto seat = M::MeasureLinedSeat(site);
    LW_CHECK_NEAR(seat.floor_z, -12046.4f, 0.01f);
    LW_CHECK_NEAR(seat.bearing_gap_units, 41.0f, 0.01f);
    LW_CHECK(M::ValidateSite(site, params).Valid());

    // The recorded failed first contact was -11968.9 with a 0.69 m
    // step. Reconstruct a perimeter high and continuous entrance.
    site.pieces.front().samples.fill({ true, -11968.9f });
    site.lined_floor.assign(92, { true, -11960.0f });
    site.lined_floor[0].ground_z = -11920.6f;
    site.lined_approach.fill({ true, -11968.9f });
    LW_CHECK_NEAR(M::MeasureLinedSeat(site).floor_z, -11960.0f, 0.01f);
    LW_CHECK(M::ValidateSite(site, params).Valid());
    site.lined_approach[3].ground_z = site.lined_approach[4].ground_z = site.lined_approach[5].ground_z = -12005.0f;
    LW_CHECK(M::ValidateSite(site, params).refusal == M::SiteRefusal::DoorSlope);
    site.lined_approach.fill({ true, -11968.9f });
    site.lined_floor[76].obstacle_above_m = 0.25f;
    LW_CHECK(M::ValidateSite(site, params).refusal == M::SiteRefusal::Obstacle);
    site.lined_floor[76].obstacle_above_m = 0.0f;
    site.pieces.emplace_back();
    site.pieces.back().role = M::LaidRole::Station;
    site.pieces.back().samples.fill({ true, -11960.0f, 0.7f });
    const auto full = M::ValidateSite(site, params);
    LW_CHECK(full.refusal == M::SiteRefusal::Obstacle && full.piece == 1);
    LW_CHECK(M::CanPitchTentAlone(site, full, params));
}

LW_TEST(Rodada15_GreaterFireRetentionStaysUnderCanvas)
{
    const float cover = M::GreaterCanvasCoverage(0.0f, 0.0f, 0.0f);
    const float edge = M::GreaterCanvasCoverage(0.0f, 218.0f, 0.0f);
    const float field = M::GreaterCanvasCoverage(0.0f, 260.0f, 0.0f);
    const float d = 5.285f * M::kUnitsPerMeter;
    LW_CHECK_NEAR(cover, 1.0f, 0.001f);
    LW_CHECK_NEAR(edge, 0.5f, 0.001f);
    LW_CHECK_NEAR(field, 0.0f, 0.001f);
    LW_CHECK_NEAR(M::GreaterFireDistance(d, field), d, 0.001f);
    LW_CHECK(M::GreaterFireDistance(d, cover) < M::GreaterFireDistance(d, edge));
    LW_CHECK_NEAR(M::GreaterFireDistance(d, cover), 2.4f * M::kUnitsPerMeter, 0.001f);
    LW_CHECK_NEAR(M::GreaterFireDistance(3.08f * M::kUnitsPerMeter, cover), M::GreaterFireDistance(d, cover), 0.001f);
    const float near = 1.767f * M::kUnitsPerMeter;
    LW_CHECK_NEAR(M::GreaterFireDistance(near, cover), near, 0.001f);
}

LW_TEST(Rodada16_LinedBedsMatchTheirSlotsAcrossTheCellBoundary)
{
    const M::MapperParams params;
    M::MountPlan plan;
    plan.tent_model = M::TentModel::Proprio;
    for (const auto& entry : M::CampCatalog()) {
        if (entry.kind == M::CampPieceKind::Tent && entry.material == M::ShelterMaterial::Forrada
            && entry.grade == M::ShelterGrade::Especial) {
            plan.tent = { &entry, 0 };
            break;
        }
    }
    const M::SiteAnchor anchor{ 122959.6f, 97783.7f, 3.159f };
    const auto slots = M::LayoutBeds(anchor, plan, params, true);
    LW_CHECK_EQ(slots.size(), 4U);
    const std::array arts{ std::pair{122758.2f, 97702.2f}, std::pair{123158.1f, 97695.3f},
        std::pair{122761.3f, 97882.2f}, std::pair{123161.3f, 97875.2f} };
    const std::array markers{ std::pair{122703.2f, 97703.2f}, std::pair{123213.1f, 97694.3f},
        std::pair{122706.3f, 97883.1f}, std::pair{123216.3f, 97874.3f} };
    for (std::size_t i = 0; i < slots.size(); ++i) {
        auto art = slots[i];
        art.x = arts[i].first;
        art.y = arts[i].second;
        art.support_z = -11958.9f;
        auto marker = art;
        marker.x = markers[i].first;
        marker.y = markers[i].second;
        marker.support_z = -11942.4f;
        LW_CHECK(M::FitsBedArt(slots[i], art));
        LW_CHECK(M::FitsBedMarker(art, marker, M::BedArt::Normal));
        LW_CHECK(!M::FitsBedArt(slots[(i + 1) % slots.size()], art));
        const bool local_cell_visible = art.x + 90.0f > 122880.0f;
        LW_CHECK_EQ(local_cell_visible, i % 2 == 1);
        LW_CHECK(art.x + 4352.0f > 122880.0f);
        marker.x += 280.0f; // same kind in the neighbouring camp
        LW_CHECK(!M::FitsBedMarker(art, marker, M::BedArt::Normal));
    }
}

LW_TEST(Fase12F2_Barrier_GoesWithTheShelter_AGlobPerPiece)
{
    // Every piece the layout lays beyond the tent, the first bed and the
    // fire has a GLOB of its own, the barrier first: RemoveConjured deletes
    // what the GLOBs hold, so the barrier and the furniture go with it.
    const auto further = [](const M::ConjuredLayout& lay) {
        int n = 1; // the barrier
        n += static_cast<int>(lay.bed_art.size());
        n += lay.beds.empty() ? 0 : static_cast<int>(lay.beds.size()) - 1;
        n += lay.table_art ? 1 : 0;
        n += lay.station ? 1 : 0;
        return n;
    };
    LW_CHECK_EQ(further(M::LayoutConjured(Anchor(), kMaior, true, M::MapperParams{})), LW_CONJURED_MAIOR_PIECES);
    LW_CHECK_EQ(further(M::LayoutConjured(Anchor(), kMenor, false, M::MapperParams{})), LW_CONJURED_MENOR_PIECES);
    LW_CHECK_EQ(LW_GLOB_CONJURED_MAIOR_PIECE_FIRST, LW_GLOB_CONJURED_MENOR_PIECE_FIRST + LW_CONJURED_MENOR_PIECES);
}

// --- D357: the stations of each camp ---

LW_TEST(Fase12F2_StationsOfCamp_NearestTentKeepsIt)
{
    const M::GroundPoint mine{ 0.0f, 0.0f };
    const std::vector<M::GroundPoint> neighbour = { { 1000.0f, 0.0f } }; // 14 m off, inside the 15 m radius
    const std::vector<M::StationPoint> standing = { { M::StationKind::Alchemy, 300.0f, 0.0f },
        { M::StationKind::Tanning, 800.0f, 0.0f }, { M::StationKind::Grindstone, 700.0f, 100.0f },
        { M::StationKind::Workbench, 500.0f, 0.0f } }; // the last a tie: it stays here
    const auto counted = M::StationsOfCamp(mine, neighbour, standing);
    LW_CHECK_EQ(static_cast<int>(counted.size()), 2);
    LW_CHECK(counted[0] == M::StationKind::Alchemy);
    LW_CHECK(counted[1] == M::StationKind::Workbench);
    // No other tent: every station is of this camp, as D351.
    LW_CHECK_EQ(static_cast<int>(M::StationsOfCamp(mine, {}, standing).size()), 4);
}

LW_TEST(Fase12F2_StationsOfCamp_NeighbourNoLongerFillsTheLimit)
{
    // The medium tent takes 2 (D351). A neighbour camp 14 m off carries 2;
    // this camp none: the kit used here is no longer refused.
    const std::vector<M::StationPoint> standing = { { M::StationKind::Tanning, 900.0f, 0.0f },
        { M::StationKind::Grindstone, 1100.0f, 0.0f } };
    const std::vector<M::GroundPoint> neighbour = { { 1000.0f, 0.0f } };
    const M::CampCatalogEntry* kit = nullptr;
    for (const auto& entry : M::CampCatalog()) {
        if (entry.kind == M::CampPieceKind::Station && entry.station == M::StationKind::Tanning && entry.permanent) {
            kit = &entry;
        }
    }
    LW_CHECK(kit != nullptr);
    M::MountRequest request;
    request.kits = { { kit->kit_local, 0, 1 } };
    request.chosen_kit = kit->kit_local;
    request.camp_nearby = true;
    request.tent_nearby = M::NearbyTent{ 0.0f, 0.0f, 3.14159265f, M::ShelterGrade::Avancada, M::TentModel::Proprio };
    request.stations_nearby = M::StationsOfCamp({ 0.0f, 0.0f }, neighbour, standing);
    LW_CHECK(request.stations_nearby.empty());
    LW_CHECK(M::PlanMount(request, M::MapperParams{}).refusal != M::MountRefusal::StationLimit);
    // Counted as before (every station near), the same kit was refused.
    request.stations_nearby = { M::StationKind::Tanning, M::StationKind::Grindstone };
    LW_CHECK(M::PlanMount(request, M::MapperParams{}).refusal == M::MountRefusal::StationLimit);
}
