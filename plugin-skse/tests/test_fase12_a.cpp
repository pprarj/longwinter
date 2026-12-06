// test_fase12_a.cpp
// Longwinter - Fase 12 etapa A (fogueira propria), 0.2.42.
//
// The fire of its own (D238-D241): the clock that burns it for 8 game hours
// and takes it away after 3 game days unlit, the 2 + 4 firewood, the menu,
// the tracked slots, and the refusals of the pot (no fire) and of the field
// stations (no pitched tent).

#include "TestFramework.h"

#include "Apply/ConsequenceParams.h"
#include "Apply/Visual.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/CampPlan.h"
#include "Mapper/Campfire.h"
#include "Mapper/Ini.h"
#include "Mapper/Rest.h"
#include "Mapper/SettingsCatalog.h"

#include <cmath>
#include <limits>
#include <string>

using namespace Longwinter::Engine::Thermal;

namespace
{
    namespace A = Longwinter::Apply;
    namespace M = Longwinter::Mapper;

    constexpr std::uint32_t kKitBasicaEncerada = 0x830;
    constexpr std::uint32_t kKitAvancadaEncerada = 0x832; // Fase 12 F (D351): room for two stations
    constexpr std::uint32_t kKitCookingDisp = 0x843;
    constexpr std::uint32_t kKitTanningDisp = 0x845;
    constexpr std::uint32_t kKitCampfire = 0x8C1;
    constexpr std::uint32_t kCampfireUnlit = 0x8C2;

    int Taken(const std::vector<M::FirewoodHolding>& takes)
    {
        int total = 0;
        for (const auto& t : takes) {
            total += t.count;
        }
        return total;
    }

    bool Carries(const std::vector<M::KitHolding>& kits, std::uint32_t kit)
    {
        for (const auto& k : kits) {
            if (k.kit_local == kit) {
                return true;
            }
        }
        return false;
    }

    M::NearbyFire FireAt(float x, float y, float distance_m)
    {
        M::NearbyFire f;
        f.x = x;
        f.y = y;
        f.angle_z = 0.5f;
        f.distance_units = distance_m * M::kUnitsPerMeter;
        return f;
    }
}

// --- The clock (D239) --------------------------------------------------------

LW_TEST(Fase12A_Defaults)
{
    const M::MapperParams p;
    LW_CHECK_EQ(M::CampfireBuildFirewood(p), 2);
    LW_CHECK_EQ(M::CampfireLightFirewood(p), 4);
    LW_CHECK_EQ(M::CampfireFirewood(p), 6); // the camp still builds and lights at once (D223)
    LW_CHECK_NEAR(p.fogueira_queima_horas, 8.0f, 1e-6f);
    LW_CHECK_NEAR(p.fogueira_some_dias, 3.0f, 1e-6f);
    LW_CHECK_NEAR(p.fogueira_panela_raio_metros, 3.0f, 1e-6f);
}

LW_TEST(Fase12A_LitFireBurnsEightHours)
{
    const M::MapperParams p;
    const M::CampfireState lit{ true, 10.0f };
    const auto before = M::StepCampfire(lit, 17.9f, p);
    LW_CHECK(before.state.lit);
    LW_CHECK(!before.burned_out);
    LW_CHECK_NEAR(M::CampfireHoursLeft(lit, 17.0f, p), 1.0f, 1e-4f);

    const auto at = M::StepCampfire(lit, 18.0f, p);
    LW_CHECK(at.burned_out);
    LW_CHECK(!at.state.lit);
    LW_CHECK(!at.expired);
    // Out AT the end of the burn, not at the clock read.
    const auto late = M::StepCampfire(lit, 30.0f, p);
    LW_CHECK(late.burned_out);
    LW_CHECK_NEAR(late.state.since_hours, 18.0f, 1e-4f);
}

LW_TEST(Fase12A_UnlitFireGoesAfterThreeDays)
{
    const M::MapperParams p;
    const M::CampfireState unlit{ false, 18.0f };
    LW_CHECK(!M::StepCampfire(unlit, 18.0f + 71.9f, p).expired);
    LW_CHECK(M::StepCampfire(unlit, 18.0f + 72.0f, p).expired);
    LW_CHECK_NEAR(M::CampfireHoursLeft(unlit, 18.0f + 24.0f, p), 48.0f, 1e-3f);
    // A long sleep passes both: burns out at 8, goes at 8 + 72.
    const auto both = M::StepCampfire({ true, 0.0f }, 100.0f, p);
    LW_CHECK(both.burned_out);
    LW_CHECK(both.expired);
    LW_CHECK(!M::StepCampfire({ true, 0.0f }, 79.0f, p).expired);
}

LW_TEST(Fase12A_ZeroMeansNever_AndNoClockChangesNothing)
{
    M::MapperParams p;
    p.fogueira_queima_horas = 0.0f;
    p.fogueira_some_dias = 0.0f;
    const auto lit = M::StepCampfire({ true, 0.0f }, 1.0e6f, p);
    LW_CHECK(lit.state.lit);
    LW_CHECK(!lit.burned_out);
    LW_CHECK(!M::StepCampfire({ false, 0.0f }, 1.0e6f, p).expired);
    LW_CHECK(M::CampfireHoursLeft({ true, 0.0f }, 1.0f, p) < 0.0f);

    const M::MapperParams d;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const auto none = M::StepCampfire({ true, 0.0f }, nan, d);
    LW_CHECK(none.state.lit);
    LW_CHECK(!none.burned_out);
    LW_CHECK(!none.expired);
}

// --- Firewood, menu, slots ---------------------------------------------------

LW_TEST(Fase12A_FirewoodPlayerFirst_AllOrNothing)
{
    const std::vector<M::FirewoodHolding> held{ { 1, 5 }, { 0, 3 } };
    const auto take = M::TakeFirewood(held, 4);
    LW_CHECK_EQ(take.size(), std::size_t(2));
    LW_CHECK_EQ(take[0].holder, 0);
    LW_CHECK_EQ(take[0].count, 3);
    LW_CHECK_EQ(take[1].holder, 1);
    LW_CHECK_EQ(take[1].count, 1);
    LW_CHECK(M::TakeFirewood({ { 0, 3 } }, 4).empty());
    LW_CHECK(M::TakeFirewood(held, 0).empty());
    LW_CHECK_EQ(M::FirewoodCarried({ { 0, -2 }, { 1, 2 } }), 2);
}

LW_TEST(Fase12A_MenuButtons)
{
    LW_CHECK(M::CampfireChoiceFromButton(false, 0) == M::CampfireChoice::Light);
    LW_CHECK(M::CampfireChoiceFromButton(true, 0) == M::CampfireChoice::Douse);
    LW_CHECK(M::CampfireChoiceFromButton(false, 1) == M::CampfireChoice::TakeApart);
    LW_CHECK(M::CampfireChoiceFromButton(true, 1) == M::CampfireChoice::TakeApart);
    LW_CHECK(M::CampfireChoiceFromButton(true, 2) == M::CampfireChoice::Leave);
    LW_CHECK(M::CampfireChoiceFromButton(false, 7) == M::CampfireChoice::Leave);
}

LW_TEST(Fase12A_SlotPick)
{
    std::vector<M::CampfireSlotView> slots(3);
    slots[0] = { true, true, 5.0f };
    auto pick = M::PickCampfireSlot(slots);
    LW_CHECK_EQ(pick.index, 1);
    LW_CHECK(!pick.evicts);

    slots[1] = { true, false, 9.0f };
    slots[2] = { true, false, 4.0f };
    pick = M::PickCampfireSlot(slots);
    LW_CHECK_EQ(pick.index, 2); // the oldest unlit one
    LW_CHECK(pick.evicts);

    for (auto& s : slots) {
        s.lit = true;
    }
    slots[0].since_hours = 1.0f;
    pick = M::PickCampfireSlot(slots);
    LW_CHECK_EQ(pick.index, 0); // all lit: the one lit the longest
    LW_CHECK(pick.evicts);
    LW_CHECK_EQ(M::PickCampfireSlot({}).index, -1);
}

LW_TEST(Fase12A_FireForPot_NearestWithinRadius)
{
    const M::MapperParams p;
    LW_CHECK(!M::FireForPot({ FireAt(0, 0, 3.5f) }, p).has_value());
    const auto f = M::FireForPot({ FireAt(1, 1, 2.5f), FireAt(2, 2, 1.0f) }, p);
    LW_CHECK(f.has_value());
    LW_CHECK_NEAR(f->x, 2.0f, 1e-6f);
}

// --- The fire kit (D239) -----------------------------------------------------

LW_TEST(Fase12A_FireKit_BuildsUnlitForTwo)
{
    const M::MapperParams p;
    M::MountRequest r;
    r.kits = { { kKitCampfire, 0, 1 }, { kKitBasicaEncerada, 0, 1 } };
    r.firewood = { { 0, 9 } };
    r.chosen_kit = kKitCampfire;
    r.camp_nearby = true; // a fire alone is not a camp: a tent nearby does not refuse it
    const auto plan = M::PlanMount(r, p);
    LW_CHECK(plan.refusal == M::MountRefusal::None);
    LW_CHECK(plan.campfire);
    LW_CHECK(!plan.campfire_lit);
    LW_CHECK(!plan.tent.has_value());
    LW_CHECK(plan.stations.empty());
    LW_CHECK_EQ(Taken(plan.firewood_takes), 2);
    const auto taken = M::KitsTakenOnInstall(plan);
    LW_CHECK(Carries(taken, kKitCampfire));
    LW_CHECK(!Carries(taken, kKitBasicaEncerada));
    LW_CHECK_EQ(M::MountMessage(plan), std::string("You build a campfire. Activate it to light it."));
    const auto laid = M::LayoutCamp({ 0.0f, 0.0f, 0.0f }, plan, p);
    LW_CHECK_EQ(laid.size(), std::size_t(1));
    LW_CHECK(laid[0].role == M::LaidRole::Campfire);
}

LW_TEST(Fase12A_FireKit_ShortOfFirewoodRefuses)
{
    const M::MapperParams p;
    M::MountRequest r;
    r.kits = { { kKitCampfire, 0, 1 } };
    r.firewood = { { 0, 1 } };
    r.chosen_kit = kKitCampfire;
    const auto plan = M::PlanMount(r, p);
    LW_CHECK(plan.refusal == M::MountRefusal::NothingToMount);
    LW_CHECK(plan.firewood_short);
    LW_CHECK(plan.firewood_takes.empty());
    LW_CHECK(M::KitsTakenOnInstall(plan).empty());
    LW_CHECK_EQ(M::MountMessage(plan), std::string("A campfire needs 2 pieces of firewood."));
}

LW_TEST(Fase12A_CampKit_FireGoesUpLitForSix)
{
    const M::MapperParams p;
    M::MountRequest r;
    r.kits = { { kKitAvancadaEncerada, 0, 1 }, { kKitCookingDisp, 0, 1 }, { kKitTanningDisp, 0, 1 } };
    r.firewood = { { 0, 6 } };
    r.chosen_kit = kKitAvancadaEncerada;
    const auto plan = M::PlanMount(r, p);
    LW_CHECK(plan.refusal == M::MountRefusal::None);
    LW_CHECK(plan.campfire);
    LW_CHECK(plan.campfire_lit);
    LW_CHECK_EQ(Taken(plan.firewood_takes), 6);
    LW_CHECK(plan.tent.has_value());
    LW_CHECK_EQ(plan.stations.size(), std::size_t(2)); // the pot on the fire, the rack by the tent
    LW_CHECK(!plan.stations_without_tent);
}

// --- The pot only on a fire (D241) -------------------------------------------

LW_TEST(Fase12A_Pot_NoFireRefuses)
{
    const M::MapperParams p;
    M::MountRequest r;
    r.kits = { { kKitCookingDisp, 0, 1 } };
    r.firewood = { { 0, 10 } }; // firewood does not make the pot build a fire
    r.chosen_kit = kKitCookingDisp;
    const auto plan = M::PlanMount(r, p);
    LW_CHECK(plan.refusal == M::MountRefusal::NeedsFire);
    LW_CHECK(!plan.campfire);
    LW_CHECK(plan.firewood_takes.empty());
    LW_CHECK(M::KitsTakenOnInstall(plan).empty());
    LW_CHECK_EQ(M::MountMessage(plan), std::string("The cooking pot goes over a campfire. Build one first."));
}

LW_TEST(Fase12A_Pot_SitsOnTheFireNearby)
{
    const M::MapperParams p;
    M::MountRequest r;
    r.kits = { { kKitCookingDisp, 0, 1 } };
    r.chosen_kit = kKitCookingDisp;
    r.fire_nearby = FireAt(500.0f, -200.0f, 1.0f);
    r.fire_nearby->z = 123.0f;
    const auto plan = M::PlanMount(r, p);
    LW_CHECK(plan.refusal == M::MountRefusal::None);
    LW_CHECK(!plan.campfire);
    LW_CHECK_EQ(plan.stations.size(), std::size_t(1));
    LW_CHECK(plan.pot_fire.has_value());
    LW_CHECK(Carries(M::KitsTakenOnInstall(plan), kKitCookingDisp));
    const auto laid = M::LayoutCamp({ 0.0f, 0.0f, 0.0f }, plan, p);
    LW_CHECK_EQ(laid.size(), std::size_t(1));
    LW_CHECK(laid[0].fixed);
    LW_CHECK(laid[0].support_z && *laid[0].support_z == 123.0f);
    // The bowl centers over the fire with the cook's marker offset.
    const M::Placement by = M::PotOverFire(M::Placement{ 500.0f, -200.0f, 0.5f });
    LW_CHECK_NEAR(laid[0].x, by.dx, 1e-3f);
    LW_CHECK_NEAR(laid[0].y, by.dy, 1e-3f);
    LW_CHECK_NEAR(laid[0].angle_z, by.angle_z, 1e-6f);
    LW_CHECK_EQ(M::MountMessage(plan), std::string("You set the cooking pot over the fire."));
}

// --- Field stations only by a pitched tent (D240) ----------------------------

LW_TEST(Fase12A_Station_NoTentRefuses)
{
    const M::MapperParams p;
    M::MountRequest r;
    r.kits = { { kKitTanningDisp, 0, 1 }, { kKitBasicaEncerada, 0, 1 } };
    r.firewood = { { 0, 6 } };
    r.chosen_kit = kKitTanningDisp;
    const auto plan = M::PlanMount(r, p);
    LW_CHECK(plan.refusal == M::MountRefusal::NeedsTent);
    LW_CHECK(M::KitsTakenOnInstall(plan).empty());
    LW_CHECK(plan.firewood_takes.empty());
    LW_CHECK_EQ(M::MountMessage(plan), std::string("A field station goes up beside a pitched tent."));
}

LW_TEST(Fase12A_Station_ByThePitchedTent)
{
    const M::MapperParams p;
    M::MountRequest r;
    r.kits = { { kKitTanningDisp, 0, 1 } };
    r.chosen_kit = kKitTanningDisp;
    r.camp_nearby = true;
    const auto plan = M::PlanMount(r, p);
    LW_CHECK(plan.refusal == M::MountRefusal::None);
    LW_CHECK_EQ(plan.stations.size(), std::size_t(1));
    LW_CHECK(!plan.tent.has_value());
    LW_CHECK(!plan.campfire);
    LW_CHECK_EQ(M::MountMessage(plan), std::string("You set it up by your tent."));
}

LW_TEST(Fase12A_Power_StationsWaitForATent)
{
    const M::MapperParams p;
    M::MountRequest r;
    r.kits = { { kKitTanningDisp, 0, 1 } };
    r.firewood = { { 0, 6 } };
    const auto plan = M::PlanMount(r, p);
    LW_CHECK(plan.refusal == M::MountRefusal::None); // the fire alone still goes up, lit
    LW_CHECK(plan.campfire);
    LW_CHECK(plan.campfire_lit);
    LW_CHECK(plan.stations.empty());
    LW_CHECK(plan.stations_without_tent);
    LW_CHECK(!Carries(M::KitsTakenOnInstall(plan), kKitTanningDisp));
    LW_CHECK(M::MountMessage(plan).find("wait for a pitched tent") != std::string::npos);

    M::MountRequest bare;
    bare.kits = { { kKitTanningDisp, 0, 1 } };
    const auto none = M::PlanMount(bare, p);
    LW_CHECK(none.refusal == M::MountRefusal::NothingToMount);
}

LW_TEST(Fase12A_Power_PotOnTheFireNearby)
{
    const M::MapperParams p;
    M::MountRequest r;
    r.kits = { { kKitBasicaEncerada, 0, 1 }, { kKitCookingDisp, 0, 1 } };
    r.fire_nearby = FireAt(30.0f, 40.0f, 2.0f);
    const auto plan = M::PlanMount(r, p); // no firewood: no fire of its own
    LW_CHECK(!plan.campfire);
    LW_CHECK(plan.pot_fire.has_value());
    LW_CHECK_EQ(plan.stations.size(), std::size_t(1));
    LW_CHECK(!plan.cooking_without_fire);
}

// --- Strike, catalog, settings -----------------------------------------------

LW_TEST(Fase12A_StrikeLeavesTheFire)
{
    const M::MapperParams p;
    const auto plan = M::PlanStrike({ { kCampfireUnlit, 70.0f } }, p);
    LW_CHECK(plan.Empty());
    LW_CHECK(!M::CampTentNearby({ { kCampfireUnlit, 70.0f } }, p));
}

LW_TEST(Fase12A_CatalogHasTheFireKit)
{
    const auto* entry = M::FindCampKit(kKitCampfire);
    LW_CHECK(entry != nullptr);
    if (entry) {
        LW_CHECK(entry->kind == M::CampPieceKind::Campfire);
        LW_CHECK(!entry->permanent);
        LW_CHECK_EQ(entry->placed_local, kCampfireUnlit);
        LW_CHECK_EQ(std::string(entry->editor_id), std::string("LW_KitCampfire"));
    }
}

LW_TEST(Fase12A_IniKeysAndCatalog)
{
    const auto ini = M::Ini::Parse("[Acampamento]\nfFogueiraQueimaHoras = 6\nfFogueiraSomeDias = 1.5\n"
                                   "fPanelaRaioFogueira = 4\n");
    M::MapperParams mapper;
    ThermalParams thermal;
    A::ConsequenceParams consequences;
    M::DebugFlags debug;
    A::VisualParams visual;
    M::ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK_NEAR(mapper.fogueira_queima_horas, 6.0f, 1e-6f);
    LW_CHECK_NEAR(mapper.fogueira_some_dias, 1.5f, 1e-6f);
    LW_CHECK_NEAR(mapper.fogueira_panela_raio_metros, 4.0f, 1e-6f);
    for (const char* key : { "fFogueiraQueimaHoras", "fFogueiraSomeDias", "fPanelaRaioFogueira" }) {
        LW_CHECK(M::FindSetting("Acampamento", key) != nullptr);
    }
}
// Item 5 (D240): a fire alone is no camp - lit or not, with no tent there is
// no camp comfort; with the tent, the lit fire adds conforto_fogueira.
LW_TEST(Fase12A_FireAloneIsNoCamp)
{
    const Longwinter::Mapper::MapperParams params;
    const std::vector<Longwinter::Mapper::PlacedPiece> fire_only = { { 0x8C2, 100.0f } };
    const auto alone = Longwinter::Mapper::ResolveCampComfort(fire_only, true, params);
    LW_CHECK(!alone.in_camp);
    LW_CHECK_NEAR(alone.comfort, 0.0f, 1e-6f);

    // The tent (placed 0x810) makes the camp; the lit fire's comfort on top.
    const std::vector<Longwinter::Mapper::PlacedPiece> with_tent = { { 0x8C2, 100.0f }, { 0x810, 50.0f } };
    const auto unlit = Longwinter::Mapper::ResolveCampComfort(with_tent, false, params);
    const auto lit = Longwinter::Mapper::ResolveCampComfort(with_tent, true, params);
    LW_CHECK(unlit.in_camp && lit.in_camp);
    LW_CHECK(!unlit.campfire && lit.campfire);
    LW_CHECK_NEAR(lit.comfort - unlit.comfort, params.conforto_fogueira, 1e-4f);
}
