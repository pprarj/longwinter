// test_fase13.cpp
// Longwinter - Fase 13 (leitura 2).
//
// The reading (D251-D253): the bands of the clothing and the water, the
// place trend, the text of each of the six lines from fixed inputs, and the
// piece line of the Status page (D255). The causes (D254): each of the three
// from the core's own terms, its switch, and the lock that keeps one from
// repeating and from speaking on the tick of a stage message.

#include "TestFramework.h"

#include "Apply/Reading.h"
#include "Apply/Visual.h"
#include "Engine/Thermal/ThermalParams.h"
#include "Mapper/Clothing.h"
#include "Mapper/MapperParams.h"

#include <limits>
#include <string>
#include <vector>

namespace
{
    namespace A = Longwinter::Apply;
    namespace E = Longwinter::Engine::Thermal;
    namespace M = Longwinter::Mapper;

    A::ThermometerParams NumberMode()
    {
        A::ThermometerParams params;
        params.modo = 1;
        return params;
    }

    // A fixed reading: a cold place, holding steady, a body at Cold that
    // settles in Cold, warm clothing that keeps out half the wind, dry, in
    // the open with no fire.
    A::ReadingInput Base()
    {
        A::ReadingInput in;
        in.place = -30.0f;
        in.trend = A::PlaceTrend::Steady;
        in.body = -30.0f;
        in.stage = E::Stage::ComFrio;
        in.settled_body = -30.2f;
        in.insulation = 40.0f;
        in.sealing = 0.45f;
        in.wetness = 0.0f;
        in.shelter = A::ShelterKind::Open;
        in.fire_heat = 0.0f;
        return in;
    }

    std::vector<std::string> Lines(const A::ReadingInput& in)
    {
        return A::ReadingLines(in, A::ReadingParams{}, NumberMode());
    }

    // A cold, windy, open place, poorly sealed clothing.
    E::ThermalInput Blizzard()
    {
        E::ThermalInput in;
        in.ambient_temp = -20.0f;
        in.wind_raw = -50.0f;
        in.clothing_insulation = 20.0f;
        in.clothing_sealing = 0.1f;
        return in;
    }

    // A hot place and heavy clothing.
    E::ThermalInput Desert()
    {
        E::ThermalInput in;
        in.ambient_temp = 40.0f;
        in.clothing_insulation = 70.0f;
        in.clothing_sealing = 0.3f;
        return in;
    }

    A::CauseFlags Only(A::Cause cause)
    {
        A::CauseFlags flags;
        flags.vento = cause == A::Cause::Vento;
        flags.suor = cause == A::Cause::Suor;
        flags.molhado = cause == A::Cause::Molhado;
        return flags;
    }
}

LW_TEST(Reading_ShowsAvailablePerkPointsIncludingZero)
{
    auto input = Base();
    LW_CHECK_EQ(Lines(input).size(), A::kReadingLines);
    input.survival_perk_points = 0;
    input.camping_perk_points = 2;
    const auto lines = Lines(input);
    LW_CHECK_EQ(lines.size(), A::kReadingLines + 1);
    LW_CHECK_EQ(lines.back(), "Available perk points — 0 Survival and 2 Camping.");
    input.adjusted_perk_levels = std::array{ 25, 40, 40 };
    const auto adjusted = Lines(input);
    LW_CHECK_EQ(adjusted.size(), A::kReadingLines + 2);
    LW_CHECK_EQ(adjusted.back(), "Your settings change the perk levels in both trees to 25, 40 and 40.");
}

// D251: the power is on by default now; the key is not set; the reading
// shows in a box.
LW_TEST(Fase13_Defaults_PowerOnNoKeyBox)
{
    LW_CHECK(A::ThermometerParams{}.ligado);
    LW_CHECK_EQ(A::ReadingParams{}.tecla, 0);
    LW_CHECK_EQ(A::ReadingParams{}.forma, 0);
    const A::CauseParams causes;
    LW_CHECK(causes.vento && causes.suor && causes.molhado);
    LW_CHECK_NEAR(causes.intervalo_segundos, 180.0f, 1e-6f);
    LW_CHECK(A::VisualParams{}.leitura == A::ReadingParams{});
    LW_CHECK(A::VisualParams{}.causas == A::CauseParams{});
}

// D253: four bands on each axis, the line itself in the upper one.
LW_TEST(Fase13_Bands_WarmthAndWind)
{
    const A::ReadingParams p;
    LW_CHECK_EQ(A::WarmthBand(0.0f, p), 0);
    LW_CHECK_EQ(A::WarmthBand(14.9f, p), 0);
    LW_CHECK_EQ(A::WarmthBand(15.0f, p), 1);
    LW_CHECK_EQ(A::WarmthBand(35.0f, p), 2);
    LW_CHECK_EQ(A::WarmthBand(64.0f, p), 3); // a full hide outfit
    LW_CHECK_EQ(A::WarmthBand(-5.0f, p), 0);
    LW_CHECK_EQ(A::WindBand(0.0f, p), 0);
    LW_CHECK_EQ(A::WindBand(0.2f, p), 1);
    LW_CHECK_EQ(A::WindBand(0.45f, p), 2);
    LW_CHECK_EQ(A::WindBand(0.65f, p), 3);
    LW_CHECK_EQ(std::string(A::WarmthWords(0)), std::string("barely warm"));
    LW_CHECK_EQ(std::string(A::WarmthWords(3)), std::string("very warm"));
    LW_CHECK_EQ(std::string(A::WindWords(0)), std::string("no wind blocked"));
    LW_CHECK_EQ(std::string(A::WindWords(2)), std::string("about half the wind blocked"));
    // A moved line moves the band.
    A::ReadingParams strict;
    strict.aquece_leve = 50.0f;
    strict.aquece_medio = 60.0f;
    strict.aquece_muito = 70.0f;
    LW_CHECK_EQ(A::WarmthBand(40.0f, strict), 0);
}

// The water: dry only at zero, then the three levels of D160.
LW_TEST(Fase13_Bands_Wet)
{
    LW_CHECK_EQ(A::WetBand(0.0f, 0.05f, 0.27f, 0.73f), 0);
    LW_CHECK_EQ(A::WetBand(0.01f, 0.05f, 0.27f, 0.73f), 1);
    LW_CHECK_EQ(A::WetBand(0.05f, 0.05f, 0.27f, 0.73f), 1);
    LW_CHECK_EQ(A::WetBand(0.27f, 0.05f, 0.27f, 0.73f), 2);
    LW_CHECK_EQ(A::WetBand(0.9f, 0.05f, 0.27f, 0.73f), 3);
    LW_CHECK_EQ(std::string(A::WetWords(3)), std::string("soaked"));
}

// D252: the place trend compares now with the window's start.
LW_TEST(Fase13_Trend_WindowAndStep)
{
    A::PlaceTrendMeter meter;
    LW_CHECK(meter.Trend(2.0f) == A::PlaceTrend::Steady); // no samples
    meter.Push(-10.0f, 3.0f, 30.0f);
    LW_CHECK(meter.Trend(2.0f) == A::PlaceTrend::Steady); // one sample
    for (int i = 0; i < 10; ++i) {
        meter.Push(-10.0f - static_cast<float>(i + 1), 3.0f, 30.0f); // one degree colder per tick
    }
    LW_CHECK(meter.Trend(2.0f) == A::PlaceTrend::Cooling);
    // The window keeps about 30 s: eleven ticks of 3 s, not every sample.
    LW_CHECK(meter.Samples() <= 12);
    // Steady for longer than the window: the old fall leaves it.
    for (int i = 0; i < 12; ++i) {
        meter.Push(-20.0f, 3.0f, 30.0f);
    }
    LW_CHECK(meter.Trend(2.0f) == A::PlaceTrend::Steady);
    // A small rise is not a trend; a large one is.
    meter.Push(-19.0f, 3.0f, 30.0f);
    LW_CHECK(meter.Trend(2.0f) == A::PlaceTrend::Steady);
    meter.Push(-16.0f, 3.0f, 30.0f);
    LW_CHECK(meter.Trend(2.0f) == A::PlaceTrend::Warming);
    // A non-finite place is not a sample; Clear forgets.
    meter.Push(std::numeric_limits<float>::quiet_NaN(), 3.0f, 30.0f);
    LW_CHECK(meter.Trend(2.0f) == A::PlaceTrend::Warming);
    meter.Clear();
    LW_CHECK_EQ(meter.Samples(), static_cast<std::size_t>(0));
    LW_CHECK(meter.Trend(2.0f) == A::PlaceTrend::Steady);
}

// D252: the six lines of the fixed reading, word for word.
LW_TEST(Fase13_Lines_TheFixedReading)
{
    const auto lines = Lines(Base());
    LW_CHECK_EQ(lines.size(), static_cast<std::size_t>(A::kReadingLines));
    LW_CHECK_EQ(lines[0], std::string("Here: Cold (-30), steady."));
    LW_CHECK_EQ(lines[1], std::string("Body -30.0 Cold, steady."));
    LW_CHECK_EQ(lines[2], std::string("Clothes: warm, about half the wind blocked."));
    LW_CHECK_EQ(lines[3], std::string("Your clothes are dry."));
    LW_CHECK_EQ(lines[4], std::string("Not sheltered: out in the open."));
    LW_CHECK_EQ(lines[5], std::string("No fire near."));
    LW_CHECK_EQ(A::ReadingBoxText({ "a", "b" }), std::string("a\nb"));
    LW_CHECK_EQ(A::ReadingLogText({ "a", "b" }), std::string("a | b"));
}

// Line 1: the trend words.
LW_TEST(Fase13_Lines_PlaceTrend)
{
    auto in = Base();
    in.trend = A::PlaceTrend::Cooling;
    LW_CHECK_EQ(Lines(in)[0], std::string("Here: Cold (-30), getting colder."));
    in.trend = A::PlaceTrend::Warming;
    LW_CHECK_EQ(Lines(in)[0], std::string("Here: Cold (-30), getting warmer."));
}

// Line 2: where the body goes - toward another stage, or inside this one.
LW_TEST(Fase13_Lines_BodyDirection)
{
    auto in = Base();
    in.settled_body = -60.0f;
    LW_CHECK_EQ(Lines(in)[1], std::string("Body -30.0 Cold, cooling toward Freezing."));
    in.settled_body = 0.0f;
    LW_CHECK_EQ(Lines(in)[1], std::string("Body -30.0 Cold, warming toward Comfortable."));
    in.settled_body = -40.0f;
    LW_CHECK_EQ(Lines(in)[1], std::string("Body -30.0 Cold, slowly cooling."));
    in.settled_body = -27.0f;
    LW_CHECK_EQ(Lines(in)[1], std::string("Body -30.0 Cold, slowly warming."));
}

// Line 4: the water, its direction and the cold.
LW_TEST(Fase13_Lines_Wet)
{
    auto in = Base();
    in.wetness = 0.5f;
    in.wet_net = -0.001f;
    LW_CHECK_EQ(Lines(in)[3], std::string("Your clothes are wet, drying."));
    in.wet_net = 0.002f;
    in.wet_freezing = true;
    LW_CHECK_EQ(Lines(in)[3], std::string("Your clothes are wet, getting wetter, and freezing in the cold."));
    in.wetness = 0.9f;
    in.wet_net = 0.0f;
    in.wet_freezing = false;
    LW_CHECK_EQ(Lines(in)[3], std::string("Your clothes are soaked, not drying."));
}

// Line 5: the four shelters and why.
LW_TEST(Fase13_Lines_Shelter)
{
    auto in = Base();
    in.shelter = A::ShelterKind::Indoors;
    LW_CHECK_EQ(Lines(in)[4], std::string("Sheltered: indoors, out of the wind and the weather."));
    in.shelter = A::ShelterKind::Tent;
    LW_CHECK_EQ(Lines(in)[4], std::string("Sheltered: in a tent, out of the wind and the weather."));
    in.shelter = A::ShelterKind::MakeshiftTent;
    LW_CHECK_EQ(Lines(in)[4], std::string("Sheltered: in a makeshift tent, out of most of the wind."));
}

// Line 6: a fire is enough when the body settles at Chilly or warmer.
LW_TEST(Fase13_Lines_Fire)
{
    auto in = Base();
    in.fire_heat = 12.0f;
    in.settled_body = -10.0f; // Chilly
    LW_CHECK_EQ(Lines(in)[5], std::string("A fire is near and keeps you warm."));
    in.settled_body = -30.0f; // still Cold
    LW_CHECK_EQ(Lines(in)[5], std::string("A fire is near, but not enough to keep you warm."));
}

// D255: one piece on the Status page.
LW_TEST(Fase13_PieceLine)
{
    const A::ReadingParams p;
    LW_CHECK_EQ(A::PieceLine("Hide Armor", 64.0f, 0.35f, p),
        std::string("Hide Armor: very warm, a little wind blocked (64, 35%)"));
    LW_CHECK_EQ(A::PieceLine("", 0.0f, 0.0f, p), std::string("(no name): barely warm, no wind blocked (0, 0%)"));
}

// D255: a piece reads as the set resolves it, and a ring covers no zone.
LW_TEST(Fase13_ReadPiece_CoversAndValues)
{
    const M::MapperParams params;
    M::ClothingPiece body;
    body.armor_class = M::ArmorClass::Heavy;
    body.slot_mask = M::Slot::kBody;
    const auto read = M::ReadPiece(body, params);
    LW_CHECK(read.covers);
    LW_CHECK(read.values == params.classe_pesada);
    M::ClothingPiece ring;
    ring.armor_class = M::ArmorClass::Clothing;
    ring.slot_mask = 1u << 6; // the ring slot
    LW_CHECK(!M::ReadPiece(ring, params).covers);
}

// D254: the wind cuts only strong, through poor sealing, in the cold.
LW_TEST(Fase13_Cause_Wind)
{
    const E::ThermalParams thermal;
    const A::CauseParams p;
    LW_CHECK(A::CausesOf(Blizzard(), thermal, 0.27f, p).vento);
    auto sealed = Blizzard();
    sealed.clothing_sealing = 0.6f;
    LW_CHECK(!A::CausesOf(sealed, thermal, 0.27f, p).vento);
    auto calm = Blizzard();
    calm.wind_raw = -10.0f;
    LW_CHECK(!A::CausesOf(calm, thermal, 0.27f, p).vento);
    auto off = p;
    off.vento = false;
    LW_CHECK(!A::CausesOf(Blizzard(), thermal, 0.27f, off).vento);
    // The other two stay quiet in a dry blizzard.
    LW_CHECK(!A::CausesOf(Blizzard(), thermal, 0.27f, p).suor);
    LW_CHECK(!A::CausesOf(Blizzard(), thermal, 0.27f, p).molhado);
}

// D254: sweat is the heat the clothing traps in a warm place.
LW_TEST(Fase13_Cause_Sweat)
{
    const E::ThermalParams thermal;
    const A::CauseParams p;
    LW_CHECK(A::CausesOf(Desert(), thermal, 0.27f, p).suor);
    auto light = Desert();
    light.clothing_insulation = 5.0f; // little to trap
    LW_CHECK(!A::CausesOf(light, thermal, 0.27f, p).suor);
    auto mild = Desert();
    mild.ambient_temp = 10.0f; // trapped, but the body ends up below Warm
    LW_CHECK(!A::CausesOf(mild, thermal, 0.27f, p).suor);
    auto cold = Desert();
    cold.ambient_temp = -10.0f;
    LW_CHECK(!A::CausesOf(cold, thermal, 0.27f, p).suor);
    auto off = p;
    off.suor = false;
    LW_CHECK(!A::CausesOf(Desert(), thermal, 0.27f, off).suor);
}

// D254: wet clothing in the cold, away from a fire.
LW_TEST(Fase13_Cause_WetCold)
{
    const E::ThermalParams thermal;
    const A::CauseParams p;
    auto wet = Blizzard();
    wet.wind_raw = 0.0f;
    wet.wetness = 0.5f;
    LW_CHECK(A::CausesOf(wet, thermal, 0.27f, p).molhado);
    LW_CHECK(A::WetFreezing(wet, thermal));
    auto damp = wet;
    damp.wetness = 0.1f; // below the wet line
    LW_CHECK(!A::CausesOf(damp, thermal, 0.27f, p).molhado);
    auto fire = wet;
    fire.heat_sources.push_back({ 20.0f, 0.0f });
    LW_CHECK(!A::CausesOf(fire, thermal, 0.27f, p).molhado);
    auto warm = wet;
    warm.ambient_temp = 20.0f;
    LW_CHECK(!A::CausesOf(warm, thermal, 0.27f, p).molhado);
    LW_CHECK(!A::WetFreezing(warm, thermal));
    auto off = p;
    off.molhado = false;
    LW_CHECK(!A::CausesOf(wet, thermal, 0.27f, off).molhado);
}

// D254: a cause shows when it starts, once; it does not repeat while it
// lasts nor within the interval after it ends and starts again.
LW_TEST(Fase13_Gate_RisingEdgeAndLock)
{
    A::CauseGate gate;
    auto events = gate.Step(Only(A::Cause::Vento), 3.0f, 180.0f, false);
    LW_CHECK_EQ(events.size(), static_cast<std::size_t>(1));
    LW_CHECK(events[0].cause == A::Cause::Vento && events[0].shown);
    LW_CHECK_EQ(std::string(events[0].reason), std::string("new"));
    // Still on: nothing.
    for (int i = 0; i < 10; ++i) {
        LW_CHECK(gate.Step(Only(A::Cause::Vento), 3.0f, 180.0f, false).empty());
    }
    // Ends, starts again inside the interval: logged, held back.
    LW_CHECK(gate.Step(A::CauseFlags{}, 3.0f, 180.0f, false).empty());
    events = gate.Step(Only(A::Cause::Vento), 3.0f, 180.0f, false);
    LW_CHECK_EQ(events.size(), static_cast<std::size_t>(1));
    LW_CHECK(!events[0].shown);
    LW_CHECK_EQ(std::string(events[0].reason), std::string("lock"));
    // Ends, and starts again after the interval: shown.
    gate.Step(A::CauseFlags{}, 200.0f, 180.0f, false);
    events = gate.Step(Only(A::Cause::Vento), 3.0f, 180.0f, false);
    LW_CHECK_EQ(events.size(), static_cast<std::size_t>(1));
    LW_CHECK(events[0].shown);
    // Each cause keeps its own lock.
    events = gate.Step(A::CauseFlags{ true, true, false }, 3.0f, 180.0f, false);
    LW_CHECK_EQ(events.size(), static_cast<std::size_t>(1));
    LW_CHECK(events[0].cause == A::Cause::Suor && events[0].shown);
    gate.Clear();
    events = gate.Step(Only(A::Cause::Vento), 3.0f, 180.0f, false);
    LW_CHECK_EQ(events.size(), static_cast<std::size_t>(1));
    LW_CHECK(events[0].shown);
}

// D254 + D117: on the tick a stage message speaks, a cause waits, and
// shows on the next tick.
LW_TEST(Fase13_Gate_WaitsForTheStageMessage)
{
    A::CauseGate gate;
    auto events = gate.Step(Only(A::Cause::Molhado), 3.0f, 180.0f, true);
    LW_CHECK_EQ(events.size(), static_cast<std::size_t>(1));
    LW_CHECK(!events[0].shown);
    LW_CHECK_EQ(std::string(events[0].reason), std::string("stage_tick"));
    events = gate.Step(Only(A::Cause::Molhado), 3.0f, 180.0f, false);
    LW_CHECK_EQ(events.size(), static_cast<std::size_t>(1));
    LW_CHECK(events[0].shown);
}

// D254: the texts, translated in the .ini or the default when empty.
LW_TEST(Fase13_CauseText)
{
    A::CauseParams p;
    LW_CHECK_EQ(A::CauseText(A::Cause::Vento, p), std::string("The wind cuts through your clothes."));
    p.texto_suor = "Sweat.";
    LW_CHECK_EQ(A::CauseText(A::Cause::Suor, p), std::string("Sweat."));
    p.texto_molhado.clear();
    LW_CHECK_EQ(A::CauseText(A::Cause::Molhado, p), std::string("Your wet clothes are freezing on you."));
    LW_CHECK_EQ(std::string(A::CauseName(A::Cause::Molhado)), std::string("wet_cold"));
}
