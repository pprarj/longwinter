// test_conserto_r10a.cpp
// Longwinter - conserto da rodada 10, etapa A: camp, wheel and merchant
// (D326-D333).
//
// The wheel with no kit (D326); the campfire from firewood alone (D327); the
// tent alone, and no second fire beside one of ours (D328); the player first,
// then the followers, and the line that names them (D329); the blueprint
// door toward the player (D330); the conjured shelter ahead (D331).

#include "TestFramework.h"

#include "Mapper/Camp.h"
#include "Mapper/CampPlan.h"
#include "Mapper/CampWheel.h"
#include "Mapper/MapperParams.h"

#include <cmath>
#include <string>
#include <vector>

namespace
{
    namespace M = Longwinter::Mapper;

    const M::CampCatalogEntry* TentKit(M::ShelterGrade grade)
    {
        for (const auto& entry : M::CampCatalog()) {
            if (entry.kind == M::CampPieceKind::Tent && entry.grade == grade && entry.material == M::ShelterMaterial::Encerada) {
                return &entry;
            }
        }
        return nullptr;
    }

    const M::CampCatalogEntry* CookingKit()
    {
        for (const auto& entry : M::CampCatalog()) {
            if (entry.kind == M::CampPieceKind::Station && entry.station == M::StationKind::Cooking && entry.permanent) {
                return &entry;
            }
        }
        return nullptr;
    }

    int Taken(const M::MountPlan& plan)
    {
        int n = 0;
        for (const auto& take : plan.firewood_takes) {
            n += take.count;
        }
        return n;
    }

    float Dist(float ax, float ay, float bx, float by)
    {
        return std::hypot(ax - bx, ay - by);
    }

    const M::LaidPiece* RoleOf(const std::vector<M::LaidPiece>& laid, M::LaidRole role)
    {
        for (const auto& piece : laid) {
            if (piece.role == role) {
                return &piece;
            }
        }
        return nullptr;
    }
}

// --- D326: the wheel with no kit ---

LW_TEST(ConsertoR10A_Wheel_NoKitNoFirewoodHasNoSlice)
{
    const M::MapperParams params;
    const M::MountRequest group;
    LW_CHECK(M::BuildWheel(group, params).empty()); // the runtime opens the powers ring anyway
}

LW_TEST(ConsertoR10A_Wheel_NoKitWithFirewoodOffersTheFire)
{
    const M::MapperParams params;
    M::MountRequest group;
    group.firewood.push_back({ 0, 14 }); // the round: 14 firewood, no kit
    const auto slices = M::BuildWheel(group, params);
    LW_CHECK_EQ(slices.size(), std::size_t{ 1 });
    LW_CHECK(slices[0].option == M::MountOption::FirewoodFire);
    LW_CHECK(slices[0].entry == nullptr);
    LW_CHECK(slices[0].Available());
    LW_CHECK_EQ(slices[0].count, 14);
}

// --- D327: the campfire from firewood alone ---

LW_TEST(ConsertoR10A_FirewoodFire_BuildsUnlitForTheBuildCost)
{
    const M::MapperParams params;
    LW_CHECK_NEAR(params.fogueira_lenha, 2.0f, 1e-6f);
    M::MountRequest request;
    request.option = M::MountOption::FirewoodFire;
    request.firewood.push_back({ 0, 2 });
    const auto plan = M::PlanMount(request, params);
    LW_CHECK(plan.refusal == M::MountRefusal::None);
    LW_CHECK(plan.campfire);
    LW_CHECK(!plan.campfire_lit);
    LW_CHECK(plan.firewood_fire);
    LW_CHECK(!plan.campfire_kit.has_value());
    LW_CHECK(!plan.tent.has_value());
    LW_CHECK_EQ(Taken(plan), 2);
}

LW_TEST(ConsertoR10A_FirewoodFire_ShortIsGreyedWithTheCount)
{
    const M::MapperParams params;
    M::MountRequest group;
    group.firewood.push_back({ 0, 1 });
    const auto slices = M::BuildWheel(group, params);
    // Conserto rodada 10 C (D348): short of the build cost the Campfire does
    // not show at all (it was greyed with the count before).
    LW_CHECK(slices.empty());
}

LW_TEST(ConsertoR10A_FirewoodFire_OffWhenFiresAreOff)
{
    M::MapperParams params;
    params.fogueira_lenha = 0.0f;
    M::MountRequest group;
    group.firewood.push_back({ 0, 14 });
    LW_CHECK(M::BuildWheel(group, params).empty());
}

// --- D328: the tent alone, and no second fire ---

LW_TEST(ConsertoR10A_TentOnly_NoFireNoStation)
{
    const M::MapperParams params;
    const auto* tent = TentKit(M::ShelterGrade::Basica);
    const auto* pot = CookingKit();
    LW_CHECK(tent != nullptr);
    LW_CHECK(pot != nullptr);
    M::MountRequest request;
    request.kits.push_back({ tent->kit_local, 0, 1 });
    request.kits.push_back({ pot->kit_local, 0, 1 });
    request.firewood.push_back({ 0, 14 });
    request.chosen_kit = tent->kit_local;
    request.option = M::MountOption::TentOnly;
    const auto plan = M::PlanMount(request, params);
    LW_CHECK(plan.refusal == M::MountRefusal::None);
    LW_CHECK(plan.tent.has_value());
    LW_CHECK(plan.tent_only);
    LW_CHECK(!plan.campfire);
    LW_CHECK(plan.stations.empty());
    LW_CHECK_EQ(Taken(plan), 0);
    LW_CHECK_EQ(M::MountMessage(plan), std::string("You pitch the tent."));
}

LW_TEST(ConsertoR10A_TentOnly_SliceBesideTheWholeKit)
{
    const M::MapperParams params;
    const auto* tent = TentKit(M::ShelterGrade::Basica);
    M::MountRequest group;
    group.kits.push_back({ tent->kit_local, 0, 1 });
    const auto slices = M::BuildWheel(group, params);
    int full = 0;
    int alone = 0;
    for (const auto& slice : slices) {
        if (slice.kit_local == tent->kit_local) {
            full += slice.option == M::MountOption::Full ? 1 : 0;
            alone += slice.option == M::MountOption::TentOnly ? 1 : 0;
        }
    }
    LW_CHECK_EQ(full, 1);
    LW_CHECK_EQ(alone, 1);
}

LW_TEST(ConsertoR10A_FireNear_WholeCampBuildsNoSecondFire)
{
    const M::MapperParams params;
    const auto* tent = TentKit(M::ShelterGrade::Basica);
    M::MountRequest request;
    request.kits.push_back({ tent->kit_local, 0, 1 });
    request.firewood.push_back({ 0, 14 }); // spare firewood
    request.fire_existing = M::NearbyFire{ 100.0f, 0.0f, 0.0f, 100.0f };
    const auto plan = M::PlanMount(request, params);
    LW_CHECK(plan.refusal == M::MountRefusal::None);
    LW_CHECK(plan.tent.has_value());
    LW_CHECK(!plan.campfire);
    LW_CHECK(plan.fire_kept);
    LW_CHECK_EQ(Taken(plan), 0);
    LW_CHECK(!plan.firewood_short);
}

LW_TEST(ConsertoR10A_FireNear_PotGoesOnTheKeptFire)
{
    const M::MapperParams params;
    const auto* tent = TentKit(M::ShelterGrade::Basica);
    const auto* pot = CookingKit();
    M::MountRequest request;
    request.kits.push_back({ tent->kit_local, 0, 1 });
    request.kits.push_back({ pot->kit_local, 0, 1 });
    request.fire_existing = M::NearbyFire{ 300.0f, 0.0f, 0.0f, 300.0f };
    const auto plan = M::PlanMount(request, params);
    LW_CHECK(plan.pot_fire.has_value());
    LW_CHECK_NEAR(plan.pot_fire->x, 300.0f, 1e-3f);
    LW_CHECK_EQ(plan.stations.size(), std::size_t{ 1 });
}

LW_TEST(ConsertoR10A_NearestFire_PicksTheClosest)
{
    std::vector<M::NearbyFire> fires{ { 1.0f, 0.0f, 0.0f, 500.0f }, { 2.0f, 0.0f, 0.0f, 200.0f } };
    const auto best = M::NearestFire(fires);
    LW_CHECK(best.has_value());
    LW_CHECK_NEAR(best->x, 2.0f, 1e-6f);
    LW_CHECK(!M::NearestFire({}).has_value());
}

// --- D329: the player first, then the followers ---

LW_TEST(ConsertoR10A_Group_PlayerFirstThenFollowers)
{
    const M::MapperParams params;
    M::MountRequest request;
    request.option = M::MountOption::FirewoodFire;
    request.firewood.push_back({ 1, 5 });
    request.firewood.push_back({ 0, 1 });
    const auto plan = M::PlanMount(request, params);
    LW_CHECK(plan.refusal == M::MountRefusal::None);
    int from_player = 0;
    int from_follower = 0;
    for (const auto& take : plan.firewood_takes) {
        (take.holder == 0 ? from_player : from_follower) += take.count;
    }
    LW_CHECK_EQ(from_player, 1);
    LW_CHECK_EQ(from_follower, 1);
    const auto followers = M::FollowerHoldersOf(plan);
    LW_CHECK_EQ(followers.size(), std::size_t{ 1 });
    LW_CHECK_EQ(followers[0], 1);
}

LW_TEST(ConsertoR10A_Group_KitHeldByBothComesFromThePlayer)
{
    const M::MapperParams params;
    const auto* tent = TentKit(M::ShelterGrade::Basica);
    M::MountRequest request;
    request.kits.push_back({ tent->kit_local, 2, 1 });
    request.kits.push_back({ tent->kit_local, 0, 1 });
    request.chosen_kit = tent->kit_local;
    request.option = M::MountOption::TentOnly;
    const auto plan = M::PlanMount(request, params);
    LW_CHECK(plan.tent.has_value());
    LW_CHECK_EQ(plan.tent->holder, 0);
    LW_CHECK(M::FollowerHoldersOf(plan).empty());
}

LW_TEST(ConsertoR10A_Group_LineNamesThePacks)
{
    const std::string q(1, static_cast<char>(39));
    LW_CHECK_EQ(M::FollowerTakesLine({}), std::string());
    LW_CHECK_EQ(M::FollowerTakesLine({ "Lydia" }), " From Lydia" + q + "s pack.");
    LW_CHECK_EQ(M::FollowerTakesLine({ "A", "B" }), std::string(" From the packs of A and B."));
    LW_CHECK_EQ(M::FollowerTakesLine({ "A", "", "C" }), std::string(" From the packs of A, a follower and C."));
}

// --- D330: the blueprint door toward the player ---

LW_TEST(ConsertoR10A_Blueprint_DoorFacesThePlayer)
{
    const M::MapperParams params;
    for (const auto grade : { M::ShelterGrade::Improvisada, M::ShelterGrade::Basica, M::ShelterGrade::Avancada, M::ShelterGrade::Especial }) {
        const auto* tent = TentKit(grade);
        if (!tent) {
            continue;
        }
        M::MountRequest request;
        request.kits.push_back({ tent->kit_local, 0, 1 });
        request.kits.push_back({ CookingKit()->kit_local, 0, 1 });
        request.firewood.push_back({ 0, 14 });
        request.chosen_kit = tent->kit_local;
        const auto plan = M::PlanMount(request, params);
        LW_CHECK(plan.campfire);
        const float heading = 0.7f;
        const auto anchor = M::BlueprintAnchor(0.0f, 0.0f, heading, 0.0f, plan, params);
        // still ahead of the player
        LW_CHECK(std::sin(heading) * anchor.x + std::cos(heading) * anchor.y > 0.0f);
        const auto laid = M::LayoutCamp(anchor, plan, params);
        const auto* t = RoleOf(laid, M::LaidRole::Tent);
        const auto* f = RoleOf(laid, M::LaidRole::Campfire);
        LW_CHECK(t != nullptr);
        LW_CHECK(f != nullptr);
        LW_CHECK(t->has_door);
        const float center = Dist(t->x, t->y, 0.0f, 0.0f);
        LW_CHECK(Dist(t->door_x, t->door_y, 0.0f, 0.0f) < center);
        LW_CHECK(Dist(f->x, f->y, 0.0f, 0.0f) < center);
        // the fire and the pot clear the player by the blueprint distance
        const float clear = params.blueprint_distancia_metros * M::kUnitsPerMeter;
        LW_CHECK(Dist(f->x, f->y, 0.0f, 0.0f) >= clear);
        for (const auto& piece : laid) {
            if (piece.role == M::LaidRole::Station) {
                LW_CHECK(Dist(piece.x, piece.y, 0.0f, 0.0f) >= clear);
            }
        }
    }
}

LW_TEST(ConsertoR10A_Blueprint_LoneFireKeepsTheHeading)
{
    const M::MapperParams params;
    M::MountRequest request;
    request.option = M::MountOption::FirewoodFire;
    request.firewood.push_back({ 0, 2 });
    const auto plan = M::PlanMount(request, params);
    const auto anchor = M::BlueprintAnchor(0.0f, 0.0f, 1.0f, 0.0f, plan, params);
    LW_CHECK_NEAR(anchor.heading, 1.0f, 1e-6f);
    LW_CHECK_EQ(M::MountPromptFor(plan).button, std::string("Build campfire"));
}

// --- D331: the conjured shelter ahead of the caster ---

LW_TEST(ConsertoR10A_Conjure_AheadAtTheParamDistance)
{
    M::MapperParams params;
    LW_CHECK_NEAR(params.magia_conjurado_distancia_metros, 1.0f, 1e-6f);
    const M::Shelter tent{ M::ShelterGrade::Basica, M::ShelterMaterial::Encerada };
    const auto anchor = M::ConjureAnchor(10.0f, 20.0f, 0.0f, tent, params);
    const float expect = (M::TentRadiusMeters(tent, params) + 1.0f) * M::kUnitsPerMeter;
    LW_CHECK_NEAR(anchor.x, 10.0f, 1e-3f);
    LW_CHECK_NEAR(anchor.y, 20.0f + expect, 1e-2f);
    const auto piece = M::ConjureTentPiece(anchor, tent, params);
    LW_CHECK(piece.has_door);
    LW_CHECK(piece.door_y < anchor.y); // the door toward the caster
    LW_CHECK(piece.door_y > 20.0f);    // and the caster outside the canvas
    params.magia_conjurado_distancia_metros = 3.0f;
    const auto far = M::ConjureAnchor(10.0f, 20.0f, 0.0f, tent, params);
    LW_CHECK_NEAR(far.y - anchor.y, 2.0f * M::kUnitsPerMeter, 1e-2f);
}

LW_TEST(ConsertoR10A_Conjure_WithFireClearsTheFireToo)
{
    // D331: the greater shelter lays a fire before the door; the caster
    // stands outside the fire's footprint as well as the canvas.
    M::MapperParams params;
    const M::Shelter tent{ M::ShelterGrade::Basica, M::ShelterMaterial::Encerada };
    const auto plain = M::ConjureAnchor(0.0f, 0.0f, 0.0f, tent, params);
    const auto fire = M::ConjureAnchor(0.0f, 0.0f, 0.0f, tent, params, true);
    const float need = M::TentFrontMeters(tent, params) + params.acampamento_fogueira_folga_metros
        + params.blueprint_pegada_fogueira_metros + params.magia_conjurado_distancia_metros;
    LW_CHECK(fire.y >= plain.y - 1e-3f);
    LW_CHECK(fire.y + 1e-2f >= need * M::kUnitsPerMeter);
    LW_CHECK_NEAR(fire.heading, plain.heading, 1e-6f);
}
