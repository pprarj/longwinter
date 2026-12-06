#include "TestFramework.h"

#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/ExternalFire.h"
#include "Mapper/ExternalTent.h"

#include <algorithm>
#include <cstdio>
#include <utility>

namespace
{
    namespace M = Longwinter::Mapper;
    namespace T = Longwinter::Engine::Thermal;
    namespace A = Longwinter::Apply;

    M::Assembled Assemble(const M::Harvest& source, const M::ActorThermalState& state = {},
        const M::MapperParams& mapper = {})
    {
        M::CellTemperatureState cells;
        return M::Assemble(source, state, cells, 3.0f, mapper, {});
    }

    M::Harvest Snow()
    {
        M::Harvest harvest;
        harvest.cell.weather_snow = true;
        harvest.cell.weather_wind_speed = 0.8f;
        harvest.cell.has_region_weather = true;
        harvest.cell.region_snow_share = 1.0f;
        return harvest;
    }
}

LW_TEST(ExternalFire_UsesOnlyEnabledProvidersBurningForms)
{
    const auto has = [](std::span<const M::ExternalFireBase> bases, std::uint32_t form) {
        return std::ranges::find(bases, form, &M::ExternalFireBase::local_id) != bases.end();
    };
    const auto campfire = M::ExternalFireBases(M::ExternalCamp::Campfire, 16);
    const auto wayfarer = M::ExternalFireBases(M::ExternalCamp::Wayfarer, 18);
    LW_CHECK_EQ(campfire.size(), 11U);
    LW_CHECK_EQ(wayfarer.size(), 1U);
    for (const auto id : { 0x032333, 0x032334, 0x05C8D6, 0x0328A6, 0x0328A8, 0x05C8D8,
                           0x0328B9, 0x040013, 0x033E67, 0x033E69, 0x06ABB2 }) {
        LW_CHECK(has(campfire, id));
        LW_CHECK(!has(wayfarer, id));
    }
    LW_CHECK(has(wayfarer, 0x6E));
    LW_CHECK(!has(campfire, 0x6E));
    for (const auto id : { 0x0328BA, 0x033E6A, 0x06ABB3, 0x041B48, 0x025BBD,
                           0x02EE00, 0x056204, 0x02D03B, 0x0AF8BA, 0x0C12F6 }) {
        LW_CHECK(!has(campfire, id)); // unlit, embers, light, preview, FX, candle
    }
    for (const auto id : { 0x0823, 0x086B, 0x006D, 0x086E, 0x0820, 0x035F49, 0x0C12F6 }) {
        LW_CHECK(!has(wayfarer, id)); // pit, smoke, cookbox, marker, activation, fallback, candle
    }
    LW_CHECK(M::ExternalFireBases(M::ExternalCamp::Campfire, 0).empty());
    LW_CHECK(M::ExternalFireBases(M::ExternalCamp::Wayfarer, 0).empty());
    // With no mod state cached, a lit ref restored with the save is accepted.
    LW_CHECK(M::ExternalCampRefIsLive(true, true, false, false));
    LW_CHECK(!M::ExternalCampRefIsLive(true, true, true, false));  // same burning base after quenching
    LW_CHECK(!M::ExternalCampRefIsLive(true, true, false, true));  // packed
    LW_CHECK(!M::ExternalCampRefIsLive(true, false, false, false)); // unloaded
    LW_CHECK(!M::ExternalCampRefIsLive(false, true, false, false)); // holding-cell ref
}

LW_TEST(ExternalFire_MergesFuelReplacementButKeepsRealFires)
{
    std::vector<M::ExternalFire> fires;
    const M::ExternalFire crackling{ M::ExternalCamp::Campfire, 1, { 0, 0, 12 }, { M::HeatTier::Medium, 140 } };
    const M::ExternalFire roaring{ M::ExternalCamp::Campfire, 2, { 3, 1, 12 }, { M::HeatTier::Large, 139 } };
    const M::ExternalFire wayfarer{ M::ExternalCamp::Wayfarer, 3, { 3, 1, 12 }, { M::HeatTier::Medium, 139 } };
    M::AddExternalFire(fires, crackling);
    M::AddExternalFire(fires, crackling);
    M::AddExternalFire(fires, roaring);
    LW_CHECK_EQ(fires.size(), 1U);
    LW_CHECK_EQ(fires.front().ref, roaring.ref);
    M::AddExternalFire(fires, wayfarer);
    LW_CHECK_EQ(fires.size(), 2U);
    M::AddExternalFire(fires, { M::ExternalCamp::Campfire, 4, { 0, 70, 12 }, { M::HeatTier::Small, 150 } });
    LW_CHECK_EQ(fires.size(), 3U);
}

LW_TEST(ExternalFire_HereAndBodyShareHeatAndLocalCanvas)
{
    const M::ActorThermalState state{ .body_temp = -20.0f };
    const auto outside_harvest = Snow();
    const auto open = Assemble(outside_harvest, state);
    for (const auto [camp, material] : { std::pair{ M::ExternalCamp::Campfire, M::ShelterMaterial::Forrada },
                                       std::pair{ M::ExternalCamp::Wayfarer, M::ShelterMaterial::Encerada } }) {
        auto under_canvas = outside_harvest;
        under_canvas.external_cold_tent = { M::ShelterGrade::Especial, material };
        const auto canvas_off = Assemble(under_canvas, state);
        const auto fire = M::ExternalFireBases(camp, 1).back();
        under_canvas.external_fires.push_back({ fire.tier, 210.0f });
        const auto canvas_on = Assemble(under_canvas, state);
        under_canvas.external_cold_tent = {};
        const auto outside_on = Assemble(under_canvas, state); // same fire distance
        const float received = T::EnvironmentalFireHeat(canvas_on.input, {});
        LW_CHECK(received > 0.0f);
        LW_CHECK_EQ(received, T::EnvironmentalFireHeat(outside_on.input, {}));
        LW_CHECK_EQ(T::EnvironmentalFireHeat(canvas_off.input, {}), 0.0f);
        LW_CHECK_EQ(outside_on.thermometer_outdoor, canvas_on.thermometer_outdoor);
        LW_CHECK_EQ(outside_on.thermometer_ambient, outside_on.thermometer_outdoor);
        LW_CHECK(canvas_off.thermometer_ambient > open.thermometer_ambient);
        LW_CHECK_NEAR(canvas_on.thermometer_ambient - canvas_off.thermometer_ambient, received, 0.02f);
        LW_CHECK(canvas_on.thermometer_ambient > outside_on.thermometer_ambient);
        LW_CHECK(outside_on.thermometer_ambient > open.thermometer_ambient);
        LW_CHECK_EQ(canvas_on.input.ambient_temp, canvas_off.input.ambient_temp);
        LW_CHECK_EQ(canvas_on.wet.wetness, canvas_off.wet.wetness);
        LW_CHECK_EQ(canvas_on.wet.evaporation, canvas_off.wet.evaporation);
        LW_CHECK_EQ(canvas_on.wet.drying, canvas_off.wet.drying);
        LW_CHECK(canvas_on.input.heat_sources.empty()); // ordinary heat/XP context
        LW_CHECK_EQ(canvas_on.input.external_fire_sources.size(), 1U);
        LW_CHECK(canvas_on.input.open_sky);
        const auto body_total = T::EffectiveEnvironment(canvas_on.input, {});
        const auto body_off = T::EffectiveEnvironment(canvas_off.input, {});
        LW_CHECK_NEAR(body_total - body_off, received, 0.02f);
        A::ReadingInput player;
        player.place = canvas_on.thermometer_ambient;
        player.fire_heat = received;
        LW_CHECK(A::ReadingLines(player, {}, {})[5] != "No fire near.");
        player.fire_heat = 0.0f;
        LW_CHECK(A::ReadingLines(player, {}, {})[5] == "No fire near.");
        std::printf("W.2 local=%06X heat=%.2f here_open=%.2f here_canvas_off=%.2f here_canvas_on=%.2f here_outside_on=%.2f body_gain=%.2f\n",
            fire.local_id, received, open.thermometer_ambient, canvas_off.thermometer_ambient, canvas_on.thermometer_ambient,
            outside_on.thermometer_ambient, body_total - body_off);
    }
}

LW_TEST(ExternalFire_UsesExistingRangeAndFireCeiling)
{
    auto data = Snow();
    const auto control = Assemble(data);
    data.external_fires.push_back({ M::HeatTier::Large, 16.0f * M::kUnitsPerMeter });
    const auto far = Assemble(data);
    LW_CHECK(far.input.external_fire_sources.empty());
    LW_CHECK_EQ(far.thermometer_ambient, control.thermometer_ambient);

    T::ThermalInput hot;
    hot.ambient_temp = 87.0f;
    hot.prev_body_temp = 86.0f;
    auto with_fire = hot;
    with_fire.external_fire_sources.push_back({ M::HeatTierOutput(M::HeatTier::Large, {}), 0.0f });
    with_fire.external_cold_ambient_gain = 50.0f;
    LW_CHECK_EQ(T::EffectiveEnvironment(hot, {}), T::EffectiveEnvironment(with_fire, {}));
    LW_CHECK_EQ(T::Tick(hot, {}).body_temp, T::Tick(with_fire, {}).body_temp);
}

LW_TEST(ExternalFire_StillVisibleWhenTheCanvasAloneReachesNeutral)
{
    auto harvest = Snow();
    M::MapperParams mapper;
    mapper.abrigo_especial.piso = 100.0f;
    harvest.external_cold_tent = { M::ShelterGrade::Especial, M::ShelterMaterial::Forrada };
    const auto off = Assemble(harvest, {}, mapper);
    LW_CHECK_EQ(off.thermometer_ambient, 0.0f);
    harvest.external_fires.push_back({ M::HeatTier::Large, 0.0f });
    const auto on = Assemble(harvest, {}, mapper);
    LW_CHECK_EQ(on.thermometer_ambient, T::ThermalParams{}.teto_fogo);
    std::printf("W.2 neutral_canvas off=%.2f on=%.2f\n", off.thermometer_ambient, on.thermometer_ambient);
}
