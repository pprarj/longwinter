// test_conserto_rodada3.cpp
// Longwinter - conserto da rodada 2026-11-16 (10C, D195-D201), 0.2.35.
//
// Pack up spends the single-use station (D195); the cooking pot only goes
// over the campfire (D196); the mount says what a campfire needs (D197);
// the bedroll lies at the spot measured in each tent (D198);
// the fall's black takes over before the fade runs out (D199); a ledger the
// load lost is written back as saved (D201).

#include "TestFramework.h"

#include "Apply/ActorAxes.h"
#include "Apply/ConsequenceParams.h"
#include "Apply/Faint.h"
#include "Apply/ModifierLedger.h"
#include "Mapper/Camp.h"
#include "Mapper/CampPlan.h"

#include <cmath>
#include <string>
#include <vector>

using namespace Longwinter;
using namespace Longwinter::Mapper;

namespace
{
    // Local ids of the generated catalog, in lw_plugin.py order.
    constexpr std::uint32_t kKitBasicaEncerada = 0x830;
    constexpr std::uint32_t kKitAvancadaEncerada = 0x832; // Fase 12 F (D351): room for two stations
    constexpr std::uint32_t kKitAlchemyDisp = 0x841;
    constexpr std::uint32_t kKitCookingPerm = 0x842;
    constexpr std::uint32_t kKitCookingDisp = 0x843;
    constexpr std::uint32_t kKitTanningPerm = 0x844;
    constexpr std::uint32_t kTentBasicaEncerada = 0x810;
    constexpr std::uint32_t kStationAlchemyDisp = 0x821;
    constexpr std::uint32_t kStationCookingDisp = 0x823;
    constexpr std::uint32_t kStationGrindstonePerm = 0x826;

    bool Contains(const std::string& text, const char* part)
    {
        return text.find(part) != std::string::npos;
    }

    bool HasStation(const MountPlan& plan, StationKind station)
    {
        for (const auto& take : plan.stations) {
            if (take.entry && take.entry->station == station) {
                return true;
            }
        }
        return false;
    }
}

// --- Item 1 (D195): Pack up spends the single-use piece ---

LW_TEST(Rodada3_Strike_SingleUseIsRemovedNotReturned)
{
    const MapperParams params;
    const std::vector<PlacedPiece> placed = {
        { kTentBasicaEncerada, 100.0f },
        { kStationAlchemyDisp, 200.0f },
        { kStationCookingDisp, 220.0f },
        { kStationGrindstonePerm, 240.0f },
    };
    const StrikePlan plan = PlanStrike(placed, params);
    LW_CHECK_EQ(plan.back_to_player.size(), std::size_t{ 2 }); // the tent and the permanent
    LW_CHECK_EQ(plan.removed.size(), std::size_t{ 2 });        // the two single-use
    LW_CHECK_EQ(plan.removed[0].index, std::size_t{ 1 });
    LW_CHECK_EQ(plan.removed[1].index, std::size_t{ 2 });
    for (const auto& item : plan.removed) {
        LW_CHECK(!item.entry->permanent);
    }
    LW_CHECK(!plan.Empty());
}

// Only single-use pieces near: pack up still clears them (before D195 it
// refused - "no camp of yours" - and left them on the ground).
LW_TEST(Rodada3_Strike_OnlySingleUse_IsNotEmpty)
{
    const MapperParams params;
    const std::vector<PlacedPiece> placed = {
        { kStationAlchemyDisp, 200.0f },
        { kStationCookingDisp, 220.0f },
    };
    const StrikePlan plan = PlanStrike(placed, params);
    LW_CHECK(plan.back_to_player.empty());
    LW_CHECK_EQ(plan.removed.size(), std::size_t{ 2 });
    LW_CHECK(!plan.Empty());
    LW_CHECK(PlanStrike({}, params).Empty());
}

// --- Item 2 (D196): the pot only over the fire ---

LW_TEST(Rodada3_Mount_CookingWithoutFire_StaysInTheInventory)
{
    const MapperParams params;
    MountRequest request;
    request.kits = { { kKitAvancadaEncerada, 0, 1 }, { kKitCookingDisp, 0, 1 }, { kKitAlchemyDisp, 0, 1 } };
    const MountPlan plan = PlanMount(request, params);
    LW_CHECK(plan.refusal == MountRefusal::None);
    LW_CHECK(!plan.campfire);
    LW_CHECK(plan.cooking_without_fire);
    LW_CHECK(!HasStation(plan, StationKind::Cooking));
    LW_CHECK(HasStation(plan, StationKind::Alchemy));
    // Nothing takes the cooking kit.
    for (const auto& take : KitsTakenOnInstall(plan)) {
        LW_CHECK(take.kit_local != kKitCookingDisp);
    }
}

LW_TEST(Rodada3_Mount_CookingOverTheFire)
{
    const MapperParams params;
    MountRequest request;
    request.kits = { { kKitAvancadaEncerada, 0, 1 }, { kKitCookingPerm, 0, 1 }, { kKitTanningPerm, 0, 1 } };
    request.firewood = { { 0, 6 } }; // D223: 2 to build + 4 to light
    const MountPlan plan = PlanMount(request, params);
    LW_CHECK(plan.campfire);
    LW_CHECK(!plan.cooking_without_fire);
    LW_CHECK(!plan.firewood_short);
    LW_CHECK(HasStation(plan, StationKind::Cooking));

    const SiteAnchor anchor{ 1000.0f, -2000.0f, 0.7f };
    const auto laid = LayoutCamp(anchor, plan, params);
    const LaidPiece* fire = nullptr;
    const LaidPiece* pot = nullptr;
    const LaidPiece* tanning = nullptr;
    for (const auto& piece : laid) {
        if (piece.role == LaidRole::Campfire) {
            fire = &piece;
        } else if (piece.role == LaidRole::Station) {
            const auto* entry = plan.stations[static_cast<std::size_t>(piece.index)].entry;
            (entry->station == StationKind::Cooking ? pot : tanning) = &piece;
        }
    }
    LW_CHECK(fire && pot && tanning);
    if (fire && pot && tanning) {
        // The pot by the fire (D301): out along its angle, facing it.
        const Placement by = PotOverFire(Placement{ fire->x, fire->y, fire->angle_z });
        LW_CHECK_NEAR(pot->x, by.dx, 1e-3f);
        LW_CHECK_NEAR(pot->y, by.dy, 1e-3f);
        LW_CHECK_NEAR(pot->angle_z, by.angle_z, 1e-6f);
        // The other station takes the first side slot, as if the pot were not there.
        const Shelter tent{ plan.tent->entry->grade, plan.tent->entry->material, plan.tent_model }; // D352
        const Placement slot0 = PlaceStation(EntranceHeading(anchor.heading, plan), 0, tent, params);
        LW_CHECK_NEAR(tanning->x, anchor.x + slot0.dx, 1e-3f);
        LW_CHECK_NEAR(tanning->y, anchor.y + slot0.dy, 1e-3f);
        // And the pot is not on a side slot.
        LW_CHECK(std::hypot(pot->x - tanning->x, pot->y - tanning->y) > 1.0f);
    }
}

// The cooking kit used from the inventory with no firewood: the kit is not
// spent, and the plan says it was not used.
LW_TEST(Rodada3_Mount_ChosenCookingKitWithoutFire_IsNotUsed)
{
    const MapperParams params;
    MountRequest request;
    request.kits = { { kKitBasicaEncerada, 0, 1 }, { kKitCookingDisp, 0, 1 } };
    request.chosen_kit = kKitCookingDisp;
    const MountPlan plan = PlanMount(request, params);
    // D241 (Fase 12 A): the cooking kit used with no fire nearby refuses -
    // nothing goes up, nothing is spent (the tent kit is used on its own).
    LW_CHECK(plan.refusal == MountRefusal::NeedsFire);
    LW_CHECK(!plan.chosen_used);
    LW_CHECK(plan.cooking_without_fire);
    LW_CHECK(KitsTakenOnInstall(plan).empty());
}

// --- Item 3 (D197): the mount says what a campfire needs ---

LW_TEST(Rodada3_MountMessage_SaysTheFirewood)
{
    const MapperParams params; // D223: fogueira_lenha 2 + fogueira_lenha_acender 4
    MountRequest request;
    request.kits = { { kKitBasicaEncerada, 0, 1 }, { kKitCookingDisp, 0, 1 } };
    request.firewood = { { 0, 5 } }; // one short
    const MountPlan plan = PlanMount(request, params);
    LW_CHECK(plan.firewood_short);
    LW_CHECK_EQ(plan.firewood_needed, 6);
    const std::string text = MountMessage(plan);
    LW_CHECK(Contains(text, "You make camp."));
    LW_CHECK(Contains(text, "No campfire: it needs 6 pieces of firewood."));
    LW_CHECK(Contains(text, "The cooking pot waits for a campfire."));

    request.firewood = { { 0, 6 } }; // D223: 2 to build + 4 to light
    const std::string full = MountMessage(PlanMount(request, params));
    LW_CHECK_EQ(full, std::string("You make camp."));
}

LW_TEST(Rodada3_MountMessage_NothingButThePot)
{
    const MapperParams params;
    MountRequest request;
    request.kits = { { kKitCookingDisp, 0, 1 } };
    const MountPlan plan = PlanMount(request, params);
    LW_CHECK(plan.refusal == MountRefusal::NothingToMount);
    LW_CHECK(Contains(MountMessage(plan), "a campfire needs 6 pieces of firewood"));

    MountRequest empty;
    const MountPlan none = PlanMount(empty, params);
    LW_CHECK(none.refusal == MountRefusal::NothingToMount);
    LW_CHECK(Contains(MountMessage(none), "A campfire needs 6 pieces of firewood."));
}

// --- Item 4 (D198): the bedroll at the measured spot of each tent ---

LW_TEST(Rodada3_Bed_MeasuredSpotPerTent)
{
    const MapperParams params;
    const float h = 0.7f;
    // Fase 12 C (D247): the first bag of each tent is the player's, at the
    // spot measured on the Nordic canvas (Dev/Sondas/tendas-c), all laid
    // along the tent. Basica (scale 1.0): (70, -30) since Fase 12 D (D272),
    // moved right for the alchemy table.
    Placement p = PlaceBed(h, Shelter{ ShelterGrade::Basica, ShelterMaterial{} }, params);
    LW_CHECK_NEAR(p.dx, 70.0f * std::cos(h) - 30.0f * std::sin(h), 1e-3f);
    LW_CHECK_NEAR(p.dy, -70.0f * std::sin(h) - 30.0f * std::cos(h), 1e-3f);
    LW_CHECK_NEAR(p.angle_z, h, 1e-6f);
    // Avancada (scale 1.3): (-70, -40).
    p = PlaceBed(h, Shelter{ ShelterGrade::Avancada, ShelterMaterial{} }, params);
    LW_CHECK_NEAR(p.dx, -70.0f * std::cos(h) - 40.0f * std::sin(h), 1e-3f);
    LW_CHECK_NEAR(p.dy, 70.0f * std::sin(h) - 40.0f * std::cos(h), 1e-3f);
    LW_CHECK_NEAR(p.angle_z, h, 1e-6f);
    // Especial (scale 1.5): (-65, -50).
    p = PlaceBed(h, Shelter{ ShelterGrade::Especial, ShelterMaterial{} }, params);
    LW_CHECK_NEAR(p.dx, -65.0f * std::cos(h) - 50.0f * std::sin(h), 1e-3f);
    LW_CHECK_NEAR(p.dy, 65.0f * std::sin(h) - 50.0f * std::cos(h), 1e-3f);
    LW_CHECK_NEAR(p.angle_z, h, 1e-6f);
    // Heading 0: the frame is the tent's own.
    p = PlaceBed(0.0f, Shelter{ ShelterGrade::Especial, ShelterMaterial{} }, params);
    LW_CHECK_NEAR(p.dx, -65.0f, 1e-3f);
    LW_CHECK_NEAR(p.dy, -50.0f, 1e-3f);
}

// --- Item 5 (D199): the black before the fade runs out ---

LW_TEST(Rodada3_FaintTimes_BlackStartsBeforeTheFallEnds)
{
    Apply::ConsequenceParams params;
    params.resgate_queda_segundos = 3.0f;
    const Apply::FaintTimes t = Apply::FaintTimesOf(params);
    LW_CHECK_NEAR(t.black_start, 2.75f, 1e-6f);
    LW_CHECK(t.black_start < t.fall);
    params.resgate_queda_segundos = 0.0f;
    LW_CHECK_EQ(Apply::FaintTimesOf(params).black_start, 0.0f);
}

// --- Item 7a (D201): the speed ledger the load lost ---

// The case of the rodada log (063924 L465): saved -15, read 0 on an axis the
// load drops. The load writes -15 back; the next tick, same stage, adds nothing.
LW_TEST(Rodada3_Ledger_SpeedLostOnLoad_IsWrittenBack)
{
    using namespace Longwinter::Apply;
    const float saved = -15.0f;
    float engine = 0.0f; // the load dropped ours
    const RestoreBranch branch = ClassifyRestore(saved, engine, AxisPersistence(Axis::Speed));
    LW_CHECK(branch == RestoreBranch::NotPersisted);
    ModifierLedger ledger;
    ledger.Adopt(RestoredTotal(branch, saved));
    engine += ReappliedOnRestore(branch, saved);
    LW_CHECK_EQ(engine, saved);
    LW_CHECK_EQ(ledger.Applied(), saved);
    const float delta = ledger.Step(-15.0f);
    LW_CHECK_EQ(delta, 0.0f);
    LW_CHECK_EQ(engine + delta, -15.0f);
}

// Magicka and stamina (unmeasured axes) take the same path when the reading
// is 0: written back, not doubled on the next tick.
LW_TEST(Rodada3_Ledger_MagickaUnmeasured_IsWrittenBack)
{
    using namespace Longwinter::Apply;
    const float saved = -19.3212f;
    const RestoreBranch branch = ClassifyRestore(saved, 0.0f, AxisPersistence(Axis::Magicka));
    LW_CHECK(branch == RestoreBranch::NotPersisted);
    LW_CHECK_EQ(ReappliedOnRestore(branch, saved), saved);
    // Persisted: nothing written back (it would double).
    LW_CHECK_EQ(ReappliedOnRestore(ClassifyRestore(saved, saved, ModifierPersistence::Unmeasured), saved), 0.0f);
}
