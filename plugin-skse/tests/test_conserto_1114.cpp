// test_conserto_1114.cpp
// Longwinter - conserto da rodada 2026-11-14 (D183-D191), the pure half:
// the thermal state read back from the save (D183), standing water by depth
// (D184), the places closed to a rescue (D185), the colder northern coast
// (D186), the single-use kit first (D188) and the fire at each tent's
// entrance (D191). The engine half - the globals, the depth read, the
// faction check, the menus - is the game's (T161-T168).

#include "TestFramework.h"

#include "Apply/Faint.h"
#include "Mapper/Assemble.h"
#include "Mapper/Body.h"
#include "Mapper/CampPlan.h"
#include "Mapper/CellClimate.h"
#include "Mapper/MapperParams.h"

#include <cmath>
#include <limits>

using namespace Longwinter;
using namespace Longwinter::Mapper;

namespace
{
    constexpr float kDt = 3.0f;
    const MapperParams kParams{};

    WetnessEnvironment Standing(float depth_m)
    {
        WetnessEnvironment env;
        env.ambient_temp = 5.0f;
        env.air_temp = 5.0f;
        env.water_depth_m = depth_m;
        return env;
    }

    // Seconds of standing in `depth_m` until the clothing stops rising.
    float SoakAfter(float depth_m, float seconds)
    {
        float wet = 0.0f;
        for (float t = 0.0f; t < seconds; t += kDt) {
            wet = StepWetness(wet, 0.0f, Standing(depth_m), kDt, kParams);
        }
        return wet;
    }
}

// --- D183: the thermal state from the save ---

LW_TEST(conserto_1114_restore_thermal_clamps)
{
    const RestoredThermal kept = RestoreThermal(-42.5f, 0.6f, 120.0f, 600.0f);
    LW_CHECK_NEAR(kept.body_temp, -42.5f, 1e-6f);
    LW_CHECK_NEAR(kept.wetness, 0.6f, 1e-6f);
    LW_CHECK_NEAR(kept.rain_seconds, 120.0f, 1e-6f);

    const RestoredThermal wild = RestoreThermal(-500.0f, 3.0f, 9999.0f, 600.0f);
    LW_CHECK_NEAR(wild.body_temp, -100.0f, 1e-6f);
    LW_CHECK_NEAR(wild.wetness, 1.0f, 1e-6f);
    LW_CHECK_NEAR(wild.rain_seconds, 600.0f, 1e-6f);

    const float nan = std::numeric_limits<float>::quiet_NaN();
    const RestoredThermal broken = RestoreThermal(nan, nan, -5.0f, nan);
    LW_CHECK_NEAR(broken.body_temp, 0.0f, 1e-6f);
    LW_CHECK_NEAR(broken.wetness, 0.0f, 1e-6f);
    LW_CHECK_NEAR(broken.rain_seconds, 0.0f, 1e-6f);

    // A new game, and a save from before 0.2.32: the plugin's 0 in all three.
    const RestoredThermal fresh = RestoreThermal(0.0f, 0.0f, 0.0f, 600.0f);
    LW_CHECK_NEAR(fresh.body_temp, 0.0f, 1e-6f);
    LW_CHECK_NEAR(fresh.wetness, 0.0f, 1e-6f);
}

// --- D184: standing water by depth ---

LW_TEST(conserto_1114_water_bands)
{
    LW_CHECK(WaterBandOf(0.0f, kParams) == WaterBand::Nenhuma);
    LW_CHECK(WaterBandOf(0.02f, kParams) == WaterBand::Nenhuma);
    LW_CHECK(WaterBandOf(0.10f, kParams) == WaterBand::Pes);
    LW_CHECK(WaterBandOf(0.50f, kParams) == WaterBand::Pernas);   // the knee
    LW_CHECK(WaterBandOf(1.00f, kParams) == WaterBand::Tronco);   // the waist
    LW_CHECK(WaterBandOf(1.30f, kParams) == WaterBand::Tronco);   // the chest
    LW_CHECK(WaterBandOf(1.80f, kParams) == WaterBand::Cabeca);
    LW_CHECK(WaterBandOf(std::numeric_limits<float>::quiet_NaN(), kParams) == WaterBand::Nenhuma);
}

LW_TEST(conserto_1114_water_rises_slowly_to_the_band_ceiling)
{
    // One tick in knee-deep water: the band's rate, not a soak.
    const WetnessStep first = StepWetnessDetailed(0.0f, 0.0f, Standing(0.5f), kDt, kParams);
    LW_CHECK(first.water_band == WaterBand::Pernas);
    LW_CHECK_NEAR(first.wetness, kParams.agua_pernas_taxa * kDt, 1e-6f);
    LW_CHECK_NEAR(first.water_wetting, kParams.agua_pernas_taxa, 1e-6f);
    LW_CHECK(first.evaporation > 0.0f);

    // Long enough, each band stops at its own ceiling - in steps.
    const float feet = SoakAfter(0.10f, 300.0f);
    const float knee = SoakAfter(0.50f, 300.0f);
    const float waist = SoakAfter(1.00f, 300.0f);
    const float head = SoakAfter(1.80f, 300.0f);
    LW_CHECK_NEAR(feet, kParams.agua_pes_teto, 1e-5f);
    LW_CHECK_NEAR(knee, kParams.agua_pernas_teto, 1e-5f);
    LW_CHECK_NEAR(waist, kParams.agua_tronco_teto, 1e-5f);
    LW_CHECK_NEAR(head, kParams.agua_cabeca_teto, 1e-5f);
    LW_CHECK(feet < knee && knee < waist && waist < head);

    // At the ceiling it holds: no rate, and the air does not dry it below.
    const WetnessStep held = StepWetnessDetailed(knee, 0.0f, Standing(0.5f), kDt, kParams);
    LW_CHECK_NEAR(held.wetness, kParams.agua_pernas_teto, 1e-5f);
    LW_CHECK_NEAR(held.water_wetting, 0.0f, 1e-9f);

    // Wetter than the band (out of a swim): it dries as before.
    const WetnessStep drying = StepWetnessDetailed(0.9f, 0.0f, Standing(0.5f), kDt, kParams);
    LW_CHECK(drying.wetness < 0.9f);
    LW_CHECK(drying.wetness > kParams.agua_pernas_teto);
}

LW_TEST(conserto_1114_swimming_still_soaks_and_dry_land_is_unchanged)
{
    WetnessEnvironment swim = Standing(0.5f);
    swim.swimming = true;
    LW_CHECK_NEAR(StepWetness(0.0f, 0.0f, swim, kDt, kParams), 1.0f, 1e-6f);

    // No water: exactly the D160 balance (the rain unchanged).
    WetnessEnvironment rain;
    rain.exposed_rain = true;
    rain.ambient_temp = 5.0f;
    const WetnessStep step = StepWetnessDetailed(0.0f, 0.0f, rain, kDt, kParams);
    LW_CHECK(step.water_band == WaterBand::Nenhuma);
    LW_CHECK_NEAR(step.wetness, kParams.molhar_chuva * kDt, 1e-6f);
}

// --- D185: the places closed to a rescue ---

LW_TEST(conserto_1114_closed_places_parse)
{
    const Apply::ConsequenceParams params;
    const Apply::ClosedPlaceList list = Apply::ParseClosedPlaces(params.resgate_lugares_fechados);
    LW_CHECK_EQ(list.rejected, 0);
    LW_CHECK_EQ(list.places.size(), std::size_t{ 10 });
    LW_CHECK(list.places[0].place.plugin == "Skyrim.esm");
    LW_CHECK_EQ(list.places[0].place.local_id, 0x076F3Au); // WinterholdCollegeLocation
    LW_CHECK_EQ(list.places[0].key.local_id, 0x01F259u);   // CollegeofWinterholdFaction
    LW_CHECK_EQ(list.places[0].stage, -1);

    const auto quest = Apply::ParseClosedPlaces(" Skyrim.esm|076F3A > Skyrim.esm|01F7F7 @ 20 ,, ");
    LW_CHECK_EQ(quest.rejected, 0);
    LW_CHECK_EQ(quest.places.size(), std::size_t{ 1 });
    LW_CHECK_EQ(quest.places[0].stage, 20);

    LW_CHECK_EQ(Apply::ParseClosedPlaces("").places.size(), std::size_t{ 0 });
    // D193: a place alone is a keyless entry, not a rejection.
    const auto keyless = Apply::ParseClosedPlaces("Skyrim.esm|076F3A");
    LW_CHECK_EQ(keyless.rejected, 0);
    LW_CHECK_EQ(keyless.places.size(), std::size_t{ 1 });
    LW_CHECK(!keyless.places[0].has_key);
    LW_CHECK(list.places[0].has_key);
    LW_CHECK(!list.places[6].has_key); // the homestead keyword
    LW_CHECK_EQ(list.places[6].place.local_id, 0x004D57u);
    LW_CHECK_EQ(list.places[7].stage, 100);
    LW_CHECK_EQ(Apply::ParseClosedPlaces("nothing").rejected, 1);
    LW_CHECK_EQ(Apply::ParseClosedPlaces("Skyrim.esm|076F3A>nothing").rejected, 1);
    LW_CHECK_EQ(Apply::ParseClosedPlaces("Skyrim.esm|076F3A>Skyrim.esm|01F259@x").rejected, 1);
}

// --- D186: the northern coast ---

LW_TEST(conserto_1114_coast_factor)
{
    // D192 replaced the latitude coast with the snowy ground; its floor
    // keeps the D186 value: all-snow ground holds the place at -39.
    LW_CHECK_NEAR(kParams.neve_chao_teto, -39.0f, 1e-6f);
    LW_CHECK_NEAR(GroundSnowCold(5.0f, 1.0f, kParams), -39.0f, 1e-3f);
}

// --- D188: the single-use kit first ---

LW_TEST(conserto_1114_single_use_station_first)
{
    MountRequest request;
    request.kits.push_back({ 0x840, 0, 1 }); // alchemy, permanent
    request.kits.push_back({ 0x841, 0, 1 }); // alchemy, single-use
    // D240 (Fase 12 A): a field station goes up by a tent; Fase 12 F (D351):
    // the medium one, the small takes no alchemy table.
    request.kits.push_back({ 0x832, 0, 1 });
    const auto plan = PlanMount(request, kParams);
    LW_CHECK_EQ(plan.stations.size(), std::size_t{ 1 });
    LW_CHECK(!plan.stations.empty() && plan.stations[0].entry && !plan.stations[0].entry->permanent);

    // The permanent kit used from the inventory: the single-use one is spent.
    request.chosen_kit = 0x840;
    request.camp_nearby = true; // D240: the kit used goes up alone, by the pitched tent
    const auto chosen = PlanMount(request, kParams);
    LW_CHECK_EQ(chosen.stations.size(), std::size_t{ 1 });
    LW_CHECK(chosen.stations[0].entry && !chosen.stations[0].entry->permanent);
    LW_CHECK(chosen.chosen_used);

    // Only the permanent one: it is used.
    MountRequest only;
    only.kits.push_back({ 0x840, 0, 1 });
    only.kits.push_back({ 0x832, 0, 1 }); // D351: the medium tent
    const auto kept = PlanMount(only, kParams);
    LW_CHECK_EQ(kept.stations.size(), std::size_t{ 1 });
    LW_CHECK(!kept.stations.empty() && kept.stations[0].entry && kept.stations[0].entry->permanent);
}

// --- D191: the fire at each tent's entrance ---

LW_TEST(conserto_1114_fire_at_the_entrance)
{
    for (const auto& entry : CampCatalog()) {
        if (entry.kind != CampPieceKind::Tent) {
            LW_CHECK_NEAR(entry.entrance_degrees, 0.0f, 1e-6f);
            continue;
        }
        MountRequest request;
        request.kits.push_back({ entry.kit_local, 0, 1 });
        request.kits.push_back({ 0x845, 0, 1 }); // a station beside the tent (D272: the tanning rack; the table goes inside)
        const auto plan = PlanMount(request, kParams);
        LW_CHECK(plan.tent && plan.tent->entry == &entry);
        const float heading = 0.3f;
        const SiteAnchor anchor{ 100.0f, 200.0f, heading };
        const float entrance = heading + entry.entrance_degrees / 57.2957795f;
        LW_CHECK_NEAR(EntranceHeading(heading, plan), entrance, 1e-5f);
        for (const auto& piece : LayoutCamp(anchor, plan, kParams)) {
            const float dx = piece.x - anchor.x;
            const float dy = piece.y - anchor.y;
            const float ahead = dx * std::sin(entrance) + dy * std::cos(entrance);
            const float aside = dx * std::cos(entrance) - dy * std::sin(entrance);
            if (piece.role == LaidRole::Campfire) {
                LW_CHECK(ahead > 0.0f);                 // in front of the entrance
                LW_CHECK_NEAR(aside, 0.0f, 0.01f);
            } else if (piece.role == LaidRole::Station) {
                LW_CHECK(aside > 0.0f);
                LW_CHECK(ahead > 0.0f);
            }
        }
    }
    // The large tent (Especial) opens to its local -X.
    bool especial = false;
    for (const auto& entry : CampCatalog()) {
        if (entry.kind == CampPieceKind::Tent && entry.grade == ShelterGrade::Especial) {
            // Fase 12 C (D244): every tent is the Nordic one now, open to +Y.
            LW_CHECK_NEAR(entry.entrance_degrees, 0.0f, 1e-6f);
            especial = true;
        }
    }
    LW_CHECK(especial);
    // No tent: the camp's heading.
    LW_CHECK_NEAR(EntranceHeading(0.7f, MountPlan{}), 0.7f, 1e-6f);
}
