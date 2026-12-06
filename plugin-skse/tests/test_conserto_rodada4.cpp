// test_conserto_rodada4.cpp
// Longwinter - conserto da rodada 2026-11-17 (10C, D203-D208), 0.2.36.
//
// The load writes every saved ledger back without doubling it (D203: the
// crash itself was a cast and is guarded at compile time - see the deleted
// Mod(RE::Actor*, ...) overloads in Runtime); the slowness follows the body
// on a ramp and the last stage walks (D204); a fight holds the penalties
// back (D205); the iced sea counts as snowy ground (D206); the save and the
// journal suspend the blueprint instead of ending it (D207).

#include "TestFramework.h"

#include "Apply/ActorAxes.h"
#include "Apply/ConsequenceParams.h"
#include "Apply/Consequences.h"
#include "Apply/ModifierLedger.h"
#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/Camp.h"
#include "Mapper/CellClimate.h"
#include "Mapper/MapperParams.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

using namespace Longwinter::Engine::Thermal;
using namespace Longwinter::Mapper;

namespace
{
    namespace A = Longwinter::Apply;

    A::Consequences Once(Stage stage, float body, const A::ConsequenceParams& q, bool in_combat,
        Difficulty difficulty = Difficulty::Intermediario)
    {
        A::ConsequenceState st;
        A::ConsequenceInput in;
        in.difficulty = difficulty;
        in.health_fraction = 1.0f;
        in.delta_seconds = 3.0f;
        in.in_combat = in_combat;
        ThermalOutput o;
        o.stage = stage;
        o.body_temp = body;
        return A::Evaluate(o, in, q, st);
    }
}

// --- Item 1 (D203): the load with every axis saved ---

// The crash save carried health -1500 (persists) and magicka -40.974; the
// rest is a hypothermia set. For every axis and both readings (the load
// dropped ours / the load kept ours) the engine ends with the saved value
// and the next tick at the same target adds nothing.
LW_TEST(Rodada4_Ledger_AllAxes_RestoreNeverDoubles)
{
    using namespace Longwinter::Apply;
    const float saved[kAxisCount] = { -1500.0f, -40.974f, -12.5f, -59.25f, -0.21f, -0.21f, 0.30f, -0.5f };
    std::printf("  %-12s %10s %10s %-12s %10s %10s\n", "axis", "saved", "read", "branch", "engine", "next");
    for (std::size_t i = 0; i < kAxisCount; ++i) {
        const Axis axis = static_cast<Axis>(i);
        const ModifierPersistence persistence = AxisPersistence(axis);
        for (const float read : { 0.0f, saved[i] }) {
            const RestoreBranch branch = ClassifyRestore(saved[i], read, persistence);
            ModifierLedger ledger;
            ledger.Adopt(RestoredTotal(branch, saved[i]));
            const float engine = read + ReappliedOnRestore(branch, saved[i]);
            const float next = ledger.Step(saved[i]);
            std::printf("  %-12s %10.3f %10.3f %-12s %10.3f %10.3f\n", ToString(axis), saved[i], read, ToString(branch), engine,
                next);
            LW_CHECK(std::isfinite(engine));
            LW_CHECK_EQ(ledger.Applied(), saved[i]);
            LW_CHECK_EQ(next, 0.0f);
            if (read == saved[i]) {
                LW_CHECK_EQ(ReappliedOnRestore(branch, saved[i]), 0.0f); // kept: never written twice
            }
            if (read == 0.0f && persistence != ModifierPersistence::Persists) {
                LW_CHECK_EQ(engine, saved[i]); // dropped: written back once
            }
        }
    }
}

// --- Item 2 (D204): the slowness follows the body ---

LW_TEST(Rodada4_Slowness_RampFollowsTheBody)
{
    const A::ConsequenceParams q;
    std::printf("  %7s %9s %10s\n", "body", "slowness", "run u/s");
    float last = 0.0f;
    for (int b = 0; b <= 100; b += 5) {
        const float s = A::ThermalSlowness(-static_cast<float>(b), q);
        const float hot = A::ThermalSlowness(static_cast<float>(b), q);
        std::printf("  %7d %9.4f %10.1f\n", -b, s, 370.0f * (1.0f - s));
        LW_CHECK_NEAR(s, hot, 1e-6f); // both sides mirror
        LW_CHECK(s >= last);          // never goes down as the body gets worse
        LW_CHECK(s - last <= 0.79f * 5.0f / 40.0f + 1e-5f); // no jump between 5-degree steps
        last = s;
    }
    LW_CHECK_NEAR(A::ThermalSlowness(-50.0f, q), 0.0f, 1e-6f);
    LW_CHECK_NEAR(A::ThermalSlowness(-70.0f, q), 0.395f, 1e-5f);
    LW_CHECK_NEAR(A::ThermalSlowness(-90.0f, q), 0.79f, 1e-6f);
    LW_CHECK_NEAR(A::ThermalSlowness(-120.0f, q), 0.79f, 1e-6f);
    // At the last stage the run (370, MOVT) is no faster than the walk (80.1).
    LW_CHECK(370.0f * (1.0f - A::ThermalSlowness(-90.0f, q)) <= 80.1f);
    LW_CHECK(370.0f * (1.0f - A::ThermalSlowness(90.0f, q)) <= 80.1f);
    // Inside the stage the slowness moves with the body (the old step did not).
    LW_CHECK(Once(Stage::Congelando, -52.0f, q, false).thermal_slowness < Once(Stage::Congelando, -68.0f, q, false).thermal_slowness);
    // Degenerate parameters stay finite and inside [0, 1].
    A::ConsequenceParams bad;
    bad.lentidao_frio_inicio = std::numeric_limits<float>::quiet_NaN();
    bad.lentidao_frio_pleno = -std::numeric_limits<float>::infinity();
    bad.lentidao_frio_maximo = 7.0f;
    bad.lentidao_calor_inicio = 90.0f;
    bad.lentidao_calor_pleno = 50.0f;
    for (const float body : { -95.0f, -60.0f, 0.0f, 60.0f, 95.0f, std::numeric_limits<float>::quiet_NaN() }) {
        const float s = A::ThermalSlowness(body, bad);
        LW_CHECK(std::isfinite(s));
        LW_CHECK(s >= 0.0f && s <= 1.0f);
    }
}

// --- Item 3 (D205): a fight holds the penalties back ---

LW_TEST(Rodada4_Combat_HoldsPenaltiesBack)
{
    const A::ConsequenceParams q;
    const A::Consequences calm = Once(Stage::Hipotermia, -80.0f, q, false);
    const A::Consequences fight = Once(Stage::Hipotermia, -80.0f, q, true);
    LW_CHECK(calm.thermal_slowness > 0.0f);
    LW_CHECK(calm.magicka_regen_penalty > 0.0f);
    LW_CHECK(!calm.combat_suspended);
    LW_CHECK(fight.combat_suspended);
    LW_CHECK_EQ(fight.thermal_slowness, 0.0f);
    LW_CHECK_EQ(fight.magicka_regen_penalty, 0.0f);
    LW_CHECK_EQ(fight.stamina_regen_penalty, 0.0f);
    // The cold still bites: health damage is the same in the fight.
    LW_CHECK_NEAR(fight.health_damage, calm.health_damage, 1e-6f);
    std::printf("  Hipotermia -80: calm slow=%.3f mag=%.3f sta=%.3f dmg=%.4f | fight slow=%.3f mag=%.3f sta=%.3f dmg=%.4f\n",
        calm.thermal_slowness, calm.magicka_regen_penalty, calm.stamina_regen_penalty, calm.health_damage,
        fight.thermal_slowness, fight.magicka_regen_penalty, fight.stamina_regen_penalty, fight.health_damage);

    // The switch off: the fight changes nothing.
    A::ConsequenceParams off = q;
    off.combate_suspende = false;
    const A::Consequences fight_off = Once(Stage::Hipotermia, -80.0f, off, true);
    LW_CHECK(!fight_off.combat_suspended);
    LW_CHECK_NEAR(fight_off.thermal_slowness, calm.thermal_slowness, 1e-6f);
    LW_CHECK_NEAR(fight_off.magicka_regen_penalty, calm.magicka_regen_penalty, 1e-6f);
}

// The faint waits for the fight to end and falls on the first tick after,
// without spending the interval during the fight.
LW_TEST(Rodada4_Combat_FaintWaitsForTheEnd)
{
    A::ConsequenceParams q;
    q.desmaio_intervalo_segundos = 60.0f;
    A::ConsequenceState st;
    A::ConsequenceInput in;
    in.difficulty = Difficulty::Basico;
    in.health_fraction = 1.0f;
    in.delta_seconds = 3.0f;
    ThermalOutput o;
    o.stage = Stage::Morte;
    o.body_temp = -95.0f;
    in.in_combat = true;
    for (int i = 0; i < 5; ++i) {
        const A::Consequences c = A::Evaluate(o, in, q, st);
        LW_CHECK(!c.faint);
        LW_CHECK(!c.kill);
        LW_CHECK(c.combat_suspended);
        LW_CHECK(c.health_damage > 0.0f);
    }
    LW_CHECK_NEAR(st.faint_cooldown, 0.0f, 1e-6f);
    in.in_combat = false;
    const A::Consequences after = A::Evaluate(o, in, q, st);
    LW_CHECK(after.faint);
    LW_CHECK(!after.combat_suspended);
    LW_CHECK_NEAR(after.thermal_slowness, 0.79f, 1e-6f);
}

// --- Item 4 (D207): the save and the journal suspend the blueprint ---

LW_TEST(Rodada4_Blueprint_MenuReaction)
{
    using Longwinter::Mapper::BlueprintMenuReaction;
    using Longwinter::Mapper::ReactToMenu;
    // D213 replaced D207 here: Esc cancels the blueprint (test_conserto_rodada5).
    LW_CHECK(ReactToMenu("Journal Menu", true, true) == BlueprintMenuReaction::Cancel);
    LW_CHECK(ReactToMenu("InventoryMenu", true, true) == BlueprintMenuReaction::End);
    LW_CHECK(ReactToMenu("Dialogue Menu", false, true) == BlueprintMenuReaction::End);
    LW_CHECK(ReactToMenu("Loading Menu", true, false) == BlueprintMenuReaction::End);
    LW_CHECK(ReactToMenu("HUD Menu", false, false) == BlueprintMenuReaction::Keep);
    LW_CHECK(ReactToMenu("", false, false) == BlueprintMenuReaction::Keep);
}

// --- Item 5 (D206): the sunny glacier near Winterhold ---

namespace
{
    namespace M = Longwinter::Mapper;

    struct Glacier
    {
        const char* name;
        float region_share;
        float ground;
        float sea;
        int ice;
    };

    // From the round logs (064248 06:58-07:00, 081008 08:10:55): the coastal
    // ice cell 8E9F and the glacier proper 8EC1.
    const Glacier kGlacier[] = {
        { "8E9F coastal ice (ice 20)", 0.310f, 0.529f, 0.235f, 20 },
        { "8E9F coastal ice (ice 22)", 0.310f, 0.529f, 0.235f, 22 },
        { "8E9F coastal ice (ground .471)", 0.310f, 0.471f, 0.294f, 22 },
        { "8EC1 glacier", 0.495f, 1.000f, 0.000f, 0 },
    };

    std::vector<ClothingPiece> CommonClothes()
    {
        std::vector<ClothingPiece> set;
        ClothingPiece body;
        body.keyword_editor_ids = { "ClothingBody", "VendorItemClothing" };
        body.armor_class = ArmorClass::Clothing;
        body.slot_mask = Slot::kBody;
        set.push_back(body);
        ClothingPiece feet;
        feet.keyword_editor_ids = { "ClothingFeet", "VendorItemClothing" };
        feet.armor_class = ArmorClass::Clothing;
        feet.slot_mask = Slot::kFeet;
        set.push_back(feet);
        return set;
    }

    M::Harvest SunnyNoon(const Glacier& g)
    {
        M::Harvest h;
        h.cell.cell_id = 0xF00u;
        h.cell.has_region_weather = true;
        h.cell.region_snow_share = g.region_share;
        h.cell.world_y = 102864.0f; // Winterhold
        h.cell.game_hour = 12.0f;
        h.cell.weather_pleasant = true;
        h.cell.weather_wind_speed = 0.1f;
        h.cell.has_ground_snow = true;
        h.cell.ground_snow = g.ground;
        h.cell.ground_samples = 17;
        h.cell.has_sea = g.sea > 0.0f;
        h.cell.sea_share = g.sea;
        h.cell.sea_samples = g.sea > 0.0f ? 17 : 0;
        h.cell.has_floating_ice = g.ice > 0;
        h.cell.floating_ice = g.ice;
        h.clothing = CommonClothes();
        h.race_editor_id = "NordRace";
        return h;
    }

    // The place before D206 (0.2.35): the colder of the snowy ground alone
    // and the sea pull, both from the open place (Assemble, D192/D194).
    float PlaceBefore(const Glacier& g)
    {
        const M::MapperParams mp;
        ActorThermalState state;
        M::CellTemperatureState cells;
        M::Harvest h = SunnyNoon(g);
        h.cell.has_ground_snow = false;
        h.cell.has_sea = false;
        h.cell.has_floating_ice = false;
        const float open = M::Assemble(h, state, cells, 3.0f, mp, ThermalParams{}).input.ambient_temp;
        const float ground = M::GroundSnowCold(open, g.ground, mp);
        const float sea = M::ColdSeaCold(open, M::ColdSeaWeight(g.sea, g.ice, mp), mp);
        return (std::min)(ground, sea);
    }
}

LW_TEST(Rodada4_Glacier_SunnyIsCold)
{
    const ThermalParams thermal;
    std::printf("  %-32s %6s %6s %6s %4s %8s %8s %8s %6s\n", "point", "region", "ground", "sea", "ice", "before", "after", "settled",
        "stage");
    for (const Glacier& g : kGlacier) {
        ActorThermalState state;
        M::CellTemperatureState cells;
        const M::Assembled a = M::Assemble(SunnyNoon(g), state, cells, 3.0f, M::MapperParams{}, thermal);
        const ThermalOutput out = Tick(a.input, thermal);
        const ThermalOutput settled = ProjectSettled(a.input, out, thermal);
        std::printf("  %-32s %6.3f %6.3f %6.3f %4d %8.2f %8.2f %8.2f %6d\n", g.name, g.region_share, g.ground, g.sea, g.ice,
            PlaceBefore(g), a.input.ambient_temp, settled.body_temp, static_cast<int>(settled.stage));
        LW_CHECK(std::isfinite(a.input.ambient_temp));
        // Standing still, dry, in common clothes on the sunny glacier: cold.
        LW_CHECK(static_cast<int>(settled.stage) <= static_cast<int>(Stage::ComFrio));
    }
    // The ice count no longer moves the place between 20 and 22 pieces by
    // more than the sea pull itself allows.
    ActorThermalState s1, s2;
    M::CellTemperatureState c1, c2;
    const float a20 = M::Assemble(SunnyNoon(kGlacier[0]), s1, c1, 3.0f, M::MapperParams{}, thermal).input.ambient_temp;
    const float a22 = M::Assemble(SunnyNoon(kGlacier[1]), s2, c2, 3.0f, M::MapperParams{}, thermal).input.ambient_temp;
    std::printf("  ice 20 -> %.2f, ice 22 -> %.2f\n", a20, a22);
    LW_CHECK(std::fabs(a20 - a22) <= 3.0f);
}

LW_TEST(Rodada4_IcedGroundShare)
{
    const M::MapperParams mp;
    LW_CHECK_NEAR(M::IcedGroundShare(0.5f, 0.0f, 22, mp), 0.5f, 1e-6f);  // no sea
    LW_CHECK_NEAR(M::IcedGroundShare(0.5f, 0.3f, 0, mp), 0.5f, 1e-6f);   // no ice
    LW_CHECK(M::IcedGroundShare(0.529f, 0.235f, 22, mp) > 0.529f);
    LW_CHECK(M::IcedGroundShare(0.529f, 0.235f, 22, mp) <= 0.529f + 0.235f + 1e-6f);
    LW_CHECK_NEAR(M::IcedGroundShare(0.9f, 0.5f, 1000, mp), 1.0f, 1e-6f); // capped
    LW_CHECK(std::isfinite(M::IcedGroundShare(std::numeric_limits<float>::quiet_NaN(), 0.3f, 10, mp)));
}
