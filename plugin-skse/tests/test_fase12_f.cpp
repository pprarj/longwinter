// test_fase12_f.cpp
// Longwinter - Fase 12 etapa F (the Codex consolidated meshes, the usable
// furniture, the stations by tent size).
//
// D349: the size of each own tent from the consolidated meshes, and the
// camp point of the large ones off their origin. D350: the beds and the
// table of the Codex layout.json. D351: how many stations each size takes,
// and the rule for a camp already over it. D352: the own tents by default.

#include "TestFramework.h"

#include "Mapper/Camp.h"
#include "Mapper/CampPlan.h"
#include "Mapper/CampWheel.h"
#include "Mapper/Ini.h"
#include "Mapper/MapperParams.h"

#include <cmath>
#include <string>
#include <vector>

namespace
{
    namespace M = Longwinter::Mapper;

    const M::CampCatalogEntry* TentOf(M::ShelterGrade grade, M::ShelterMaterial material)
    {
        for (const auto& entry : M::CampCatalog()) {
            if (entry.kind == M::CampPieceKind::Tent && entry.grade == grade && entry.material == material) {
                return &entry;
            }
        }
        return nullptr;
    }

    const M::CampCatalogEntry* StationKit(M::StationKind station, bool permanent = true)
    {
        for (const auto& entry : M::CampCatalog()) {
            if (entry.kind == M::CampPieceKind::Station && entry.station == station && entry.permanent == permanent) {
                return &entry;
            }
        }
        return nullptr;
    }

    const std::vector<M::StationKind> kAllStations = { M::StationKind::Alchemy, M::StationKind::Cooking,
        M::StationKind::Tanning, M::StationKind::Grindstone, M::StationKind::Workbench };

    // The tent kit and one permanent kit of every station, with firewood
    // for the fire (the pot needs it).
    M::MountRequest FullCamp(const M::CampCatalogEntry* tent)
    {
        M::MountRequest request;
        request.kits = { { tent->kit_local, 0, 1 } };
        for (const auto station : kAllStations) {
            request.kits.push_back({ StationKit(station)->kit_local, 0, 1 });
        }
        request.firewood = { { 0, 20 } };
        return request;
    }

    int Count(const M::MountPlan& plan, M::StationKind station)
    {
        int n = 0;
        for (const auto& take : plan.stations) {
            n += take.entry && take.entry->station == station ? 1 : 0;
        }
        return n;
    }

    M::MountRequest AloneBeside(M::StationKind station, M::ShelterGrade grade, std::vector<M::StationKind> standing,
        M::TentModel model = M::TentModel::Proprio)
    {
        M::MountRequest request;
        request.kits = { { StationKit(station)->kit_local, 0, 1 } };
        request.chosen_kit = StationKit(station)->kit_local;
        request.camp_nearby = true;
        request.fire_nearby = M::NearbyFire{ 0.0f, 300.0f, 0.0f, 300.0f };
        request.tent_nearby = M::NearbyTent{ 0.0f, 0.0f, 3.14159265f, grade, model };
        request.stations_nearby = std::move(standing);
        return request;
    }
}

// --- D351: the limits 0/1/2/5, never the table in the small tent ---

LW_TEST(Fase12F_Limits_ByGrade)
{
    LW_CHECK_EQ(M::StationLimitOf(M::ShelterGrade::Improvisada), 0);
    LW_CHECK_EQ(M::StationLimitOf(M::ShelterGrade::Basica), 1);
    LW_CHECK_EQ(M::StationLimitOf(M::ShelterGrade::Avancada), 2);
    LW_CHECK_EQ(M::StationLimitOf(M::ShelterGrade::Especial), 5);
    LW_CHECK_EQ(M::StationLimitOf(M::ShelterGrade::None), 0);
    LW_CHECK(!M::StationFitsTent(M::StationKind::Alchemy, M::ShelterGrade::Basica));
    LW_CHECK(M::StationFitsTent(M::StationKind::Tanning, M::ShelterGrade::Basica));
    LW_CHECK(M::StationFitsTent(M::StationKind::Alchemy, M::ShelterGrade::Avancada));
    for (const auto station : kAllStations) {
        LW_CHECK(!M::StationFitsTent(station, M::ShelterGrade::Improvisada));
    }
}

LW_TEST(Fase12F_Limits_FullCampKeepsToTheSizeInBothModels)
{
    const struct
    {
        M::ShelterGrade grade;
        M::ShelterMaterial material;
        int limit;
    } cases[] = { { M::ShelterGrade::Improvisada, M::ShelterMaterial::Simples, 0 },
        { M::ShelterGrade::Basica, M::ShelterMaterial::Encerada, 1 }, { M::ShelterGrade::Basica, M::ShelterMaterial::Forrada, 1 },
        { M::ShelterGrade::Avancada, M::ShelterMaterial::Encerada, 2 }, { M::ShelterGrade::Avancada, M::ShelterMaterial::Forrada, 2 },
        { M::ShelterGrade::Especial, M::ShelterMaterial::Encerada, 5 }, { M::ShelterGrade::Especial, M::ShelterMaterial::Forrada, 5 } };
    for (const int model : { 0, 1 }) {
        M::MapperParams params;
        params.modelo_tenda = model;
        for (const auto& c : cases) {
            const auto* tent = TentOf(c.grade, c.material);
            LW_CHECK(tent != nullptr);
            if (!tent) {
                continue;
            }
            const auto plan = M::PlanMount(FullCamp(tent), params);
            LW_CHECK(plan.refusal == M::MountRefusal::None);
            LW_CHECK_EQ(static_cast<int>(plan.stations.size()), c.limit);
            LW_CHECK_EQ(plan.station_limit, c.limit);
            LW_CHECK_EQ(plan.stations_left_out, 5 - c.limit);
            if (c.grade == M::ShelterGrade::Basica) {
                LW_CHECK_EQ(Count(plan, M::StationKind::Alchemy), 0); // never the table in the small tent
            }
        }
    }
}

LW_TEST(Fase12F_Limits_TheMediumTentTakesTheFirstTwoInOrder)
{
    const auto plan = M::PlanMount(FullCamp(TentOf(M::ShelterGrade::Avancada, M::ShelterMaterial::Encerada)), M::MapperParams{});
    LW_CHECK_EQ(plan.stations.size(), std::size_t{ 2 });
    LW_CHECK_EQ(Count(plan, M::StationKind::Alchemy), 1);
    LW_CHECK_EQ(Count(plan, M::StationKind::Cooking), 1);
    // The small tent skips the table and takes the next one.
    const auto small = M::PlanMount(FullCamp(TentOf(M::ShelterGrade::Basica, M::ShelterMaterial::Encerada)), M::MapperParams{});
    LW_CHECK_EQ(Count(small, M::StationKind::Cooking), 1);
}

LW_TEST(Fase12F_Limits_KitAloneBesideTheTent)
{
    const M::MapperParams params;
    // Room left: it goes up.
    LW_CHECK(M::PlanMount(AloneBeside(M::StationKind::Tanning, M::ShelterGrade::Avancada, { M::StationKind::Alchemy }), params).refusal
             == M::MountRefusal::None);
    // Full: refused, nothing taken.
    const auto full = M::PlanMount(
        AloneBeside(M::StationKind::Tanning, M::ShelterGrade::Avancada, { M::StationKind::Alchemy, M::StationKind::Grindstone }), params);
    LW_CHECK(full.refusal == M::MountRefusal::StationLimit);
    LW_CHECK(full.stations.empty());
    // The makeshift tent takes none; the small one never the table.
    LW_CHECK(M::PlanMount(AloneBeside(M::StationKind::Tanning, M::ShelterGrade::Improvisada, {}), params).refusal
             == M::MountRefusal::StationLimit);
    LW_CHECK(M::PlanMount(AloneBeside(M::StationKind::Alchemy, M::ShelterGrade::Basica, {}), params).refusal
             == M::MountRefusal::StationNotInTent);
    // The pot on the fire beside a full tent keeps to it too.
    LW_CHECK(M::PlanMount(AloneBeside(M::StationKind::Cooking, M::ShelterGrade::Basica, { M::StationKind::Tanning }), params).refusal
             == M::MountRefusal::StationLimit);
    // The Nordic tents keep the same limits.
    LW_CHECK(M::PlanMount(AloneBeside(M::StationKind::Alchemy, M::ShelterGrade::Basica, {}, M::TentModel::Atual), params).refusal
             == M::MountRefusal::StationNotInTent);
    // The messages say why, short.
    LW_CHECK(!M::MountMessage(full).empty());
}

// --- D351: the old save, a camp already over its size ---

LW_TEST(Fase12F_OldSave_OverTheLimitRemovesNothingAndTakesNoMore)
{
    const M::MapperParams params;
    // A small tent of before the 12 F with three stations standing: a new
    // kit is refused, and the plan removes nothing (it only ever adds).
    const auto plan = M::PlanMount(AloneBeside(M::StationKind::Grindstone, M::ShelterGrade::Basica,
                                       { M::StationKind::Alchemy, M::StationKind::Tanning, M::StationKind::Workbench }),
        params);
    LW_CHECK(plan.refusal == M::MountRefusal::StationLimit);
    LW_CHECK(plan.stations.empty());
    LW_CHECK(plan.firewood_takes.empty());
}

// --- The wheel: the excess greyed with a short reason ---

LW_TEST(Fase12F_Wheel_GreysTheStationBesideAFullTent)
{
    const M::MapperParams params;
    auto request = AloneBeside(M::StationKind::Tanning, M::ShelterGrade::Basica, { M::StationKind::Grindstone });
    request.chosen_kit = 0;
    const auto slices = M::BuildWheel(request, params);
    bool found = false;
    for (const auto& slice : slices) {
        if (slice.entry && slice.entry->kind == M::CampPieceKind::Station) {
            found = true;
            LW_CHECK(slice.block == M::WheelBlock::StationLimit);
            LW_CHECK(!M::WheelReason(slice).empty());
            LW_CHECK(M::WheelReason(slice).size() < 48);
        }
    }
    LW_CHECK(found);
    // The tent slice with more kits than room: available, and it says how many.
    const auto tent_slices = M::BuildWheel(FullCamp(TentOf(M::ShelterGrade::Avancada, M::ShelterMaterial::Forrada)), params);
    bool tent_found = false;
    for (const auto& slice : tent_slices) {
        if (slice.entry && slice.entry->kind == M::CampPieceKind::Tent && slice.option == M::MountOption::Full) {
            tent_found = true;
            LW_CHECK(slice.Available());
            LW_CHECK_EQ(slice.stations_left_out, 3);
            LW_CHECK(M::WheelReason(slice) == "Room for 2 stations");
        }
    }
    LW_CHECK(tent_found);
}

// --- D350: the table inside only where the layout puts it ---

LW_TEST(Fase12F_Table_InsideOnlyWhereTheLayoutHasIt)
{
    const M::MapperParams params; // the own model, D352
    for (const auto material : { M::ShelterMaterial::Encerada, M::ShelterMaterial::Forrada }) {
        for (const auto grade : { M::ShelterGrade::Avancada, M::ShelterGrade::Especial }) {
            M::MountRequest request;
            request.kits = { { TentOf(grade, material)->kit_local, 0, 1 }, { StationKit(M::StationKind::Alchemy)->kit_local, 0, 1 } };
            const auto plan = M::PlanMount(request, params);
            const M::SiteAnchor anchor{ 1000.0f, 2000.0f, 0.0f };
            const auto laid = M::LayoutCamp(anchor, plan, params);
            const M::LaidPiece* table = nullptr;
            for (const auto& piece : laid) {
                table = piece.role == M::LaidRole::Station ? &piece : table;
            }
            LW_CHECK(table != nullptr);
            if (!table) {
                continue;
            }
            const float y = grade == M::ShelterGrade::Avancada ? -62.4f : -75.7f;
            LW_CHECK_NEAR(table->x, 1000.0f, 1e-2f);
            LW_CHECK_NEAR(table->y, 2000.0f + y, 1e-2f);
            LW_CHECK_NEAR(table->angle_z, 3.14159265f, 1e-4f);
            // The Codex table 73 ahead along the station: (0, -190) / (0, -218.1).
            const auto art = M::AheadOf(table->x, table->y, table->angle_z, M::kAlchemyArtForwardUnits);
            LW_CHECK_NEAR(art.x, 1000.0f, 1e-2f);
            LW_CHECK_NEAR(art.y, 2000.0f + y - 73.0f, 1e-2f);
        }
    }
    // No inside spot in the makeshift and the small one (the small takes no table).
    LW_CHECK(!M::InsideStationSpot(M::ShelterGrade::Improvisada, M::TentModel::Proprio));
    LW_CHECK(!M::InsideStationSpot(M::ShelterGrade::Basica, M::TentModel::Proprio));
}

// --- D349: the camp point of the large tents ---

LW_TEST(Fase12F_Center_LargeOwnTentRefOffItsMiddle)
{
    const M::Shelter large{ M::ShelterGrade::Especial, M::ShelterMaterial::Encerada, M::TentModel::Proprio };
    const M::Shelter medium{ M::ShelterGrade::Avancada, M::ShelterMaterial::Encerada, M::TentModel::Proprio };
    const M::Shelter nordic{ M::ShelterGrade::Especial, M::ShelterMaterial::Encerada, M::TentModel::Atual };
    LW_CHECK_NEAR(M::OwnTentArtCenterUnits(large), 315.0f * M::kLargeTentScale, 1e-4f);
    LW_CHECK_NEAR(M::OwnTentArtCenterUnits(medium), 0.0f, 1e-4f);
    LW_CHECK_NEAR(M::OwnTentArtCenterUnits(nordic), 0.0f, 1e-4f);
    // Round trip, any angle.
    for (const float a : { 0.0f, 0.7f, 3.14159265f, 5.0f }) {
        const auto ref = M::TentRefFromCenter(100.0f, -50.0f, a, large);
        const auto back = M::TentCenterFromRef(ref.x, ref.y, a, large);
        LW_CHECK_NEAR(back.x, 100.0f, 1e-3f);
        LW_CHECK_NEAR(back.y, -50.0f, 1e-3f);
        LW_CHECK_NEAR(std::hypot(ref.x - 100.0f, ref.y + 50.0f), 315.0f * M::kLargeTentScale, 1e-2f);
    }
    // Laid with camp heading 0: the ref turned by pi, so the art +Y (into the
    // tent) points to the camp -Y, and the origin (the entrance) is 315
    // toward the camp +Y, the entrance side.
    M::MountRequest request;
    request.kits = { { TentOf(M::ShelterGrade::Especial, M::ShelterMaterial::Encerada)->kit_local, 0, 1 } };
    const M::MapperParams params;
    const auto plan = M::PlanMount(request, params);
    const auto laid = M::LayoutCamp(M::SiteAnchor{ 0.0f, 0.0f, 0.0f }, plan, params);
    LW_CHECK(!laid.empty() && laid.front().role == M::LaidRole::Tent);
    if (!laid.empty()) {
        LW_CHECK_NEAR(laid.front().x, 0.0f, 1e-3f);
        LW_CHECK_NEAR(laid.front().y, 0.0f, 1e-3f);
        LW_CHECK_NEAR(laid.front().ref_dx, 0.0f, 1e-2f);
        LW_CHECK_NEAR(laid.front().ref_dy, 315.0f * M::kLargeTentScale, 1e-2f);
        LW_CHECK_NEAR(laid.front().footprint_m, 4.24f, 1e-4f);
    }
}

// --- D350: the beds of the own tents ---

LW_TEST(Fase12F_Beds_ArtAndMarker)
{
    LW_CHECK(M::BedArtOf(M::ShelterGrade::Improvisada, M::TentModel::Proprio) == M::BedArt::Vanilla);
    LW_CHECK(M::BedArtOf(M::ShelterGrade::Basica, M::TentModel::Proprio) == M::BedArt::Compact);
    LW_CHECK(M::BedArtOf(M::ShelterGrade::Avancada, M::TentModel::Proprio) == M::BedArt::Normal);
    LW_CHECK(M::BedArtOf(M::ShelterGrade::Especial, M::TentModel::Proprio) == M::BedArt::Compact);
    for (const auto grade : { M::ShelterGrade::Improvisada, M::ShelterGrade::Basica, M::ShelterGrade::Avancada, M::ShelterGrade::Especial }) {
        LW_CHECK(M::BedArtOf(grade, M::TentModel::Atual) == M::BedArt::Vanilla);
        LW_CHECK_NEAR(M::BedSpotLiftUnits(grade, M::TentModel::Atual), 0.0f, 1e-6f);
    }
    LW_CHECK_NEAR(M::BedSpotLiftUnits(M::ShelterGrade::Improvisada, M::TentModel::Proprio), 5.1f, 1e-4f);
    LW_CHECK_NEAR(M::BedMarkerOffsetOf(M::BedArt::Vanilla).forward, 0.0f, 1e-6f);
    LW_CHECK(M::BedMarkerOffsetOf(M::BedArt::Normal).forward > M::BedMarkerOffsetOf(M::BedArt::Compact).forward);
    // The count of beds of the line, the player first, each at a spot of the layout.
    LW_CHECK_EQ(M::BedSpotsOf(M::ShelterGrade::Avancada, M::TentModel::Proprio).size(), std::size_t{ 2 });
    LW_CHECK_EQ(M::BedSpotsOf(M::ShelterGrade::Especial, M::TentModel::Proprio).size(), std::size_t{ 4 });
    // The marker ahead along the head of the bed: a bed turned pi/2 has it at +X.
    const auto marker = M::AheadOf(200.0f, 85.0f, 1.57079633f, 55.0f);
    LW_CHECK_NEAR(marker.x, 255.0f, 1e-2f);
    LW_CHECK_NEAR(marker.y, 85.0f, 1e-2f);
}

LW_TEST(TentSizes_NewKitsAndStandingCamps)
{
    for (const auto material : { M::ShelterMaterial::Forrada, M::ShelterMaterial::Encerada }) {
        const auto medium = M::ShelterGrade::Avancada;
        const auto large = M::ShelterGrade::Especial;
        LW_CHECK_NEAR(M::OwnTentGeometryOf(medium, material)->raio_metros, 2.95f, 0.001f);
        LW_CHECK_NEAR(M::OwnTentGeometryOf(medium, material, true)->raio_metros, 4.14f, 0.001f);
        LW_CHECK_NEAR(M::OwnTentGeometryOf(large, material)->raio_metros, 4.24f, 0.001f);
        LW_CHECK_NEAR(M::OwnTentGeometryOf(large, material, true)->raio_metros, 6.22f, 0.001f);
        LW_CHECK(M::BedArtOf(large, M::TentModel::Proprio) == M::BedArt::Compact);
        LW_CHECK(M::BedArtOf(large, M::TentModel::Proprio, true) == M::BedArt::Normal);
    }
}
