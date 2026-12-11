// test_conserto_1113.cpp
// Longwinter - conserto da rodada 2026-11-13 (D179): is it raining on the
// player?
//
// The records below are the ones measured on the DEV load order (houseCARL,
// 241 WTHR winners, NAT + Cathedral + Helios). The 11-13 run walked in rain
// with w_rain=0 on every TICK line; the cases that read the flag alone are
// the ones that failed there.

#include "TestFramework.h"

#include "Apply/Thermometer.h"
#include "Apply/Visual.h"
#include "Mapper/KeyNames.h"
#include "Mapper/SettingsCatalog.h"
#include "Mapper/SliderEdit.h"
#include "Mapper/Weather.h"

#include <set>
#include <string>

#include <limits>

using namespace Longwinter::Mapper;

namespace
{
    WeatherSample Weather(std::uint32_t id, std::uint8_t flags)
    {
        WeatherSample w;
        w.present = true;
        w.form_id = id;
        w.flags = flags;
        w.begin_fade_in = 0.5f;
        w.end_fade_out = 0.5f;
        return w;
    }

    WeatherSample WithParticles(WeatherSample w, bool rain, float density)
    {
        w.has_particles = true;
        w.particle_rain = rain;
        w.particle_density = density;
        return w;
    }

    // RainCloudy_DLC2 (0401D760), NAT-CS.ENB wins it as Cloudy with the
    // vanilla RainParticles (023C48, density 15).
    WeatherSample RainCloudyDlc2() { return WithParticles(Weather(0x0401D760, kWeatherCloudy), true, 15.0f); }
    // Cathedral_Rain_Medium: Rainy, rain particles of density 2.
    WeatherSample CathedralRain() { return WithParticles(Weather(0x0A000801, kWeatherRainy), true, 2.0f); }
    // Helios_*Rain* (FE049A74): Pleasant, no particle record, rain only in sound.
    WeatherSample HeliosRain() { return Weather(0xFE049A74, kWeatherPleasant); }
    // NAT_RainParticlesDummy: Rain type, density 1, on a dry weather.
    WeatherSample NatDummy() { return WithParticles(Weather(0x0B000900, kWeatherPleasant), true, 1.0f); }
    // A Snow-type particle that is ash or stardust, without the Snow flag.
    WeatherSample Ash() { return WithParticles(Weather(0x0B000901, kWeatherCloudy), false, 8.0f); }
    // A vanilla snow storm: Snow flag, Snow-type particles.
    WeatherSample SnowStorm() { return WithParticles(Weather(0x000C8220, kWeatherSnow), false, 10.0f); }
    WeatherSample Clear() { return Weather(0x0000081A, kWeatherPleasant); }
}

LW_TEST(conserto1113_rain_without_flag_counts_by_particles)
{
    const auto fall = ReadPrecipitation(RainCloudyDlc2(), WeatherSample{}, 1.0f);
    LW_CHECK(fall.rain);
    LW_CHECK(!fall.snow);
    LW_CHECK(fall.source == FallSource::Current);
}

LW_TEST(conserto1113_rainy_flag_still_rains)
{
    const auto fall = ReadPrecipitation(CathedralRain(), WeatherSample{}, 1.0f);
    LW_CHECK(fall.rain);
}

LW_TEST(conserto1113_rainy_flag_without_particles_rains)
{
    const auto fall = ReadPrecipitation(Weather(0x10, kWeatherRainy), WeatherSample{}, 1.0f);
    LW_CHECK(fall.rain);
}

LW_TEST(conserto1113_density_threshold_is_two)
{
    LW_CHECK(FallOf(CathedralRain()).rain);
    LW_CHECK(!FallOf(WithParticles(Weather(0x11, kWeatherCloudy), true, 1.99f)).rain);
    LW_CHECK(FallOf(WithParticles(Weather(0x11, kWeatherCloudy), true, 2.0f)).rain);
}

LW_TEST(conserto1113_helios_sound_only_rain_is_dry)
{
    const auto fall = ReadPrecipitation(HeliosRain(), WeatherSample{}, 1.0f);
    LW_CHECK(!fall.rain);
    LW_CHECK(!fall.snow);
    LW_CHECK(fall.pleasant);
    LW_CHECK(fall.source == FallSource::None);
}

LW_TEST(conserto1113_nat_dummy_particles_are_dry)
{
    const auto fall = ReadPrecipitation(NatDummy(), WeatherSample{}, 1.0f);
    LW_CHECK(!fall.rain);
}

LW_TEST(conserto1113_snow_type_particles_without_flag_are_dry)
{
    const auto fall = ReadPrecipitation(Ash(), WeatherSample{}, 1.0f);
    LW_CHECK(!fall.rain);
    LW_CHECK(!fall.snow);
}

LW_TEST(conserto1113_snow_flag_snows_and_never_rains)
{
    const auto fall = ReadPrecipitation(SnowStorm(), WeatherSample{}, 1.0f);
    LW_CHECK(fall.snow);
    LW_CHECK(!fall.rain);
    // A weather marked Snow that carries rain particles is still snow.
    LW_CHECK(!FallOf(WithParticles(Weather(0x12, kWeatherSnow), true, 10.0f)).rain);
}

LW_TEST(conserto1113_absent_weather_is_dry)
{
    const auto fall = ReadPrecipitation(WeatherSample{}, WeatherSample{}, 1.0f);
    LW_CHECK(!fall.rain);
    LW_CHECK(!fall.snow);
    LW_CHECK(!fall.pleasant);
}

LW_TEST(conserto1113_incoming_rain_waits_for_its_fade_in)
{
    // Clear -> rain, fade-in at 0.5 of the transition.
    LW_CHECK(!ReadPrecipitation(RainCloudyDlc2(), Clear(), 0.30f).rain);
    const auto fall = ReadPrecipitation(RainCloudyDlc2(), Clear(), 0.60f);
    LW_CHECK(fall.rain);
    LW_CHECK(fall.source == FallSource::Current);
}

LW_TEST(conserto1113_outgoing_rain_lasts_until_its_fade_out)
{
    // Rain -> clear, fade-out at 0.5 of the transition.
    const auto early = ReadPrecipitation(Clear(), RainCloudyDlc2(), 0.30f);
    LW_CHECK(early.rain);
    LW_CHECK(early.source == FallSource::Last);
    LW_CHECK(!ReadPrecipitation(Clear(), RainCloudyDlc2(), 0.70f).rain);
}

LW_TEST(conserto1113_rain_to_snow_overlap_is_both)
{
    // Snow fades in at 0.3, the rain fades out at 0.5: both fall at 0.4.
    WeatherSample snow = SnowStorm();
    snow.begin_fade_in = 0.3f;
    const auto fall = ReadPrecipitation(snow, CathedralRain(), 0.40f);
    LW_CHECK(fall.rain);
    LW_CHECK(fall.snow);
    LW_CHECK(fall.source == FallSource::Both);
}

LW_TEST(conserto1113_same_weather_is_not_a_transition)
{
    // Last == current with pct < 1 (the sky reports this right after load):
    // the current weather counts in full, no fade-in wait.
    const auto fall = ReadPrecipitation(RainCloudyDlc2(), RainCloudyDlc2(), 0.10f);
    LW_CHECK(fall.rain);
    LW_CHECK(fall.source == FallSource::Current);
}

LW_TEST(conserto1113_bad_pct_reads_as_settled)
{
    LW_CHECK(ReadPrecipitation(RainCloudyDlc2(), Clear(), std::numeric_limits<float>::quiet_NaN()).rain);
    LW_CHECK(!ReadPrecipitation(Clear(), RainCloudyDlc2(), 2.0f).rain);
    LW_CHECK(!ReadPrecipitation(RainCloudyDlc2(), Clear(), -1.0f).rain);
}

// --- The settings menu ----------------------------------------------------

LW_TEST(SmfSliders_IntegersAdvanceByOneAndSaturate)
{
    LW_CHECK(StepSlider(10, -5, 20, -1) == 9);
    LW_CHECK(StepSlider(10, -5, 20, 1) == 11);
    LW_CHECK(StepSlider(-5, -5, 20, -1) == -5);
    LW_CHECK(StepSlider(20, -5, 20, 1) == 20);
    constexpr auto max = std::numeric_limits<int>::max();
    LW_CHECK(StepSlider(max - 1, 0, max, 1) == max);
    LW_CHECK(StepSlider(max, 0, max, 1) == max);
}

LW_TEST(SmfSliders_DecimalsUseDisplayedPrecision)
{
    LW_CHECK_NEAR(StepSlider(42.0f, 0.0f, 100.0f, 1, 1), 42.1f, 1e-5);
    LW_CHECK_NEAR(StepSlider(0.52f, 0.0f, 1.0f, 2, -1), 0.51f, 1e-6);
    LW_CHECK_NEAR(StepSlider(0.524f, 0.0f, 1.0f, 2, 1), 0.53f, 1e-6);
    LW_CHECK_NEAR(StepSlider(-0.12f, -1.0f, 1.0f, 2, -1), -0.13f, 1e-6);
    LW_CHECK_NEAR(StepSlider(30.0f, 0.0f, 900.0f, 0, 1), 31.0f, 1e-6);
    LW_CHECK(StepSlider(0.999f, 0.0f, 1.0f, 2, 1) == 0.999f);
    LW_CHECK(StepSlider(0.0f, 0.0f, 1.0f, 2, -1) == 0.0f);
    LW_CHECK(StepSlider(1.0f, 0.0f, 1.0f, 2, 1) == 1.0f);
    LW_CHECK_NEAR(StepSlider(0.96f, 0.0f, 0.965f, 2, 1), 0.965f, 1e-6);
    float value = 0.0f;
    for (int i = 0; i < 100; ++i) {
        value = StepSlider(value, 0.0f, 1.0f, 2, 1);
    }
    LW_CHECK(value == 1.0f);
}

LW_TEST(SmfSliders_DragAndArrowReleaseCoalesceIntoOneCommit)
{
    const SliderEdit drag{.dragged = true, .active = true};
    LW_CHECK(drag.KeepDrag(false));
    LW_CHECK(!drag.Commit(false));
    const SliderEdit arrow{.active = true, .arrow = true, .stepped = true};
    LW_CHECK(arrow.Commit(true));
    LW_CHECK(!arrow.KeepDrag(true));
    const SliderEdit release{.released = true};
    LW_CHECK(release.Commit(true));
    LW_CHECK(!release.Commit(arrow.KeepDrag(true)));
    const SliderEdit both{.released = true, .arrow = true, .stepped = true};
    LW_CHECK(both.Commit(true));
    LW_CHECK(!both.KeepDrag(true));
    const SliderEdit at_limit{.arrow = true};
    LW_CHECK(!at_limit.Commit(false));
    LW_CHECK(!at_limit.Changed());
    LW_CHECK(at_limit.Commit(true)); // flush a real preceding drag at the endpoint
}

LW_TEST(SmfSliders_LabelAndButtonsFitAcrossWidths)
{
    const auto wide = FitSlider(450.0f, 320.0f, 20.0f, 8.0f, 190.0f);
    LW_CHECK(wide.label_inline && wide.arrows_inline);
    LW_CHECK_NEAR(wide.width, 196.0f, 1e-6);
    const auto long_label = FitSlider(250.0f, 190.0f, 20.0f, 8.0f, 230.0f);
    LW_CHECK(!long_label.label_inline && long_label.arrows_inline);
    LW_CHECK_NEAR(long_label.width, 190.0f, 1e-6);
    const auto narrow = FitSlider(100.0f, 110.0f, 20.0f, 8.0f, 70.0f);
    LW_CHECK(!narrow.label_inline && !narrow.arrows_inline);
    LW_CHECK_NEAR(narrow.width, 100.0f, 1e-6);
}

LW_TEST(conserto1113_every_page_has_its_own_sentence)
{
    std::set<std::string> seen;
    for (const auto page : SettingsPages()) {
        const auto intro = PageIntro(page);
        LW_CHECK(!intro.empty());
        LW_CHECK(seen.insert(std::string(intro)).second);
        if (PageTier(page) == SettingTier::Advanced) {
            LW_CHECK(intro.starts_with("Advanced: "));
        }
    }
    LW_CHECK(PageIntro("advanced: messages") == PageIntro("Advanced: Messages"));
    LW_CHECK(PageIntro("No such page").empty());
}

LW_TEST(conserto1113_camp_keys_have_names)
{
    LW_CHECK(KeyNameOf(18) == "E");
    LW_CHECK(KeyNameOf(47) == "V");
    LW_CHECK(KeyNameOf(48) == "B");
    LW_CHECK(KeyNameOf(14) == "Backspace");
    LW_CHECK(KeyNameOf(0).empty());
    LW_CHECK(KeyNameOf(255).empty());
    std::int32_t last = 0;
    for (const auto& key : KeyNames()) {
        LW_CHECK(key.code > last);
        LW_CHECK(!key.name.empty());
        last = key.code;
    }
    for (const auto& entry : SettingsCatalog()) {
        // D251: a key whose default is 0 is unset by default ("No key").
        if (entry.kind == SettingKind::Key && entry.def != "0") {
            LW_CHECK(!KeyNameOf(std::stoi(std::string(entry.def))).empty());
        }
    }
}

// --- D182: one name per stage --------------------------------------------

LW_TEST(conserto1113_message_labels_use_the_stage_name)
{
    using Longwinter::Engine::Thermal::Stage;
    for (int i = 0; i < 10; ++i) {
        const auto stage = static_cast<Stage>(i);
        const std::string name = Longwinter::Apply::ThermometerStageName(stage);
        for (const auto trend : { Longwinter::Apply::MessageTrend::Worse, Longwinter::Apply::MessageTrend::Better }) {
            const std::string key = Longwinter::Apply::MessageKey(stage, trend);
            const SettingEntry* entry = FindSetting("Visual", key);
            if (!entry) {
                continue; // Morte and Desmaio have no "better" message
            }
            LW_CHECK(std::string(entry->label).starts_with(name + ", "));
            LW_CHECK(entry->def == Longwinter::Apply::DefaultMessage(stage, trend));
        }
    }
}

LW_TEST(conserto1113_warm_is_quente_and_hot_is_gone)
{
    using Longwinter::Engine::Thermal::Stage;
    LW_CHECK(std::string(Longwinter::Apply::ThermometerStageName(Stage::Quente)) == "Warm");
    LW_CHECK(std::string(Longwinter::Apply::ThermometerStageName(Stage::Morno)) == "Comfortable");
    for (int i = 0; i < 10; ++i) {
        for (const auto trend : { Longwinter::Apply::MessageTrend::Worse, Longwinter::Apply::MessageTrend::Better }) {
            const std::string text(Longwinter::Apply::DefaultMessage(static_cast<Stage>(i), trend));
            LW_CHECK(text.find("You are hot") == std::string::npos);
            LW_CHECK(text.find("still hot") == std::string::npos);
        }
    }
}
