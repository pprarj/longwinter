// test_fase10g_c.cpp
// Longwinter - Fase 10G etapa C: the camp the player can obtain and use.
//
// The pure half of the etapa: the kit used from the inventory chooses the
// tent or station (D172), the bedroll sits inside the mounted tent (D173),
// giving up takes no kit, the pitched tent's menu (D174) and the
// once-per-save lesson (D175). The engine half - the equip and activate
// events, the box, the bedroll reference - is the runtime's, and the game
// checks it (T143-T148).

#include "TestFramework.h"

#include "Mapper/CampPlan.h"

#include <cmath>

using namespace Longwinter::Mapper;

namespace
{
    // Local ids of the generated catalog (lw_plugin.py order).
    constexpr std::uint32_t kKitBasicaEncerada = 0x830;
    constexpr std::uint32_t kKitBasicaForrada = 0x831;
    constexpr std::uint32_t kKitEspecialEncerada = 0x834;
    constexpr std::uint32_t kKitAvancadaForrada = 0x833; // Fase 12 F
    constexpr std::uint32_t kKitAlchemyPerm = 0x840;
    constexpr std::uint32_t kKitAlchemyDisp = 0x841;
    constexpr std::uint32_t kKitCookingPerm = 0x842;

    MountRequest Carrying(std::initializer_list<std::uint32_t> kits)
    {
        MountRequest request;
        for (const auto kit : kits) {
            request.kits.push_back({ kit, 0, 1 });
        }
        return request;
    }

    const MapperParams kParams{};
}

LW_TEST(fase10g_c_chosen_tent_beats_the_grade_ladder)
{
    // The player carries an Expedition and a Simple tent, and uses the Simple:
    // the Simple is pitched, though the ladder would take the Expedition.
    auto request = Carrying({ kKitEspecialEncerada, kKitBasicaForrada });
    request.chosen_kit = kKitBasicaForrada;
    const auto plan = PlanMount(request, kParams);
    LW_CHECK(plan.refusal == MountRefusal::None);
    LW_CHECK(plan.tent.has_value());
    LW_CHECK_EQ(plan.tent->entry->kit_local, kKitBasicaForrada);
    LW_CHECK(plan.chosen_used);
    LW_CHECK(plan.material_scores.empty());

    // Control: the power (no chosen kit) climbs the ladder as before.
    request.chosen_kit = 0;
    const auto power = PlanMount(request, kParams);
    LW_CHECK_EQ(power.tent->entry->kit_local, kKitEspecialEncerada);
    LW_CHECK(!power.chosen_used);
}

LW_TEST(fase10g_c_chosen_station_beats_permanent_first)
{
    // D240 (Fase 12 A): a station kit used goes up alone, by a pitched tent.
    auto request = Carrying({ kKitAlchemyPerm, kKitAlchemyDisp, kKitCookingPerm });
    request.firewood = { { 0, 6 } }; // D196: the pot only goes over a campfire (D223: 6)
    request.camp_nearby = true;
    request.chosen_kit = kKitAlchemyDisp;
    const auto plan = PlanMount(request, kParams);
    LW_CHECK(plan.chosen_used);
    LW_CHECK_EQ(plan.stations.size(), std::size_t{ 1 });
    if (plan.stations.empty()) {
        return;
    }
    LW_CHECK_EQ(plan.stations[0].entry->kit_local, kKitAlchemyDisp);

    // Control: the power, with a tent, the single-use one first too (D188;
    // the permanent one went first until the 11-14 run).
    auto camp = Carrying({ kKitAlchemyPerm, kKitAlchemyDisp, kKitCookingPerm, kKitEspecialEncerada });
    camp.firewood = { { 0, 6 } };
    const auto power = PlanMount(camp, kParams);
    LW_CHECK_EQ(power.stations.size(), std::size_t{ 2 });
    if (power.stations.size() < 2) {
        return;
    }
    LW_CHECK_EQ(power.stations[0].entry->kit_local, kKitAlchemyDisp);
    LW_CHECK_EQ(power.stations[1].entry->kit_local, kKitCookingPerm);
    // The permanent one chosen, the single-use one carried: it is spent.
    request.chosen_kit = kKitAlchemyPerm;
    const auto spent = PlanMount(request, kParams);
    LW_CHECK_EQ(spent.stations.size(), std::size_t{ 1 });
    if (spent.stations.empty()) {
        return;
    }
    LW_CHECK_EQ(spent.stations[0].entry->kit_local, kKitAlchemyDisp);
}

LW_TEST(fase10g_c_chosen_kit_not_carried_is_ignored)
{
    // Dropped between the click and the closed menu: the plan is the power's.
    auto request = Carrying({ kKitBasicaEncerada });
    request.chosen_kit = kKitEspecialEncerada;
    const auto plan = PlanMount(request, kParams);
    LW_CHECK(!plan.chosen_used);
    LW_CHECK_EQ(plan.tent->entry->kit_local, kKitBasicaEncerada);

    // Not a camp kit at all: also ignored.
    request.chosen_kit = 0x123;
    LW_CHECK(!PlanMount(request, kParams).chosen_used);
}

LW_TEST(fase10g_c_kit_use_waits_for_the_menu)
{
    LW_CHECK(DecideKitUse(kKitBasicaEncerada, true, true) == KitUseAction::Wait);
    LW_CHECK(DecideKitUse(kKitBasicaEncerada, false, true) == KitUseAction::Blueprint);
    LW_CHECK(DecideKitUse(kKitBasicaEncerada, false, false) == KitUseAction::MountNow);
    LW_CHECK(DecideKitUse(kKitAlchemyDisp, false, true) == KitUseAction::Blueprint);
    // Not ours: nothing, paused or not.
    LW_CHECK(DecideKitUse(0, false, true) == KitUseAction::Ignore);
    LW_CHECK(DecideKitUse(0x06F993, true, true) == KitUseAction::Ignore);
    LW_CHECK(std::string(ToString(KitUseAction::Wait)) == "wait");
}

LW_TEST(fase10g_c_install_takes_the_chosen_kit_once_and_giving_up_takes_none)
{
    // Fase 12 F (D351): the medium tent - the small one takes no alchemy table.
    auto request = Carrying({ kKitAvancadaForrada, kKitAlchemyPerm });
    request.kits.push_back({ kKitAvancadaForrada, 1, 2 }); // a follower carries two more
    request.chosen_kit = kKitAvancadaForrada;
    const auto plan = PlanMount(request, kParams);
    const auto taken = KitsTakenOnInstall(plan);
    LW_CHECK_EQ(taken.size(), std::size_t{ 2 });
    if (taken.size() < 2) {
        return;
    }
    LW_CHECK_EQ(taken[0].kit_local, kKitAvancadaForrada);
    LW_CHECK_EQ(taken[0].holder, 0); // the player's, not the follower's
    LW_CHECK_EQ(taken[0].count, 1);
    LW_CHECK_EQ(taken[1].kit_local, kKitAlchemyPerm);

    // Giving up is the plan that is never installed: the take is what an
    // install WOULD take, and the runtime calls it only on install. A refused
    // plan takes nothing either.
    MountRequest indoors = request;
    indoors.interior = true;
    LW_CHECK(KitsTakenOnInstall(PlanMount(indoors, kParams)).empty());
    LW_CHECK(KitsTakenOnInstall(MountPlan{}).empty());
}

LW_TEST(fase10g_c_bed_inside_the_tent)
{
    // The Nordic layout (D198); Fase 12 F (D352) made the own one the default.
    MapperParams kParams;
    kParams.modelo_tenda = 0;
    auto request = Carrying({ kKitEspecialEncerada });
    const auto plan = PlanMount(request, kParams);
    const SiteAnchor anchor{ 1000.0f, -2000.0f, 0.5f };
    const auto bed = LayoutBed(anchor, plan, kParams);
    LW_CHECK(bed.has_value());
    LW_CHECK(bed->role == LaidRole::Bed);
    LW_CHECK_NEAR(bed->angle_z, 0.5f, 1e-6f);

    // Inside the footprint (D198 moved it to the measured spot): the
    // Especial's bed lies on the side away from its entrance.
    const Shelter tent{ plan.tent->entry->grade, plan.tent->entry->material };
    const float radius_units = TentRadiusMeters(tent, kParams) * kUnitsPerMeter;
    const float from_center = std::hypot(bed->x - anchor.x, bed->y - anchor.y);
    LW_CHECK(radius_units > 0.0f);
    LW_CHECK(from_center < radius_units * 0.5f);
    const float entrance = EntranceHeading(anchor.heading, plan);
    const float toward_door = (bed->x - anchor.x) * std::sin(entrance) + (bed->y - anchor.y) * std::cos(entrance);
    LW_CHECK(toward_door < 0.0f);

    // It is not one of the surveyed pieces: the site check is unchanged.
    for (const auto& piece : LayoutCamp(anchor, plan, kParams)) {
        LW_CHECK(piece.role != LaidRole::Bed);
    }
    LW_CHECK(std::string(ToString(LaidRole::Bed)) == "bed");
}

LW_TEST(fase10g_c_no_tent_no_bed)
{
    // D240 (Fase 12 A): a field station alone no longer makes a camp.
    const auto plan = PlanMount(Carrying({ kKitAlchemyPerm }), kParams);
    LW_CHECK(plan.refusal == MountRefusal::NothingToMount);
    LW_CHECK(plan.stations_without_tent);
    LW_CHECK(!plan.tent.has_value());
    LW_CHECK(!LayoutBed(SiteAnchor{}, plan, kParams).has_value());
}

LW_TEST(fase10g_c_tent_menu_buttons)
{
    // Fase 12 C (D248): Sleep left the tent's menu for the player's
    // bedroll's, which keeps the D174 order - sleep, pack up, leave.
    LW_CHECK(CampMenuChoiceFromButton(CampMenu::Bed, 0) == TentChoice::Sleep);
    LW_CHECK(CampMenuChoiceFromButton(CampMenu::Bed, 1) == TentChoice::Strike);
    LW_CHECK(CampMenuChoiceFromButton(CampMenu::Bed, 2) == TentChoice::Leave);
    // A box closed by Escape, or any stray index, leaves.
    LW_CHECK(CampMenuChoiceFromButton(CampMenu::Bed, -1) == TentChoice::Leave);
    LW_CHECK(CampMenuChoiceFromButton(CampMenu::Bed, 9) == TentChoice::Leave);
    LW_CHECK(std::string(ToString(TentChoice::Strike)) == "strike");
}

LW_TEST(fase10g_c_lesson_once_per_save)
{
    LW_CHECK(ShouldTeachCamp(false, true));
    LW_CHECK(!ShouldTeachCamp(true, true));
    LW_CHECK(!ShouldTeachCamp(false, false));
}
