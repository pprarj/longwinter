// test_fase12_b.cpp
// Longwinter - Fase 12 etapa B (roda de montagem).
//
// The wheel's list (the player, a follower near, a follower far, the same
// kit on two people), the greyed slices and their reasons - each one a
// refusal of PlanMount, not a rule of the wheel - who the choice takes from,
// and the slice under the mouse.

#include "TestFramework.h"

#include "Apply/ConsequenceParams.h"
#include "Apply/Visual.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Camp.h"
#include "Mapper/CampPlan.h"
#include "Mapper/CampWheel.h"
#include "Mapper/Ini.h"
#include "Mapper/SettingsCatalog.h"

#include <string>

namespace
{
    namespace M = Longwinter::Mapper;

    constexpr std::uint32_t kKitBasicaEncerada = 0x830;
    constexpr std::uint32_t kKitAvancadaForrada = 0x833;
    constexpr std::uint32_t kKitCookingDisp = 0x843;
    constexpr std::uint32_t kKitTanningDisp = 0x845;
    constexpr std::uint32_t kKitCampfire = 0x8C1;

    const M::WheelSlice* SliceOf(const std::vector<M::WheelSlice>& slices, std::uint32_t kit)
    {
        for (const auto& s : slices) {
            if (s.kit_local == kit) {
                return &s;
            }
        }
        return nullptr;
    }

    M::NearbyFire FireNear()
    {
        M::NearbyFire f;
        f.distance_units = 100.0f;
        return f;
    }
}

LW_TEST(Fase12B_Wheel_OneSlicePerCarriedKit_InCatalogOrder)
{
    M::MapperParams p;
    M::MountRequest g;
    g.kits = { { kKitCampfire, 0, 1 }, { kKitBasicaEncerada, 0, 1 } };
    g.firewood = { { 0, 6 } };
    const auto slices = M::BuildWheel(g, p);
    // Conserto rodada 10 A: the tent whole, the tent alone (D328) and the
    // campfire from firewood (D327). Conserto rodada 10 C (D348): the fire
    // kit has no slice of its own any more; the firewood one is "Campfire".
    LW_CHECK_EQ(slices.size(), std::size_t{ 3 });
    LW_CHECK_EQ(slices[0].kit_local, kKitBasicaEncerada); // the catalog's order, not the pack's
    LW_CHECK(slices[1].option == M::MountOption::TentOnly);
    LW_CHECK(slices[2].option == M::MountOption::FirewoodFire);
    LW_CHECK(slices[0].Available());
    LW_CHECK(slices[2].Available());
    LW_CHECK(!slices[0].no_fire);
    LW_CHECK(M::WheelReason(slices[0]).empty());
}

LW_TEST(Fase12B_Wheel_NothingCarried_NoSlice)
{
    M::MapperParams p;
    M::MountRequest g;
    g.firewood = { { 0, 20 } };
    // Conserto rodada 10 A (D327): firewood alone offers the campfire.
    LW_CHECK_EQ(M::BuildWheel(g, p).size(), std::size_t{ 1 });
    // A holding of zero is not a kit.
    g.kits = { { kKitBasicaEncerada, 0, 0 } };
    LW_CHECK_EQ(M::BuildWheel(g, p).size(), std::size_t{ 1 });
    g.firewood.clear();
    LW_CHECK(M::BuildWheel(g, p).empty());
}

LW_TEST(Fase12B_Wheel_SameKitOnTwo_OneSliceWithTheCount)
{
    M::MapperParams p;
    M::MountRequest g;
    g.kits = { { kKitBasicaEncerada, 0, 1 }, { kKitBasicaEncerada, 1, 2 } };
    const auto slices = M::BuildWheel(g, p);
    LW_CHECK_EQ(slices.size(), std::size_t{ 2 }); // and the tent alone (D328)
    LW_CHECK_EQ(slices[0].count, 3);
    LW_CHECK_EQ(slices[0].holders, 2);
    LW_CHECK(slices[0].player_has);
}

LW_TEST(Fase12B_Wheel_FollowerNear_SliceAndTakenFromTheFollower)
{
    M::MapperParams p;
    M::MountRequest g;
    g.kits = { { kKitAvancadaForrada, 1, 1 } };
    const auto slices = M::BuildWheel(g, p);
    LW_CHECK_EQ(slices.size(), std::size_t{ 2 }); // and the tent alone (D328)
    LW_CHECK(!slices[0].player_has);
    LW_CHECK(slices[0].Available());
    const auto plan = M::PlanMount(M::WheelRequest(g, kKitAvancadaForrada), p);
    LW_CHECK(plan.tent.has_value());
    LW_CHECK_EQ(plan.tent->holder, 1);
    const auto taken = M::KitsTakenOnInstall(plan);
    LW_CHECK_EQ(taken.size(), std::size_t{ 1 });
    LW_CHECK_EQ(taken[0].holder, 1);
}

LW_TEST(Fase12B_Wheel_PlayerFirst_ThenTheFollower)
{
    M::MapperParams p;
    M::MountRequest g;
    g.kits = { { kKitBasicaEncerada, 1, 1 }, { kKitBasicaEncerada, 0, 1 } };
    const auto plan = M::PlanMount(M::WheelRequest(g, kKitBasicaEncerada), p);
    LW_CHECK(plan.tent.has_value());
    LW_CHECK_EQ(plan.tent->holder, 0);
    // The fire kit's firewood: the player's first, then the follower's.
    M::MountRequest f;
    f.kits = { { kKitCampfire, 1, 1 } };
    f.firewood = { { 0, 1 }, { 1, 5 } };
    const auto fire = M::PlanMount(M::WheelRequest(f, kKitCampfire), p);
    LW_CHECK(fire.refusal == M::MountRefusal::None);
    LW_CHECK(fire.campfire_kit.has_value());
    LW_CHECK_EQ(fire.campfire_kit->holder, 1);
    LW_CHECK_EQ(fire.firewood_takes.size(), std::size_t{ 2 });
    LW_CHECK_EQ(fire.firewood_takes[0].holder, 0);
    LW_CHECK_EQ(fire.firewood_takes[0].count, 1);
    LW_CHECK_EQ(fire.firewood_takes[1].holder, 1);
    LW_CHECK_EQ(fire.firewood_takes[1].count, 1);
}

LW_TEST(Fase12B_Wheel_FollowerFar_IsNotInTheGroup)
{
    // The wheel reads the mount's group (D172 radius): a recruit within
    // grupo_raio_metros, never one farther, never a stranger near.
    M::MapperParams p;
    M::GroupMember near_follower{ false, true, (p.grupo_raio_metros - 1.0f) * M::kUnitsPerMeter };
    M::GroupMember far_follower{ false, true, (p.grupo_raio_metros + 1.0f) * M::kUnitsPerMeter };
    M::GroupMember stranger{ false, false, 1.0f * M::kUnitsPerMeter };
    LW_CHECK(M::CountsForGroupSweep(near_follower, p));
    LW_CHECK(!M::CountsForGroupSweep(far_follower, p));
    LW_CHECK(!M::CountsForGroupSweep(stranger, p));
}

LW_TEST(Fase12B_Wheel_FireKit_GreyedShortOfFirewood)
{
    M::MapperParams p;
    M::MountRequest g;
    g.kits = { { kKitCampfire, 0, 1 } };
    g.firewood = { { 0, 1 } };
    auto slices = M::BuildWheel(g, p);
    // Conserto rodada 10 C (D348): the kit makes no slice, and the Campfire
    // shows only from the build cost (2) up.
    LW_CHECK(slices.empty());
    // Firewood on a follower near counts.
    g.firewood = { { 0, 1 }, { 1, 1 } };
    slices = M::BuildWheel(g, p);
    LW_CHECK_EQ(slices.size(), std::size_t{ 1 });
    LW_CHECK(slices[0].option == M::MountOption::FirewoodFire);
    LW_CHECK(slices[0].Available());
    LW_CHECK_EQ(slices[0].holders, 2);
    // Campfires turned off.
    p.fogueira_lenha = 0.0f;
    slices = M::BuildWheel(g, p);
    LW_CHECK(slices.empty());
}

LW_TEST(Fase12B_Wheel_Pot_GreyedWithoutAFireNear)
{
    M::MapperParams p;
    M::MountRequest g;
    g.kits = { { kKitCookingDisp, 0, 1 } };
    auto slices = M::BuildWheel(g, p);
    LW_CHECK(slices[0].block == M::WheelBlock::NeedsFire);
    LW_CHECK_EQ(M::WheelReason(slices[0]), std::string("Needs a campfire nearby"));
    g.fire_nearby = FireNear();
    slices = M::BuildWheel(g, p);
    LW_CHECK(slices[0].Available());
}

LW_TEST(Fase12B_Wheel_Station_GreyedWithoutATent)
{
    M::MapperParams p;
    M::MountRequest g;
    g.kits = { { kKitTanningDisp, 0, 1 } };
    auto slices = M::BuildWheel(g, p);
    LW_CHECK(slices[0].block == M::WheelBlock::NeedsTent);
    LW_CHECK_EQ(M::WheelReason(slices[0]), std::string("Needs a pitched tent nearby"));
    g.camp_nearby = true;
    slices = M::BuildWheel(g, p);
    LW_CHECK(slices[0].Available());
}

LW_TEST(Fase12B_Wheel_Tent_GreyedWhenCampedOrIndoors)
{
    M::MapperParams p;
    M::MountRequest g;
    g.kits = { { kKitBasicaEncerada, 0, 1 }, { kKitCampfire, 0, 1 } };
    g.firewood = { { 0, 6 } };
    g.camp_nearby = true;
    auto slices = M::BuildWheel(g, p);
    LW_CHECK(SliceOf(slices, kKitBasicaEncerada)->block == M::WheelBlock::AlreadyCamped);
    // A fire alone is no camp (D239): the campfire beside a tent still goes
    // (D348: the firewood slice, the last one).
    LW_CHECK(slices.back().option == M::MountOption::FirewoodFire);
    LW_CHECK(slices.back().Available());
    g.camp_nearby = false;
    g.interior = true;
    slices = M::BuildWheel(g, p);
    LW_CHECK(SliceOf(slices, kKitBasicaEncerada)->block == M::WheelBlock::Interior);
    LW_CHECK(slices.back().option == M::MountOption::FirewoodFire);
    LW_CHECK(slices.back().block == M::WheelBlock::Interior);
    LW_CHECK_EQ(M::WheelReason(slices.back()), std::string("Not indoors"));
}

LW_TEST(Fase12B_Wheel_Tent_ShortOfFirewood_StillChosen_SaysNoFire)
{
    M::MapperParams p;
    M::MountRequest g;
    g.kits = { { kKitBasicaEncerada, 0, 1 } };
    g.firewood = { { 0, 3 } };
    const auto slices = M::BuildWheel(g, p);
    LW_CHECK(slices[0].Available());
    LW_CHECK(slices[0].no_fire);
    LW_CHECK_EQ(M::WheelReason(slices[0]), std::string("No fire: needs 6 firewood"));
}

LW_TEST(Fase12B_Wheel_SliceUnderTheMouse)
{
    // Four slices: the top is 0, then clockwise (y down on screen).
    LW_CHECK_EQ(M::WheelSliceAt(0.0f, -100.0f, 4, 40.0f, 200.0f), 0);
    LW_CHECK_EQ(M::WheelSliceAt(100.0f, 0.0f, 4, 40.0f, 200.0f), 1);
    LW_CHECK_EQ(M::WheelSliceAt(0.0f, 100.0f, 4, 40.0f, 200.0f), 2);
    LW_CHECK_EQ(M::WheelSliceAt(-100.0f, 0.0f, 4, 40.0f, 200.0f), 3);
    // Just left of the top is still slice 0 (it is centered there).
    LW_CHECK_EQ(M::WheelSliceAt(-10.0f, -100.0f, 4, 40.0f, 200.0f), 0);
    // The hub and past the rim are no slice.
    LW_CHECK_EQ(M::WheelSliceAt(5.0f, 5.0f, 4, 40.0f, 200.0f), -1);
    LW_CHECK_EQ(M::WheelSliceAt(0.0f, -300.0f, 4, 40.0f, 200.0f), -1);
    LW_CHECK_EQ(M::WheelSliceAt(0.0f, 100.0f, 1, 40.0f, 200.0f), 0);
    LW_CHECK_EQ(M::WheelSliceAt(0.0f, 100.0f, 0, 40.0f, 200.0f), -1);
    LW_CHECK_NEAR(M::WheelSliceAngle(1, 4), 1.5707963f, 1e-5f);
}

// Item 6 (D243): the wheel's keys read from the ini and listed in the
// catalog, with the catalog's default the template's text.
LW_TEST(Fase12B_Wheel_IniKeysAndCatalog)
{
    const auto ini = M::Ini::Parse("[Acampamento]\nbRoda = 0\niTeclaRoda = 34\nfRodaRaio = 300\n");
    M::MapperParams mapper;
    Longwinter::Engine::Thermal::ThermalParams thermal;
    Longwinter::Apply::ConsequenceParams consequences;
    M::DebugFlags debug;
    Longwinter::Apply::VisualParams visual;
    M::ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK(!mapper.roda_ligada);
    LW_CHECK_EQ(mapper.roda_tecla, 34);
    LW_CHECK_NEAR(mapper.roda_raio_px, 300.0f, 1e-6f);

    const M::MapperParams defaults;
    LW_CHECK(defaults.roda_ligada);
    LW_CHECK_EQ(defaults.roda_tecla, 37);
    LW_CHECK_NEAR(defaults.roda_raio_px, 230.0f, 1e-6f);
    const auto* on = M::FindSetting("Acampamento", "bRoda");
    const auto* key = M::FindSetting("Acampamento", "iTeclaRoda");
    const auto* radius = M::FindSetting("Acampamento", "fRodaRaio");
    LW_CHECK(on != nullptr && on->def == "1");
    LW_CHECK(key != nullptr && key->def == "37");
    LW_CHECK(radius != nullptr && radius->def == "230");
}
