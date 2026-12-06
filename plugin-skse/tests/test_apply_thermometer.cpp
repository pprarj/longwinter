// test_apply_thermometer.cpp
// The optional thermometer (D142 B, D147, Fase 10F Etapa C): the three
// iThermometerMode lines, the bar's corners, and the clock that decides when
// the always-on line goes to the HUD - including that off never ticks. The
// power, the cast and the HUD message only the game proves (TESTPLAN T093).

#include "TestFramework.h"

#include "Apply/Thermometer.h"
#include "Mapper/Ini.h"

#include <limits>
#include <string>

using namespace Longwinter::Apply;
using Longwinter::Engine::Thermal::Stage;

LW_TEST(Apply_Thermometer_Bar_Corners)
{
    LW_CHECK_EQ(ThermometerBar(0.0f), std::string("[----------|----------]"));
    LW_CHECK_EQ(ThermometerBar(100.0f), std::string("[----------|==========]"));
    LW_CHECK_EQ(ThermometerBar(-100.0f), std::string("[==========|----------]"));
    // Past the scale clamps to the end; the bar never grows.
    LW_CHECK_EQ(ThermometerBar(250.0f), std::string("[----------|==========]"));
    LW_CHECK_EQ(ThermometerBar(-250.0f), std::string("[==========|----------]"));
    // One cell per 10 points, rounded: -37.5 fills four cells to the left of
    // zero, nearest to the center.
    LW_CHECK_EQ(ThermometerBar(-37.5f), std::string("[------====|----------]"));
    LW_CHECK_EQ(ThermometerBar(4.0f), std::string("[----------|----------]"));
    LW_CHECK_EQ(ThermometerBar(5.0f), std::string("[----------|=---------]"));
}

LW_TEST(Apply_Thermometer_Bar_NonFinite_ReadsZero)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    LW_CHECK_EQ(ThermometerBar(nan), ThermometerBar(0.0f));
    LW_CHECK_EQ(ThermometerBar(-inf), ThermometerBar(0.0f));
    LW_CHECK_EQ(FormatThermometer(nan, Stage::Morno, false, 1, true), std::string("Body 0.0 Comfortable"));
}

LW_TEST(Apply_Thermometer_ThreeModes)
{
    LW_CHECK_EQ(FormatThermometer(-37.5f, Stage::Congelando, false, 0, true),
        std::string("Body [------====|----------]"));
    LW_CHECK_EQ(FormatThermometer(-37.5f, Stage::Congelando, false, 1, true), std::string("Body -37.5 Freezing"));
    LW_CHECK_EQ(FormatThermometer(-37.5f, Stage::Congelando, false, 2, true),
        std::string("Body [------====|----------] -37.5 Freezing"));
    // A mode the .ini cannot produce (it clamps 0..2) still reads as the default.
    LW_CHECK_EQ(FormatThermometer(-37.5f, Stage::Congelando, false, 7, true),
        FormatThermometer(-37.5f, Stage::Congelando, false, 2, true));
}

LW_TEST(Apply_Thermometer_ShelteredTag_FollowsTheSwitch)
{
    LW_CHECK_EQ(FormatThermometer(12.0f, Stage::Morno, true, 1, true), std::string("Body 12.0 Comfortable [sheltered]"));
    LW_CHECK_EQ(FormatThermometer(12.0f, Stage::Morno, true, 1, false), std::string("Body 12.0 Comfortable"));
    LW_CHECK_EQ(FormatThermometer(12.0f, Stage::Morno, false, 1, true), std::string("Body 12.0 Comfortable"));
    // The bar-only line carries no tag: it has no words at all.
    LW_CHECK_EQ(FormatThermometer(12.0f, Stage::Morno, true, 0, true), std::string("Body [----------|=---------]"));
}

LW_TEST(Apply_Thermometer_StageNames_EveryStage)
{
    LW_CHECK_EQ(std::string(ThermometerStageName(Stage::Morte)), std::string("Dying of cold"));
    LW_CHECK_EQ(std::string(ThermometerStageName(Stage::Hipotermia)), std::string("Hypothermia"));
    LW_CHECK_EQ(std::string(ThermometerStageName(Stage::Congelando)), std::string("Freezing"));
    LW_CHECK_EQ(std::string(ThermometerStageName(Stage::ComFrio)), std::string("Cold"));
    LW_CHECK_EQ(std::string(ThermometerStageName(Stage::Fresco)), std::string("Chilly"));
    LW_CHECK_EQ(std::string(ThermometerStageName(Stage::Morno)), std::string("Comfortable"));
    LW_CHECK_EQ(std::string(ThermometerStageName(Stage::Quente)), std::string("Warm"));
    LW_CHECK_EQ(std::string(ThermometerStageName(Stage::Superaquecido)), std::string("Overheated"));
    LW_CHECK_EQ(std::string(ThermometerStageName(Stage::Exaustao)), std::string("Heat exhaustion"));
    LW_CHECK_EQ(std::string(ThermometerStageName(Stage::Desmaio)), std::string("Fainting"));
    LW_CHECK_EQ(std::string(ThermometerStageName(static_cast<Stage>(42))), std::string("Comfortable"));
}

// Off costs nothing: with the thermometer off, or on without the always-on
// switch, the tick does not enter - the clock is not even touched.
LW_TEST(Apply_Thermometer_Off_DoesNotTick)
{
    ThermometerParams off;
    off.ligado = false; // on by default since D251
    LW_CHECK(!off.ligado);
    LW_CHECK(!ThermometerTicks(off));
    ThermometerClock clock;
    for (int i = 0; i < 100; ++i) {
        LW_CHECK(!clock.Step(off, 1.0f, "Body x"));
    }
    LW_CHECK_NEAR(clock.since_sent, 0.0f, 1e-6f);
    LW_CHECK(clock.last_text.empty());

    ThermometerParams cast_only;
    cast_only.ligado = true; // the power works, the tick stays out
    LW_CHECK(!ThermometerTicks(cast_only));
    LW_CHECK(!clock.Step(cast_only, 100.0f, "Body x"));
    LW_CHECK_NEAR(clock.since_sent, 0.0f, 1e-6f);
}

LW_TEST(Apply_Thermometer_Clock_RespectsTheInterval)
{
    ThermometerParams p;
    p.ligado = true;
    p.sempre = true;
    p.intervalo = 5.0f;
    LW_CHECK(ThermometerTicks(p));
    ThermometerClock clock;
    LW_CHECK(!clock.Step(p, 2.0f, "a"));
    LW_CHECK(!clock.Step(p, 2.0f, "a"));
    LW_CHECK(clock.Step(p, 2.0f, "a")); // 6 s >= 5
    LW_CHECK_EQ(clock.last_text, std::string("a"));
    // A new reading still waits for the interval.
    LW_CHECK(!clock.Step(p, 1.0f, "b"));
    LW_CHECK(clock.Step(p, 4.0f, "b"));
}

LW_TEST(Apply_Thermometer_Clock_SameText_RepeatsOnlyEveryMinute)
{
    ThermometerParams p;
    p.ligado = true;
    p.sempre = true;
    p.intervalo = 5.0f;
    ThermometerClock clock;
    LW_CHECK(clock.Step(p, 5.0f, "same"));
    int sent = 0;
    for (int i = 0; i < 11; ++i) { // 55 s more of the same line
        sent += clock.Step(p, 5.0f, "same") ? 1 : 0;
    }
    LW_CHECK_EQ(sent, 0);
    LW_CHECK(clock.Step(p, 5.0f, "same")); // 60 s since the last send
    // A change goes out at the next interval.
    LW_CHECK(clock.Step(p, 5.0f, "changed"));
}

LW_TEST(Apply_Thermometer_Clock_BadInputs)
{
    ThermometerParams p;
    p.ligado = true;
    p.sempre = true;
    p.intervalo = std::numeric_limits<float>::quiet_NaN(); // falls back to 5
    ThermometerClock clock;
    LW_CHECK(!clock.Step(p, std::numeric_limits<float>::infinity(), "a"));
    LW_CHECK(!clock.Step(p, -3.0f, "a"));
    LW_CHECK(!clock.Step(p, 4.0f, "a"));
    LW_CHECK(clock.Step(p, 1.0f, "a"));
    clock.Clear();
    LW_CHECK(clock.last_text.empty());
    LW_CHECK_NEAR(clock.since_sent, 0.0f, 1e-6f);
}

LW_TEST(Apply_Thermometer_Ini_DefaultsAndBounds)
{
    using namespace Longwinter::Mapper;
    const ThermometerParams defaults;
    LW_CHECK(defaults.ligado); // D251: on by default
    LW_CHECK_EQ(defaults.modo, 2);
    LW_CHECK(!defaults.sempre);
    LW_CHECK_NEAR(defaults.intervalo, 5.0f, 1e-6f);
    LW_CHECK(defaults.mostrar_abrigo);

    MapperParams mapper;
    Longwinter::Engine::Thermal::ThermalParams thermal;
    DebugFlags debug;
    ConsequenceParams consequences;
    VisualParams visual;
    auto result = ApplyIni(Ini::Parse("[Thermometer]\nbThermometerEnabled = 1\niThermometerMode = 0\n"
                                      "bThermometerAlways = 1\nfThermometerUpdateSec = 12\n"
                                      "bThermometerShowSheltered = 0\n"),
        mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(result.applied, 5);
    LW_CHECK_EQ(result.rejected, 0);
    LW_CHECK(visual.termometro.ligado);
    LW_CHECK_EQ(visual.termometro.modo, 0);
    LW_CHECK(visual.termometro.sempre);
    LW_CHECK_NEAR(visual.termometro.intervalo, 12.0f, 1e-6f);
    LW_CHECK(!visual.termometro.mostrar_abrigo);

    // Below the 1 s floor, or past 600 s, the interval is refused.
    VisualParams fresh;
    result = ApplyIni(Ini::Parse("[Thermometer]\nfThermometerUpdateSec = 0.2\n"), mapper, thermal, consequences, debug,
        fresh);
    LW_CHECK_EQ(result.rejected, 1);
    LW_CHECK_NEAR(fresh.termometro.intervalo, 5.0f, 1e-6f);
}
