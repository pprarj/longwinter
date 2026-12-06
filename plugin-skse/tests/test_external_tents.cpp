#include "TestFramework.h"

#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/CampPlan.h"
#include "Mapper/Contract.h"
#include "Mapper/ExternalTent.h"
#include "Mapper/Rest.h"

#include <cstdio>
#include <sstream>
#include <string_view>
#include <utility>

namespace
{
    namespace M = Longwinter::Mapper;
    namespace T = Longwinter::Engine::Thermal;
    constexpr M::TentAxes identity{ { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } } };
    constexpr std::string_view smallCampfire = "036594 small lined -28 50 -45 -70 45 -70 45 70 -45 70\n";
    constexpr std::string_view smallWayfarer = "00006C small lined -28 50 -32 -65 32 -65 32 65 -32 65\n";
    constexpr M::Shelter largeLined{ M::ShelterGrade::Especial, M::ShelterMaterial::Forrada };
    constexpr M::Shelter smallWaxed{ M::ShelterGrade::Basica, M::ShelterMaterial::Encerada };

    M::Assembled Assemble(M::Harvest harvest, const M::ActorThermalState& state)
    {
        M::CellTemperatureState cells;
        return M::Assemble(harvest, state, cells, 3.0f, {}, {});
    }
}

LW_TEST(ExternalTents_OptionalCataloguesAreIndependentAndStrict)
{
    std::istringstream missing;
    missing.setstate(std::ios::failbit);
    LW_CHECK(M::ReadExternalTents(missing, true)->empty());
    for (const auto text : { smallCampfire, smallWayfarer }) {
        std::istringstream withoutPlugin{ std::string(text) };
        LW_CHECK(M::ReadExternalTents(withoutPlugin, false)->empty());
        std::istringstream enabled{ std::string(text) };
        const auto rows = M::ReadExternalTents(enabled, true);
        LW_CHECK(rows && rows->size() == 1);
        LW_CHECK_EQ(rows->front().local_id, text == smallCampfire ? 0x36594U : 0x6CU);
    }
    std::istringstream both{ std::string(smallCampfire) + std::string(smallWayfarer) };
    LW_CHECK_EQ(M::ReadExternalTents(both, true)->size(), 2U);
    std::istringstream duplicate{ std::string(smallCampfire) + std::string(smallCampfire) };
    LW_CHECK(!M::ReadExternalTents(duplicate, true));
    std::istringstream badPolygon{ "42 large waxed -28 50 0 0 1 1 0 1 1 0\n" };
    LW_CHECK(!M::ReadExternalTents(badPolygon, true));
    std::istringstream truncated{ "42 large waxed -28 50 0 0 1 0 1 \n" };
    LW_CHECK(!M::ReadExternalTents(truncated, true));
    LW_CHECK(M::PreferExternalTent(largeLined, smallWaxed));
    LW_CHECK(!M::PreferExternalTent(smallWaxed, largeLined));
}

LW_TEST(ExternalTents_EntryExitScaleRotationAndMountedState)
{
    for (const auto data : { smallCampfire, smallWayfarer }) {
        std::istringstream in{ std::string(data) };
        const auto entries = M::ReadExternalTents(in, true);
        const auto& tent = entries->front();
        LW_CHECK(M::InsideExternalTent(tent, {0, 0, 0}, identity, 1.0f));
        LW_CHECK(M::InsideExternalTent(tent, {0, 60, 0}, identity, 1.0f));
        LW_CHECK(!M::InsideExternalTent(tent, {0, 75, 0}, identity, 1.0f));
        LW_CHECK(!M::InsideExternalTent(tent, {50, 0, 0}, identity, 1.0f));
        LW_CHECK(!M::InsideExternalTent(tent, {0, 0, 51}, identity, 1.0f));
        LW_CHECK(!M::InsideExternalTent(tent, {0, 0, -29}, identity, 1.0f));
        LW_CHECK(M::InsideExternalTent(tent, {50, 0, 0}, identity, 2.0f));
        LW_CHECK(!M::InsideExternalTent(tent, {0, 60, 0}, identity, 0.75f));
        constexpr M::TentAxes yaw90{ { {0, 1, 0}, {-1, 0, 0}, {0, 0, 1} } };
        LW_CHECK(M::InsideExternalTent(tent, {60, 0, 0}, yaw90, 1.0f));
        LW_CHECK(!M::InsideExternalTent(tent, {0, 60, 0}, yaw90, 1.0f));
        constexpr M::TentAxes pitch30{ { {1, 0, 0}, {0, 0.8660254f, 0.5f}, {0, -0.5f, 0.8660254f} } };
        LW_CHECK(M::InsideExternalTent(tent, {0, 61.96f, 47.32f}, pitch30, 2.0f));
        LW_CHECK(!M::InsideExternalTent(tent, {0, 86.96f, 90.62f}, pitch30, 2.0f));
    }
    // The large cloth tent extends farther toward local -Y. At Skyrim yaw
    // +90 degrees that side lies along world -X, even after rescaling.
    std::istringstream asymmetric{
        "000817 large waxed -28 65 -140 -125 140 -125 180 -90 180 65 140 100 -140 100 -180 65 -180 -90\n" };
    const auto large = M::ReadExternalTents(asymmetric, true);
    constexpr M::TentAxes yaw90{ { {0, 1, 0}, {-1, 0, 0}, {0, 0, 1} } };
    LW_CHECK(M::InsideExternalTent(large->front(), {-224, 0, 0}, yaw90, 2.0f));
    LW_CHECK(!M::InsideExternalTent(large->front(), {224, 0, 0}, yaw90, 2.0f));
    LW_CHECK(M::ExternalCampRefIsLive(true, true, false, false));
    LW_CHECK(!M::ExternalCampRefIsLive(false, true, false, false)); // authored template
    LW_CHECK(!M::ExternalCampRefIsLive(true, false, false, false)); // initially loading
    LW_CHECK(!M::ExternalCampRefIsLive(true, true, true, false));   // packed/hidden
    LW_CHECK(!M::ExternalCampRefIsLive(true, true, false, true));   // removed
}

LW_TEST(ExternalTents_ColdComparableToOwnCanvasAndLeavesOtherPathsAlone)
{
    M::Harvest harvest;
    harvest.cell.weather_snow = true;
    harvest.cell.weather_wind_speed = 0.8f;
    harvest.cell.has_region_weather = true;
    harvest.cell.region_snow_share = 1.0f;
    const M::ActorThermalState state{ .body_temp = -20.0f };
    const auto outdoors = Assemble(harvest, state);
    for (const auto shelter : { smallWaxed, largeLined }) {
        auto covered = harvest;
        covered.external_cold_tent = shelter;
        const auto outside = Assemble(covered, state);
        auto own = harvest;
        own.shelters.push_back({ shelter, 0.0f });
        const auto inside = Assemble(own, state);
        const auto raw = T::EffectiveEnvironment(outdoors.input, {});
        const auto optional = T::EffectiveEnvironment(outside.input, {});
        const auto own_cover = T::EffectiveEnvironment(inside.input, {});
        LW_CHECK(optional > raw);
        LW_CHECK(optional < own_cover);
        // The snow test retains outdoor evaporation. At the same evaporation,
        // the optional cover and the Longwinter cover have the same target.
        auto dry_comparison = outside.input;
        dry_comparison.evaporation = inside.input.evaporation;
        const auto equal_evaporation = T::EffectiveEnvironment(dry_comparison, {});
        LW_CHECK_NEAR(equal_evaporation, own_cover, 0.05f);
        LW_CHECK(outside.shelter.grade == M::ShelterGrade::None); // not an owned camp
        LW_CHECK(outside.input.open_sky == outdoors.input.open_sky);
        LW_CHECK(outside.input.wet_hold_released == outdoors.input.wet_hold_released);
        LW_CHECK_EQ(outside.input.ambient_temp, outdoors.input.ambient_temp);
        LW_CHECK_EQ(outside.input.wind_raw, outdoors.input.wind_raw);
        LW_CHECK_EQ(outside.thermometer_outdoor, outdoors.thermometer_ambient);
        LW_CHECK(outside.thermometer_ambient > outdoors.thermometer_ambient);
        LW_CHECK_EQ(outside.wet.wetting, outdoors.wet.wetting);
        LW_CHECK_EQ(outside.wet.wetness, outdoors.wet.wetness);
        LW_CHECK_EQ(T::HeatReceived(outside.input, {}), T::HeatReceived(outdoors.input, {}));
        const auto tick = T::Tick(outside.input, {});
        LW_CHECK(tick.body_temp > T::Tick(outdoors.input, {}).body_temp);
        auto overlapping = own;
        overlapping.external_cold_tent = largeLined;
        LW_CHECK_EQ(T::EffectiveEnvironment(Assemble(overlapping, state).input, {}), own_cover);
        std::printf("W cold grade=%d open=%.2f optional=%.2f own=%.2f equal_evaporation=%.2f snow_wetting=%.6f\n",
            static_cast<int>(shelter.grade), raw, optional, own_cover, equal_evaporation, outside.wet.wetting);
    }
    M::MountRequest request;
    const auto planned = M::PlanMount(request, {});
    LW_CHECK(!planned.tent && planned.stations.empty());
    LW_CHECK(!M::ResolveCampComfort(harvest.camp_pieces, harvest.conjured, false, {}).in_camp);
}

LW_TEST(ExternalTents_PlayerStatusTracksProtectionWithoutChangingShelteredContract)
{
    namespace A = Longwinter::Apply;
    M::Harvest harvest;
    harvest.cell.weather_snow = true;
    harvest.cell.weather_wind_speed = 0.8f;
    harvest.cell.has_region_weather = true;
    harvest.cell.region_snow_share = 1.0f;
    const M::ActorThermalState state{ .body_temp = -20.0f };

    std::istringstream campfire{ "052A98 large lined -28 65 -170 -110 170 -110 170 100 -170 100\n" };
    std::istringstream wayfarer{ "000818 large waxed -28 65 -180 -125 180 -125 180 100 -180 100\n" };
    constexpr const char* noCover = "Not sheltered: out in the open.";
    constexpr const char* coldCover = "Sheltered from the cold in a tent. Rain and snow still affect you.";
    const auto check = [&](const M::Assembled& sample, bool indoors, bool inField, A::ShelterKind expected,
                           std::string_view header, std::string_view details) {
        A::ReadingInput input;
        input.shelter = M::ReadingShelterOf(sample, indoors, inField);
        const auto contract = M::ContractReadingOf(state.body_temp, T::Stage::ComFrio, sample.shelter.grade);
        LW_CHECK(input.shelter == expected);
        LW_CHECK(std::string_view(A::ShelterStatus(input.shelter, contract.sheltered)) == header);
        LW_CHECK(A::ReadingLines(input, {}, {})[4] == details);
        return contract.sheltered;
    };
    const auto exposed = Assemble(harvest, state);
    LW_CHECK(!check(exposed, false, false, A::ShelterKind::Open, "No", noCover));
    for (auto* catalog : { &campfire, &wayfarer }) {
        const auto compiled = M::ReadExternalTents(*catalog, true);
        const auto& tent = compiled->front();
        for (const auto& [offset, live] : { std::pair{ M::TentPoint{0, 0, 0}, true }, // enter
                                          std::pair{ M::TentPoint{0, 170, 0}, true }, // leave
                                          std::pair{ M::TentPoint{0, 0, 0}, false }, // pack up
                                          std::pair{ M::TentPoint{0, 0, 0}, true } }) { // new sample after load
            const bool inside = M::ExternalCampRefIsLive(true, true, !live, !live) &&
                M::InsideExternalTent(tent, offset, identity, 1.0f);
            harvest.external_cold_tent = inside ? tent.shelter : M::Shelter{};
            const auto sample = Assemble(harvest, state);
            LW_CHECK_EQ(sample.external_cold_cover, inside);
            LW_CHECK_EQ(sample.wet.wetting, exposed.wet.wetting);
            LW_CHECK(!check(sample, false, false, inside ? A::ShelterKind::ExternalColdTent : A::ShelterKind::Open,
                inside ? "Yes (cold protection only)" : "No", inside ? coldCover : noCover));
        }
        const auto covered = Assemble(harvest, state);
        std::printf("W.1 local=%06X cold_relief=%.2f status=%s\n", tent.local_id,
            T::EffectiveEnvironment(covered.input, {}) - T::EffectiveEnvironment(exposed.input, {}),
            A::ShelterStatus(M::ReadingShelterOf(covered, false, false), false));
    }
    harvest.activity.swimming = true;
    LW_CHECK(!check(Assemble(harvest, state), false, false, A::ShelterKind::Open, "No", noCover));
    harvest.activity.swimming = false;
    harvest.cell.interior = true;
    LW_CHECK(!check(Assemble(harvest, state), true, false, A::ShelterKind::Indoors, "No",
        "Sheltered: indoors, out of the wind and the weather."));
    harvest.cell.interior = false;
    harvest.shelters.push_back({ smallWaxed, 0.0f });
    const auto own = Assemble(harvest, state);
    LW_CHECK(!own.external_cold_cover);
    LW_CHECK(check(own, false, false, A::ShelterKind::Tent, "Yes",
        "Sheltered: in a tent, out of the wind and the weather."));
    LW_CHECK(check(own, false, true, A::ShelterKind::Conjured, "Yes",
        "Sheltered: inside a conjured field, out of the wind and the weather."));
}

LW_TEST(ExternalTents_NoExtraProtectionInWaterIndoorsOrOnHotSide)
{
    M::Harvest volcanic;
    volcanic.cell.volcanic_region = true;
    volcanic.cell.has_region_weather = true;
    volcanic.cell.weather_pleasant = true;
    volcanic.cell.game_hour = 13.0f;
    const M::ActorThermalState warm{ .body_temp = 38.0f, .wetness = 0.4f };
    T::ThermalParams tp;
    T::ThermalInput hot;
    hot.ambient_temp = 80.0f;
    hot.wind_raw = -5.0f;
    hot.prev_body_temp = 40.0f;
    auto cover = hot;
    cover.external_cold_ambient_gain = 40.0f;
    cover.external_cold_wind_gain = 5.0f;
    LW_CHECK_EQ(T::EffectiveEnvironment(cover, tp), T::EffectiveEnvironment(hot, tp));
    LW_CHECK_EQ(T::Tick(cover, tp).body_temp, T::Tick(hot, tp).body_temp);
    cover.ambient_temp = -3.0f;
    LW_CHECK_EQ(T::EffectiveEnvironment(cover, tp), 0.0f); // gain stops at neutral

    volcanic.cell.weather_rain = true;
    volcanic.heat.push_back({M::HeatTier::Large, 45.0f});
    const auto outdoor = Assemble(volcanic, warm);
    volcanic.external_cold_tent = largeLined;
    const auto indoors = Assemble(volcanic, warm);
    LW_CHECK_EQ(indoors.wet.wetness, outdoor.wet.wetness);
    LW_CHECK_EQ(indoors.wet.evaporation, outdoor.wet.evaporation);
    LW_CHECK_EQ(indoors.water_share, outdoor.water_share);
    LW_CHECK(T::SumHeatSources(outdoor.input.heat_sources, tp) > 0.0f);
    LW_CHECK_EQ(T::SumHeatSources(indoors.input.heat_sources, tp), T::SumHeatSources(outdoor.input.heat_sources, tp));
    LW_CHECK_EQ(indoors.thermometer_ambient, outdoor.thermometer_ambient);
    volcanic.cell.interior = true;
    LW_CHECK_EQ(Assemble(volcanic, warm).input.external_cold_ambient_gain, 0.0f);
    volcanic.cell.interior = false;
    volcanic.activity.swimming = true;
    const auto swimming = Assemble(volcanic, warm);
    LW_CHECK_EQ(swimming.input.external_cold_ambient_gain, 0.0f);
    LW_CHECK_EQ(swimming.input.external_cold_wind_gain, 0.0f);
}
