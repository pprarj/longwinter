// test_fase12_d.cpp
// Longwinter - Fase 12 etapa D (acampamento depois da rodada 8).
//
// The pot that comes back off the fire (D273), the camp menu only on the
// player's bedroll and the companions' bedrolls refused to the player
// (D274), the tent weights by size (D269), the armorer's workbench (D270),
// the stations inside and outside the tent on the measured spots (D272) and
// the lantern inside the permanent tents (D271).

#include "TestFramework.h"

#include "Mapper/Camp.h"
#include "Mapper/CampPlan.h"
#include "Mapper/Campfire.h"
#include "Mapper/MapperParams.h"

#include <cmath>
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

    const M::CampCatalogEntry* StationOf(M::StationKind station, bool permanent)
    {
        for (const auto& entry : M::CampCatalog()) {
            if (entry.kind == M::CampPieceKind::Station && entry.station == station && entry.permanent == permanent) {
                return &entry;
            }
        }
        return nullptr;
    }

    const M::LaidPiece* StationLaid(const std::vector<M::LaidPiece>& laid, const M::MountPlan& plan, M::StationKind station)
    {
        for (const auto& piece : laid) {
            if (piece.role == M::LaidRole::Station && plan.stations[static_cast<std::size_t>(piece.index)].entry->station == station) {
                return &piece;
            }
        }
        return nullptr;
    }

    constexpr float kQuarter = 1.57079633f;
}

// --- Item 1: the pot back off the fire (D273) ---

LW_TEST(Fase12D_FireMenu_TakePotIsTheThirdButtonOnlyWithAPot)
{
    LW_CHECK(M::CampfireChoiceFromButton(true, 2, true) == M::CampfireChoice::TakePot);
    LW_CHECK(M::CampfireChoiceFromButton(false, 2, true) == M::CampfireChoice::TakePot);
    LW_CHECK(M::CampfireChoiceFromButton(true, 3, true) == M::CampfireChoice::Leave);
    LW_CHECK(M::CampfireChoiceFromButton(true, 0, true) == M::CampfireChoice::Douse);
    LW_CHECK(M::CampfireChoiceFromButton(false, 0, true) == M::CampfireChoice::Light);
    LW_CHECK(M::CampfireChoiceFromButton(true, 1, true) == M::CampfireChoice::TakeApart);
    LW_CHECK(M::CampfireChoiceFromButton(true, 2, false) == M::CampfireChoice::Leave);
    LW_CHECK(M::CampfireChoiceFromButton(true, 2) == M::CampfireChoice::Leave);
    LW_CHECK_EQ(std::string(M::ToString(M::CampfireChoice::TakePot)), std::string("take_pot"));
}

LW_TEST(Fase12D_PotBack_PermanentComesBackSingleUseIsSpent)
{
    const M::MapperParams params;
    const auto* perm = StationOf(M::StationKind::Cooking, true);
    const auto* disp = StationOf(M::StationKind::Cooking, false);
    const auto* tanning = StationOf(M::StationKind::Tanning, true);
    const auto* tent = TentOf(M::ShelterGrade::Basica, M::ShelterMaterial::Encerada);
    LW_CHECK(perm && disp && tanning && tent);
    const std::vector<M::PlacedPiece> near_fire = {
        { perm->placed_local, 0.0f }, { disp->placed_local, 10.0f }, { tanning->placed_local, 0.0f }, { tent->placed_local, 0.0f },
        { perm->placed_local, 4.0f * M::kUnitsPerMeter } // another pot, four meters off: not by this fire (D301)
    };
    const auto plan = M::PlanPotBack(near_fire, params);
    LW_CHECK_EQ(plan.back_to_player.size(), std::size_t{ 1 });
    LW_CHECK_EQ(plan.removed.size(), std::size_t{ 1 });
    LW_CHECK_EQ(plan.back_to_player.front().index, std::size_t{ 0 });
    LW_CHECK_EQ(plan.removed.front().index, std::size_t{ 1 });
    LW_CHECK(!plan.Empty());
    LW_CHECK(M::PlanPotBack({ { tanning->placed_local, 0.0f } }, params).Empty());
}

LW_TEST(Fase12D_PotBack_ReachIsTheIniValue)
{
    M::MapperParams params;
    LW_CHECK_NEAR(params.fogueira_panela_recolher_metros, 1.0f, 1e-6f);
    const auto* perm = StationOf(M::StationKind::Cooking, true);
    // D301: the reach is the pot distance from the fire plus this value.
    LW_CHECK_NEAR(params.fogueira_panela_recuo_metros, 1.7f, 1e-6f);
    const std::vector<M::PlacedPiece> near = { { perm->placed_local, 3.2f * M::kUnitsPerMeter } };
    LW_CHECK(M::PlanPotBack(near, params).Empty());
    params.fogueira_panela_recolher_metros = 2.0f;
    LW_CHECK_EQ(M::PlanPotBack(near, params).back_to_player.size(), std::size_t{ 1 });
}

// --- Item 7: the menu only on the player's bedroll (D274) ---

LW_TEST(Fase12D_Activation_OnlyThePlayersBedrollHasTheMenu)
{
    using A = M::CampActivation;
    using P = M::ActivatedPiece;
    LW_CHECK(M::DecideCampActivation(P::PlayerBed, true, false) == A::BedMenu);
    LW_CHECK(M::DecideCampActivation(P::PlayerBed, true, true) == A::Engine); // Sleep's own pass
    LW_CHECK(M::DecideCampActivation(P::Tent, true, false) == A::TentNotice);
    LW_CHECK(M::DecideCampActivation(P::Other, true, false) == A::Engine);
    LW_CHECK_EQ(std::string(M::ToString(A::TentNotice)), std::string("tent_notice"));
}

LW_TEST(Fase12D_Activation_CompanionBedrollRefusedToThePlayerFreeToFollowers)
{
    using A = M::CampActivation;
    using P = M::ActivatedPiece;
    LW_CHECK(M::DecideCampActivation(P::CompanionBed, true, false) == A::RefuseBed);
    LW_CHECK(M::DecideCampActivation(P::CompanionBed, true, true) == A::RefuseBed);
    LW_CHECK(M::DecideCampActivation(P::CompanionBed, false, false) == A::Engine);
    LW_CHECK(M::DecideCampActivation(P::PlayerBed, false, false) == A::Engine);
    LW_CHECK(M::DecideCampActivation(P::Tent, false, false) == A::Engine);
}

// --- Item 3: weight by size (D269) ---

LW_TEST(Fase12D_Weight_LargeIs45To50AndTheRestFollowTheCanvasArea)
{
    const auto* large_hide = TentOf(M::ShelterGrade::Especial, M::ShelterMaterial::Forrada);
    const auto* large_wax = TentOf(M::ShelterGrade::Especial, M::ShelterMaterial::Encerada);
    LW_CHECK(large_hide && large_wax);
    LW_CHECK_NEAR(large_hide->weight, 50.0f, 1e-4f);
    LW_CHECK_NEAR(large_wax->weight, 45.0f, 1e-4f);
    for (const auto material : { M::ShelterMaterial::Encerada, M::ShelterMaterial::Forrada }) {
        const float large = TentOf(M::ShelterGrade::Especial, material)->weight;
        for (const auto grade : { M::ShelterGrade::Basica, M::ShelterGrade::Avancada }) {
            const auto* tent = TentOf(grade, material);
            const float area = tent->scale * tent->scale / (1.5f * 1.5f);
            LW_CHECK(std::abs(tent->weight - large * area) <= 1.0f); // rounded to a whole number
        }
        LW_CHECK(TentOf(M::ShelterGrade::Basica, material)->weight < TentOf(M::ShelterGrade::Avancada, material)->weight);
    }
    for (const auto grade : { M::ShelterGrade::Basica, M::ShelterGrade::Avancada, M::ShelterGrade::Especial }) {
        LW_CHECK(TentOf(grade, M::ShelterMaterial::Forrada)->weight > TentOf(grade, M::ShelterMaterial::Encerada)->weight);
    }
    const auto* single = TentOf(M::ShelterGrade::Improvisada, M::ShelterMaterial::Simples);
    LW_CHECK(single && !single->permanent);
    LW_CHECK(single->weight < TentOf(M::ShelterGrade::Basica, M::ShelterMaterial::Encerada)->weight / 2.0f);
}

// --- Item 5: the armorer's workbench (D270) ---

LW_TEST(Fase12D_Workbench_InTheCatalogBothWaysAndOutside)
{
    const auto* perm = StationOf(M::StationKind::Workbench, true);
    const auto* disp = StationOf(M::StationKind::Workbench, false);
    LW_CHECK(perm && disp);
    LW_CHECK(perm->weight > disp->weight);
    LW_CHECK(M::FindCampKit(perm->kit_local) == perm);
    LW_CHECK(M::FindCampPlaced(disp->placed_local) == disp);
    LW_CHECK_EQ(std::string(M::ToString(M::StationKind::Workbench)), std::string("Workbench"));
    for (const auto grade : { M::ShelterGrade::Improvisada, M::ShelterGrade::Basica, M::ShelterGrade::Especial }) {
        LW_CHECK(M::StationSideOf(M::StationKind::Workbench, grade) == M::StationSide::Outside);
        LW_CHECK(M::StationSideOf(M::StationKind::Tanning, grade) == M::StationSide::Outside);
        LW_CHECK(M::StationSideOf(M::StationKind::Grindstone, grade) == M::StationSide::Outside);
        LW_CHECK(M::StationSideOf(M::StationKind::Cooking, grade) == M::StationSide::Fire);
    }
}

LW_TEST(Fase12D_Workbench_MountedWithTheTent)
{
    const M::MapperParams params;
    M::MountRequest request;
    const auto* tent = TentOf(M::ShelterGrade::Avancada, M::ShelterMaterial::Encerada);
    const auto* bench = StationOf(M::StationKind::Workbench, true);
    request.kits = { { tent->kit_local, 0, 1 }, { bench->kit_local, 0, 1 } };
    const auto plan = M::PlanMount(request, params);
    LW_CHECK(plan.refusal == M::MountRefusal::None);
    LW_CHECK_EQ(plan.stations.size(), std::size_t{ 1 });
    LW_CHECK(plan.stations.front().entry == bench);
}

// --- Item 4: inside and outside, on the measured spots (D272) ---

LW_TEST(Fase12D_Layout_AlchemyInsideTheOthersOutsideFacingOut)
{
    const M::MapperParams params;
    M::MountPlan plan;
    plan.tent = M::MountTake{ TentOf(M::ShelterGrade::Especial, M::ShelterMaterial::Forrada), 0 };
    for (const auto station : { M::StationKind::Alchemy, M::StationKind::Tanning, M::StationKind::Grindstone, M::StationKind::Workbench }) {
        plan.stations.push_back(M::MountTake{ StationOf(station, true), 0 });
    }
    const M::SiteAnchor anchor{ 1000.0f, 2000.0f, 0.0f };
    const auto laid = M::LayoutCamp(anchor, plan, params);
    const auto* table = StationLaid(laid, plan, M::StationKind::Alchemy);
    LW_CHECK(table != nullptr);
    LW_CHECK_NEAR(table->x, 1000.0f - 140.0f, 1e-3f); // D302
    LW_CHECK_NEAR(table->y, 2000.0f + 110.0f, 1e-3f);
    LW_CHECK_NEAR(table->angle_z, 3.0f * kQuarter, 1e-5f);
    // All three stations are on the same side, past the front of the canvas.
    const float lateral = 4.6f * M::kUnitsPerMeter;
    const M::Shelter shelter{ M::ShelterGrade::Especial, M::ShelterMaterial::Forrada };
    int outside = 0;
    for (const auto station : { M::StationKind::Tanning, M::StationKind::Grindstone, M::StationKind::Workbench }) {
        const auto* piece = StationLaid(laid, plan, station);
        LW_CHECK(piece != nullptr);
        const float dx = piece->x - anchor.x;
        LW_CHECK_NEAR(dx, lateral, 1e-2f);
        LW_CHECK_NEAR(piece->angle_z, kQuarter, 1e-5f);
        LW_CHECK(piece->y - anchor.y > M::TentFrontMeters(shelter, params) * M::kUnitsPerMeter);
        M::MountPlan single;
        single.station_tent = M::NearbyTent{ anchor.x, anchor.y, anchor.heading, shelter.grade, shelter.model, shelter.material };
        single.stations.push_back({ StationOf(station, true), 1 });
        const auto alone = M::LayoutCamp({ anchor.x - 100.0f, anchor.y + 300.0f, kQuarter }, single, params);
        LW_CHECK_EQ(alone.size(), 1u);
        LW_CHECK_NEAR(alone.front().x, piece->x, 1e-3f);
        LW_CHECK_NEAR(alone.front().y, piece->y, 1e-3f);
        ++outside;
    }
    LW_CHECK_EQ(outside, 3);
}

LW_TEST(Fase12D_Layout_TheSpotsTurnWithTheTent)
{
    const M::MapperParams params;
    M::MountPlan plan;
    plan.tent = M::MountTake{ TentOf(M::ShelterGrade::Basica, M::ShelterMaterial::Encerada), 0 };
    plan.stations.push_back(M::MountTake{ StationOf(M::StationKind::Alchemy, false), 0 });
    const M::SiteAnchor anchor{ 0.0f, 0.0f, kQuarter }; // the tent faces +X
    const auto laid = M::LayoutCamp(anchor, plan, params);
    const auto* table = StationLaid(laid, plan, M::StationKind::Alchemy);
    LW_CHECK(table != nullptr);
    // D302: (-100, -10) in the tent frame turned a quarter: x = -10, y = 100.
    LW_CHECK_NEAR(table->x, -10.0f, 1e-3f);
    LW_CHECK_NEAR(table->y, 100.0f, 1e-3f);
    LW_CHECK_NEAR(table->angle_z, 3.0f * kQuarter, 1e-5f);
}

LW_TEST(Fase12D_Layout_MakeshiftTentKeepsTheTableOutside)
{
    LW_CHECK(!M::InsideStationSpot(M::ShelterGrade::Improvisada));
    LW_CHECK(M::StationSideOf(M::StationKind::Alchemy, M::ShelterGrade::Improvisada) == M::StationSide::Outside);
    for (const auto grade : { M::ShelterGrade::Basica, M::ShelterGrade::Avancada, M::ShelterGrade::Especial }) {
        LW_CHECK(M::StationSideOf(M::StationKind::Alchemy, grade) == M::StationSide::Inside);
    }
}

LW_TEST(Fase12D_Layout_TableUsedAloneGoesInsideTheTentNearby)
{
    const M::MapperParams params;
    M::MountRequest request;
    const auto* table = StationOf(M::StationKind::Alchemy, true);
    request.kits = { { table->kit_local, 0, 1 } };
    request.chosen_kit = table->kit_local;
    request.camp_nearby = true;
    request.tent_nearby = M::NearbyTent{ 500.0f, 600.0f, 0.0f, M::ShelterGrade::Avancada };
    const auto plan = M::PlanMount(request, params);
    LW_CHECK(plan.refusal == M::MountRefusal::None);
    LW_CHECK(plan.station_tent.has_value());
    const auto laid = M::LayoutCamp(M::SiteAnchor{ 0.0f, 0.0f, 0.0f }, plan, params);
    LW_CHECK_EQ(laid.size(), std::size_t{ 1 });
    LW_CHECK(laid.front().fixed);
    LW_CHECK_NEAR(laid.front().x, 500.0f - 200.0f, 1e-3f);
    LW_CHECK_NEAR(laid.front().y, 600.0f + 10.0f, 1e-3f); // D302
}

LW_TEST(Fase12D_Layout_SmallTentBedMovedForTheTable)
{
    const auto spots = M::BedSpotsOf(M::ShelterGrade::Basica);
    LW_CHECK_EQ(spots.size(), std::size_t{ 1 });
    LW_CHECK_NEAR(spots.front().x, 70.0f, 1e-4f);
    LW_CHECK_NEAR(spots.front().y, -30.0f, 1e-4f);
    // The table (x -180..-60 at its spot) and the bedroll (x 11..133) apart.
    const auto table = M::InsideStationSpot(M::ShelterGrade::Basica);
    LW_CHECK(table && table->x + 60.0f < spots.front().x - 59.0f);
}

LW_TEST(Fase12D_Layout_SideIsTheIniValueOrTheRadius)
{
    M::MapperParams params;
    const M::Shelter large{ M::ShelterGrade::Especial, M::ShelterMaterial::Forrada };
    LW_CHECK_NEAR(M::TentSideMeters(large, params), 6.3f, 1e-5f);
    params.abrigo_especial.lado_metros = 0.0f;
    LW_CHECK_NEAR(M::TentSideMeters(large, params), M::TentRadiusMeters(large, params), 1e-5f);
    LW_CHECK_NEAR(M::TentSideMeters(M::Shelter{}, params), 0.0f, 1e-6f);
}

// --- Item 6: the lantern inside (D271) ---

LW_TEST(Fase12D_Lantern_InsideEveryPermanentTentOnly)
{
    M::MapperParams params;
    const M::SiteAnchor anchor{ 10.0f, 20.0f, 0.0f };
    for (const auto grade : { M::ShelterGrade::Basica, M::ShelterGrade::Avancada, M::ShelterGrade::Especial }) {
        M::MountPlan plan;
        plan.tent = M::MountTake{ TentOf(grade, M::ShelterMaterial::Encerada), 0 };
        const auto lantern = M::LayoutLantern(anchor, plan, params);
        LW_CHECK(lantern.has_value());
        LW_CHECK(lantern->role == M::LaidRole::Lantern);
        const auto spot = M::LanternSpotOf(grade);
        LW_CHECK_NEAR(lantern->x, anchor.x + spot->x, 1e-3f);
        LW_CHECK_NEAR(lantern->y, anchor.y + spot->y, 1e-3f);
    }
    M::MountPlan single;
    single.tent = M::MountTake{ TentOf(M::ShelterGrade::Improvisada, M::ShelterMaterial::Simples), 0 };
    LW_CHECK(!M::LayoutLantern(anchor, single, params));
    LW_CHECK(!M::LayoutLantern(anchor, M::MountPlan{}, params));
    M::MountPlan large;
    large.tent = M::MountTake{ TentOf(M::ShelterGrade::Especial, M::ShelterMaterial::Forrada), 0 };
    params.luz_na_tenda = false;
    LW_CHECK(!M::LayoutLantern(anchor, large, params));
    LW_CHECK_EQ(std::string(M::ToString(M::LaidRole::Lantern)), std::string("lantern"));
}

LW_TEST(Fase12D_Lantern_NeverInTheBlueprintLayout)
{
    const M::MapperParams params;
    M::MountPlan plan;
    plan.tent = M::MountTake{ TentOf(M::ShelterGrade::Avancada, M::ShelterMaterial::Forrada), 0 };
    for (const auto& piece : M::LayoutCamp(M::SiteAnchor{}, plan, params)) {
        LW_CHECK(piece.role != M::LaidRole::Lantern);
    }
}