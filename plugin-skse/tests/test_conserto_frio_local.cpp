// test_conserto_frio_local.cpp
// D192: the cold of the north comes from the place - the snow and ice on the
// ground around the actor - and no longer from latitude (the coast of
// D160/D186). Bench of the measured points: for each one, the region's snow
// share and the share of snowy ground over the Reader's 17 samples, the
// place before (the latitude coast) and after (the snowy ground), and the
// order the fix must hold. A clear noon, standing still, dry, common
// clothes. The ground and the region come from the load order of the
// measurement (DECISIONS D192); the game confirms them (T169).

#include "TestFramework.h"

#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/CellClimate.h"
#include "Mapper/MapperParams.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <string_view>

using namespace Longwinter::Engine::Thermal;
using namespace Longwinter::Mapper;

namespace
{
    struct Point
    {
        const char* name;
        float world_y;
        float region_share;
        bool has_ground;
        float ground;
        float sea; // D194: open-sea share of the 17 samples
        int ice;   // D194: ice pieces placed within 4096 units
    };

    // Generated from the measurement (positions of the map markers, the
    // region weather lists, the land texture layers of Skyrim.esm).
    const Point kPoints[] = {
        { "Solitude city", 104648.0f, 0.042f, true, 0.133f, 0.000f, 0 },
        { "Solitude sawmill", 91172.9f, 0.042f, true, 0.000f, 0.000f, 0 },
        { "Solitude lighthouse", 128632.2f, 0.080f, true, 0.000f, 0.353f, 0 },
        { "Thalmor Embassy", 111308.2f, 0.353f, true, 0.834f, 0.000f, 0 },
        { "Volkihar Icewater Jetty", 122293.6f, 0.137f, true, 0.017f, 0.824f, 0 },
        { "Castle Volkihar", 147389.3f, 0.990f, false, 0.000f, 0.529f, 0 },
        { "Northwatch Keep", 117428.2f, 0.137f, true, 0.671f, 0.000f, 0 },
        { "Dawnstar", 106138.3f, 0.310f, true, 0.658f, 0.294f, 0 },
        { "Winterhold town", 102864.0f, 0.495f, true, 0.967f, 0.000f, 9 },
        { "College of Winterhold", 111530.1f, 0.137f, true, 0.800f, 0.000f, 81 },
        { "Winterhold open (Saarthal)", 91812.2f, 0.310f, true, 0.938f, 0.000f, 46 },
        { "Winterhold open (Hob's Fall)", 96020.1f, 0.310f, true, 0.939f, 0.000f, 33 },
        { "Winterhold open (Imperial camp)", 95472.1f, 0.310f, true, 0.832f, 0.000f, 0 },
        { "Ysgramor's Tomb", 120811.8f, 0.137f, true, 0.553f, 0.118f, 0 },
        { "Windhelm city", 35596.6f, 0.310f, true, 0.837f, 0.118f, 3 },
        { "Windhelm docks", 34298.5f, 0.310f, true, 0.411f, 0.118f, 21 },
        { "Kynesgrove", 11395.2f, 0.076f, true, 0.055f, 0.000f, 0 },
        { "Eastmarch hot springs (Steamcrag)", -9970.8f, 0.076f, true, 0.000f, 0.000f, 0 },
        { "Eastmarch hot springs (Darkwater)", -33954.4f, 0.076f, true, 0.000f, 0.000f, 0 },
        { "Eastmarch north coast (Winter War)", 65473.4f, 0.137f, true, 0.202f, 0.824f, 21 },
        { "Eastmarch north coast (Stormcloak camp)", 55116.4f, 0.310f, true, 0.884f, 0.000f, 0 },
        { "Eastmarch Whistling Mine", 76667.8f, 0.310f, true, 0.926f, 0.000f, 0 },
        { "Morthal", 66734.3f, 0.057f, true, 0.141f, 0.000f, 12 },
        { "Whiterun", -7422.5f, 0.042f, true, 0.000f, 0.000f, 0 },
        { "Riften", -96600.1f, 0.000f, true, 0.000f, 0.000f, 0 },
        { "Falkreath", -86283.9f, 0.038f, true, 0.000f, 0.000f, 0 },
        { "Markarth", 5255.5f, 0.047f, true, 0.014f, 0.000f, 0 },
    };

    const Point& Find(std::string_view name)
    {
        for (const auto& p : kPoints) {
            if (name == p.name) {
                return p;
            }
        }
        return kPoints[0]; // a name the table does not have: the order checks then fail
    }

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

    Harvest ClearNoon(const Point& p, bool with_ground, bool with_sea = false)
    {
        Harvest h;
        h.cell.cell_id = 0xF00u;
        h.cell.has_region_weather = true;
        h.cell.region_snow_share = p.region_share;
        h.cell.world_y = p.world_y;
        h.cell.game_hour = 12.0f;
        h.cell.weather_pleasant = true;
        h.cell.weather_wind_speed = 0.1f;
        h.cell.has_ground_snow = with_ground && p.has_ground;
        h.cell.ground_snow = p.ground;
        h.cell.ground_samples = p.has_ground ? 17 : 0;
        // D194: the cold sea - the open water around and the ice placed near.
        h.cell.has_sea = with_sea;
        h.cell.sea_share = p.sea;
        h.cell.sea_samples = with_sea ? 17 : 0;
        h.cell.has_floating_ice = with_sea;
        h.cell.floating_ice = p.ice;
        h.clothing = CommonClothes();
        h.race_editor_id = "NordRace";
        return h;
    }

    // The place the body feels in 0.2.33: the snowy ground alone (D192).
    float Was033(const Point& p)
    {
        ActorThermalState state;
        CellTemperatureState cells;
        return Assemble(ClearNoon(p, true), state, cells, 3.0f, MapperParams{}, ThermalParams{}).input.ambient_temp;
    }

    // The place the body feels now: the snowy ground and the cold sea (D194).
    float After(const Point& p)
    {
        ActorThermalState state;
        CellTemperatureState cells;
        return Assemble(ClearNoon(p, true, true), state, cells, 3.0f, MapperParams{}, ThermalParams{}).input.ambient_temp;
    }

    // The place before: the same derivation under the latitude coast of
    // D160/D186 (SeaColdFloor * 0.75 where that is under -8), restated here.
    float Before(const Point& p)
    {
        ActorThermalState state;
        CellTemperatureState cells;
        const float place = Assemble(ClearNoon(p, false), state, cells, 3.0f, MapperParams{}, ThermalParams{}).input.ambient_temp;
        const float coast = SeaColdFloor(p.world_y) * 0.75f;
        return coast < -8.0f && place > coast ? coast : place;
    }

    Stage SettledStage(const Point& p)
    {
        const ThermalParams thermal;
        ActorThermalState state;
        CellTemperatureState cells;
        const Assembled a = Assemble(ClearNoon(p, true, true), state, cells, 3.0f, MapperParams{}, thermal);
        const ThermalOutput out = Tick(a.input, thermal);
        return ProjectSettled(a.input, out, thermal).stage;
    }
}

LW_TEST(frio_local_ground_weight)
{
    const MapperParams mp;
    LW_CHECK_NEAR(mp.neve_chao_teto, -39.0f, 1e-6f);
    LW_CHECK_NEAR(GroundSnowWeight(0.0f, mp), 0.0f, 1e-6f);
    LW_CHECK_NEAR(GroundSnowWeight(0.10f, mp), 0.0f, 1e-6f);
    LW_CHECK_NEAR(GroundSnowWeight(0.40f, mp), 0.5f, 1e-5f);
    LW_CHECK_NEAR(GroundSnowWeight(0.70f, mp), 1.0f, 1e-6f);
    LW_CHECK_NEAR(GroundSnowWeight(0.80f, mp), 1.0f, 1e-6f);
    LW_CHECK_NEAR(GroundSnowWeight(1.0f, mp), 1.0f, 1e-6f);
    LW_CHECK_NEAR(GroundSnowWeight(std::numeric_limits<float>::quiet_NaN(), mp), 0.0f, 1e-6f);
    // Mild place, all snow: down to the floor. Half: half way.
    LW_CHECK_NEAR(GroundSnowCold(5.0f, 1.0f, mp), -39.0f, 1e-4f);
    LW_CHECK_NEAR(GroundSnowCold(5.0f, 0.40f, mp), -17.0f, 1e-3f);
    // Already colder than the floor: its own cold stays.
    LW_CHECK_NEAR(GroundSnowCold(-49.0f, 1.0f, mp), -49.0f, 1e-6f);
    // No snow: nothing - and the cold is never a step at the threshold.
    LW_CHECK_NEAR(GroundSnowCold(7.5f, 0.10f, mp), 7.5f, 1e-6f);
    LW_CHECK(GroundSnowCold(7.5f, 0.11f, mp) > 6.0f);
    // A degenerate span is a switch at the full share.
    MapperParams flat = mp;
    flat.neve_chao_inicio = 0.5f;
    flat.neve_chao_cheio = 0.5f;
    LW_CHECK_NEAR(GroundSnowWeight(0.49f, flat), 0.0f, 1e-6f);
    LW_CHECK_NEAR(GroundSnowWeight(0.5f, flat), 1.0f, 1e-6f);
}

LW_TEST(frio_local_interior_and_no_land_untouched)
{
    const Point& embassy = Find("Thalmor Embassy");
    ActorThermalState state;
    CellTemperatureState c1;
    CellTemperatureState c2;
    Harvest h = ClearNoon(embassy, true);
    h.cell.interior = true;
    const Assembled in = Assemble(h, state, c1, 3.0f, MapperParams{}, ThermalParams{});
    LW_CHECK_NEAR(in.input.ambient_temp, in.cell.ambient_temp, 1e-4f);
    // No land read (water, a worldspace with no land): nothing applied.
    const Assembled out = Assemble(ClearNoon(embassy, false), state, c2, 3.0f, MapperParams{}, ThermalParams{});
    LW_CHECK_NEAR(out.input.ambient_temp, out.cell.ambient_temp, 1e-4f);
}

LW_TEST(frio_local_bench_points)
{
    std::printf("  %-40s %7s %7s %6s %4s %7s %7s %7s\n", "point", "region", "ground", "sea", "ice", "0.2.32", "0.2.33", "0.2.34");
    for (const auto& p : kPoints) {
        const float b = Before(p);
        const float w = Was033(p);
        const float a = After(p);
        LW_CHECK(std::isfinite(a));
        char ground[16];
        if (p.has_ground) {
            std::snprintf(ground, sizeof(ground), "%.2f", p.ground);
        } else {
            std::snprintf(ground, sizeof(ground), "-");
        }
        std::printf("  %-40s %7.3f %7s %6.2f %4d %7.1f %7.1f %7.1f\n", p.name, p.region_share, ground, p.sea, p.ice, b, w, a);
    }
}

LW_TEST(frio_local_order_holds)
{
    // Before: the whole north sat on one latitude floor - the order asked
    // for did not exist (Solitude as cold as the Embassy).
    LW_CHECK_NEAR(Before(Find("Solitude city")), Before(Find("Thalmor Embassy")), 0.05f);

    // (a) Solitude city warmer than the Embassy and than Volkihar.
    const float solitude = After(Find("Solitude city"));
    LW_CHECK(solitude > After(Find("Thalmor Embassy")));
    LW_CHECK(solitude > After(Find("Volkihar Icewater Jetty")));
    LW_CHECK(solitude > After(Find("Castle Volkihar")));

    // (b) The Eastmarch hot springs warmer than the Eastmarch north coast and
    // than open Winterhold.
    for (const char* spring : { "Eastmarch hot springs (Steamcrag)", "Eastmarch hot springs (Darkwater)" }) {
        const float warm = After(Find(spring));
        LW_CHECK(warm > After(Find("Eastmarch north coast (Winter War)")));
        LW_CHECK(warm > After(Find("Eastmarch north coast (Stormcloak camp)")));
        LW_CHECK(warm > After(Find("Winterhold open (Saarthal)")));
        LW_CHECK(warm > After(Find("Winterhold open (Hob's Fall)")));
        LW_CHECK(warm > After(Find("Winterhold open (Imperial camp)")));
    }

    // (c) T164 still: open Winterhold reaches the cold stage standing
    // still, dry, in common clothes.
    for (const char* open : { "Winterhold open (Saarthal)", "Winterhold open (Hob's Fall)", "Winterhold open (Imperial camp)" }) {
        LW_CHECK(static_cast<int>(SettledStage(Find(open))) <= static_cast<int>(Stage::ComFrio));
    }

    // The south is not touched: no snow on its ground.
    for (const char* south : { "Whiterun", "Riften", "Falkreath" }) {
        LW_CHECK_NEAR(After(Find(south)), Before(Find(south)), 1e-4f);
    }
}

LW_TEST(mar_gelado_weight)
{
    const MapperParams mp;
    LW_CHECK_NEAR(mp.mar_gelado_teto, -30.0f, 1e-6f);
    // Open sea: nothing at or under 0.20, all of it at or over 0.70.
    LW_CHECK_NEAR(ColdSeaWeight(0.0f, 0, mp), 0.0f, 1e-6f);
    LW_CHECK_NEAR(ColdSeaWeight(0.20f, 0, mp), 0.0f, 1e-6f);
    LW_CHECK_NEAR(ColdSeaWeight(0.45f, 0, mp), 0.5f, 1e-5f);
    LW_CHECK_NEAR(ColdSeaWeight(0.70f, 0, mp), 1.0f, 1e-6f);
    LW_CHECK_NEAR(ColdSeaWeight(1.0f, 0, mp), 1.0f, 1e-6f);
    LW_CHECK_NEAR(ColdSeaWeight(std::numeric_limits<float>::quiet_NaN(), 0, mp), 0.0f, 1e-6f);
    // Ice placed near: a line from none to 24 pieces; the larger weight wins.
    LW_CHECK_NEAR(ColdSeaWeight(0.0f, 12, mp), 0.5f, 1e-6f);
    LW_CHECK_NEAR(ColdSeaWeight(0.0f, 48, mp), 1.0f, 1e-6f);
    LW_CHECK_NEAR(ColdSeaWeight(0.45f, 6, mp), 0.5f, 1e-5f);
    LW_CHECK_NEAR(ColdSeaWeight(0.30f, 18, mp), 0.75f, 1e-5f);
    LW_CHECK_NEAR(ColdSeaWeight(0.0f, -3, mp), 0.0f, 1e-6f);
    // The pull: half way at half weight; a colder place keeps its cold.
    LW_CHECK_NEAR(ColdSeaCold(10.0f, 0.5f, mp), -10.0f, 1e-4f);
    LW_CHECK_NEAR(ColdSeaCold(10.0f, 1.0f, mp), -30.0f, 1e-4f);
    LW_CHECK_NEAR(ColdSeaCold(-35.0f, 1.0f, mp), -35.0f, 1e-6f);
    LW_CHECK_NEAR(ColdSeaCold(10.0f, 0.0f, mp), 10.0f, 1e-6f);
    // A degenerate span is a switch at the full share.
    MapperParams flat = mp;
    flat.mar_aberto_inicio = 0.5f;
    flat.mar_aberto_cheio = 0.5f;
    LW_CHECK_NEAR(ColdSeaWeight(0.49f, 0, flat), 0.0f, 1e-6f);
    LW_CHECK_NEAR(ColdSeaWeight(0.5f, 0, flat), 1.0f, 1e-6f);
}

LW_TEST(mar_gelado_interior_untouched)
{
    const Point& jetty = Find("Volkihar Icewater Jetty");
    ActorThermalState state;
    CellTemperatureState cells;
    Harvest h = ClearNoon(jetty, true, true);
    h.cell.interior = true;
    const Assembled in = Assemble(h, state, cells, 3.0f, MapperParams{}, ThermalParams{});
    LW_CHECK_NEAR(in.input.ambient_temp, in.cell.ambient_temp, 1e-4f);
}

// D194: the criterion of the cold-sea fix, by band and order, one check per
// line of it.
LW_TEST(mar_gelado_order_holds)
{
    const float tomb = After(Find("Ysgramor's Tomb"));
    // (1) The Icewater Jetty and the Eastmarch north coast in the cold group:
    // at most as warm as Ysgramor's Tomb - and they were not in 0.2.33.
    LW_CHECK(After(Find("Volkihar Icewater Jetty")) <= tomb);
    LW_CHECK(After(Find("Eastmarch north coast (Winter War)")) <= tomb);
    LW_CHECK(Was033(Find("Volkihar Icewater Jetty")) > tomb);
    LW_CHECK(Was033(Find("Eastmarch north coast (Winter War)")) > tomb);

    // (2) Solitude city warmer than the Embassy, Volkihar and the Jetty, and
    // where it was (14.1).
    const float solitude = After(Find("Solitude city"));
    LW_CHECK(solitude > After(Find("Thalmor Embassy")));
    LW_CHECK(solitude > After(Find("Castle Volkihar")));
    LW_CHECK(solitude > After(Find("Volkihar Icewater Jetty")));
    LW_CHECK_NEAR(solitude, Was033(Find("Solitude city")), 0.05f);

    // (3) Morthal in the middle third between Solitude city and Dawnstar.
    const float dawnstar = After(Find("Dawnstar"));
    const float morthal = After(Find("Morthal"));
    const float span = solitude - dawnstar;
    LW_CHECK(morthal <= solitude - span / 3.0f);
    LW_CHECK(morthal >= solitude - 2.0f * span / 3.0f);

    // (4) The Eastmarch hot springs warmer than the north coast and than open
    // Winterhold.
    for (const char* spring : { "Eastmarch hot springs (Steamcrag)", "Eastmarch hot springs (Darkwater)" }) {
        const float warm = After(Find(spring));
        for (const char* cold : { "Eastmarch north coast (Winter War)", "Eastmarch north coast (Stormcloak camp)", "Winterhold open (Saarthal)",
                 "Winterhold open (Hob's Fall)", "Winterhold open (Imperial camp)", "Winterhold town" }) {
            LW_CHECK(warm > After(Find(cold)));
        }
    }

    // (5) Windhelm city and open Winterhold stay at -39 (T164).
    for (const char* frozen : { "Windhelm city", "Winterhold open (Saarthal)", "Winterhold open (Hob's Fall)", "Winterhold open (Imperial camp)" }) {
        LW_CHECK_NEAR(After(Find(frozen)), -39.0f, 0.05f);
    }

    // (6) The south unchanged.
    for (const char* south : { "Whiterun", "Riften", "Falkreath", "Markarth" }) {
        LW_CHECK_NEAR(After(Find(south)), Was033(Find(south)), 1e-4f);
    }
}
