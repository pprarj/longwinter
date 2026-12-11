// test_conserto_rodada5.cpp
// Longwinter - conserto da rodada 2026-11-18 (10C, D212-D219), 0.2.38.
//
// The fire's ceiling (D212): hearths alone take the body to Quente at most,
// on every level, and the difficulty does not scale them. Esc cancels the
// blueprint (D213). The game clock gate (D214). The heat faint in an
// inhabited interior wakes inside, away from the fire (D215). The rescue
// stays in the hold (D216). The widget reads the fire (D217). The heat does
// not shake (D218). The kill from negative health (D219).

#include "TestFramework.h"

#include "Apply/ConsequenceParams.h"
#include "Apply/Consequences.h"
#include "Apply/Faint.h"
#include "Apply/Thermometer.h"
#include "Apply/Visual.h"
#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Camp.h"
#include "Mapper/Clock.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <vector>

using namespace Longwinter::Engine::Thermal;

namespace
{
    namespace A = Longwinter::Apply;
    namespace M = Longwinter::Mapper;

    // The inn of the round: three hearths of 40 between 1.4 and 2.1 m.
    ThermalHeatSources ThreeHearths()
    {
        return { { 40.0f, 1.45f }, { 40.0f, 1.68f }, { 40.0f, 2.07f } };
    }

    // Settles the body: a very long tick from the comfort band.
    ThermalOutput Settle(float ambient, const ThermalHeatSources& heat, float insulation, Difficulty level, float start = 0.0f)
    {
        ThermalParams params;
        ThermalInput in;
        in.ambient_temp = ambient;
        in.heat_sources = heat;
        in.clothing_insulation = insulation;
        in.difficulty = level;
        in.prev_body_temp = start;
        in.delta_seconds = 3.0f * 100000.0f;
        return Tick(in, params);
    }
}

// --- Item 2 (D212): the fire's ceiling ---

LW_TEST(Rodada5_FireWarmth_FillsUpToTheCeiling)
{
    ThermalParams p;
    LW_CHECK_NEAR(p.teto_fogo, 36.0f, 1e-6f);
    LW_CHECK_NEAR(FireWarmth(10.0f, 0.0f, p), 10.0f, 1e-6f);   // room to spare
    LW_CHECK_NEAR(FireWarmth(100.0f, 0.0f, p), 36.0f, 1e-6f);  // stops at the line
    LW_CHECK_NEAR(FireWarmth(100.0f, 30.0f, p), 6.0f, 1e-5f);  // fills what is missing
    LW_CHECK_NEAR(FireWarmth(100.0f, 50.0f, p), 0.0f, 1e-6f);  // above the line, nothing
    LW_CHECK_NEAR(FireWarmth(30.0f, -56.0f, p), 30.0f, 1e-6f); // deep cold: all of it
    LW_CHECK_NEAR(FireWarmth(std::nanf(""), 0.0f, p), 0.0f, 1e-6f);
}

// The difficulty does not multiply the fire: same environment on every level.
LW_TEST(Rodada5_EffectiveEnvironment_FireUnscaled)
{
    ThermalParams p;
    ThermalInput in;
    in.heat_sources = { { 10.0f, 0.0f } };
    for (const Difficulty level : { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista }) {
        in.difficulty = level;
        LW_CHECK_NEAR(EffectiveEnvironment(in, p), 10.0f, 1e-5f);
    }
    // The place still scales.
    in.heat_sources.clear();
    in.ambient_temp = -10.0f;
    in.difficulty = Difficulty::Realista;
    LW_CHECK_NEAR(EffectiveEnvironment(in, p), -14.0f, 1e-4f);
}

// The bench of the round: three hearths of 40 at 1.45 / 1.68 / 2.07 m in an
// inhabited interior (place 0), Intermediario and Realista, naked and in the
// full fur set (64). The body settles in Quente and never reaches 50.
LW_TEST(Rodada5_Inn_ThreeHearths_NeverPastQuente)
{
    ThermalParams p;
    std::printf("    [rodada5 inn] three hearths of 40, raw sum %.2f\n", SumHeatSources(ThreeHearths(), p));
    for (const Difficulty level : { Difficulty::Intermediario, Difficulty::Realista }) {
        for (const float insulation : { 0.0f, 18.0f, 64.0f }) {
            const ThermalOutput out = Settle(0.0f, ThreeHearths(), insulation, level);
            std::printf("    [rodada5 inn] level=%d insulation=%.0f body=%.2f stage=%d\n", static_cast<int>(level), insulation,
                out.body_temp, static_cast<int>(out.stage));
            LW_CHECK(out.body_temp < 50.0f);
            LW_CHECK(out.stage == Stage::Quente);
        }
    }
    LW_CHECK_NEAR(Settle(0.0f, ThreeHearths(), 0.0f, Difficulty::Realista).body_temp, 36.0f, 0.05f);
}

// Any number of fires, at any distance: still below Superaquecido.
LW_TEST(Rodada5_ManyFires_StillQuente)
{
    ThermalHeatSources many;
    for (int i = 0; i < 12; ++i) {
        many.push_back({ 60.0f, 0.5f });
    }
    for (const Difficulty level : { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista }) {
        LW_CHECK(Settle(0.0f, many, 18.0f, level).body_temp < 50.0f);
    }
}

// D212: with ANY clothing, fire alone never reaches Exaustao nor the faint,
// indoors or in the open, on every level - at most Superaquecido. The bound
// is the ceiling times the largest heat retention: 36 * 1.5 = 54.
LW_TEST(Rodada5_HeavyClothing_FireNeverPastSuperaquecido)
{
    const ThermalParams p;
    ThermalHeatSources many;
    for (int i = 0; i < 12; ++i) {
        many.push_back({ 60.0f, 0.5f });
    }
    const ThermalHeatSources hearths = ThreeHearths();
    const float bound = p.teto_fogo * (1.0f + p.calor_retido_maximo);
    for (const Difficulty level : { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista }) {
        for (const float ambient : { 0.0f, -10.0f, 20.0f }) {
            for (const float insulation : { 64.0f, 150.0f, 500.0f, 10000.0f }) {
                for (const ThermalHeatSources* heat : { &hearths, static_cast<const ThermalHeatSources*>(&many) }) {
                    const ThermalOutput out = Settle(ambient, *heat, insulation, level);
                    LW_CHECK(out.body_temp <= bound + 0.05f);
                    LW_CHECK(out.stage != Stage::Exaustao);
                    LW_CHECK(out.stage != Stage::Desmaio);
                }
            }
        }
        const ThermalOutput inn = Settle(0.0f, hearths, 10000.0f, level);
        std::printf("    [rodada5 heavy] level=%d insulation=10000 body=%.2f stage=%d\n", static_cast<int>(level),
            inn.body_temp, static_cast<int>(inn.stage));
    }
    LW_CHECK(bound < 70.0f);
}

// Beside a camp fire at -40 the fire still warms, by about all it gives.
LW_TEST(Rodada5_ColdNight_FireStillWarms)
{
    const ThermalHeatSources fire{ { 40.0f, 1.5f } };
    for (const Difficulty level : { Difficulty::Intermediario, Difficulty::Realista }) {
        const float with = Settle(-40.0f, fire, 0.0f, level).body_temp;
        const float without = Settle(-40.0f, {}, 0.0f, level).body_temp;
        std::printf("    [rodada5 -40] level=%d with=%.2f without=%.2f\n", static_cast<int>(level), with, without);
        LW_CHECK(with > without + 20.0f);
    }
}

// --- Item 1 (D213): Esc cancels the blueprint ---

LW_TEST(Rodada5_Blueprint_EscCancels)
{
    using M::BlueprintMenuReaction;
    LW_CHECK(M::ReactToMenu("Journal Menu", true, true) == BlueprintMenuReaction::Cancel);
    LW_CHECK(M::ReactToMenu("InventoryMenu", true, true) == BlueprintMenuReaction::End);
    LW_CHECK(M::ReactToMenu("HUD Menu", false, false) == BlueprintMenuReaction::Keep);
}

// --- Item 3 (D214): the model does not walk while the clock is held ---

LW_TEST(Rodada5_Clock_HeldStopsTheModel)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    // First tick: nothing to compare, the real time passes.
    M::ClockReading r = M::GateByClock(3.0f, nan, 14.71f, 20.0f);
    LW_CHECK(!r.measurable && !r.held);
    LW_CHECK_NEAR(r.model_seconds, 3.0f, 1e-6f);
    // The round's case: hour 14.71 for eleven ticks of 3 s at timescale 20.
    r = M::GateByClock(3.0f, 14.71f, 14.71f, 20.0f);
    LW_CHECK(r.measurable && r.held);
    LW_CHECK_NEAR(r.model_seconds, 0.0f, 1e-9f);
    // Running: 3 s at timescale 20 is 60 game seconds.
    r = M::GateByClock(3.0f, 14.71f, 14.71f + 60.0f / 3600.0f, 20.0f);
    LW_CHECK(r.measurable && !r.held);
    LW_CHECK_NEAR(r.model_seconds, 3.0f, 1e-6f);
    // A jump forward (sleep, a rescue) passes as before.
    r = M::GateByClock(3.0f, 14.71f, 22.0f, 20.0f);
    LW_CHECK(!r.held);
    LW_CHECK_NEAR(r.model_seconds, 3.0f, 1e-6f);
    // Timescale 1 far into a game: the float cannot resolve 3 game seconds,
    // so the gate does not judge.
    r = M::GateByClock(3.0f, 24000.0f, 24000.0f, 1.0f);
    LW_CHECK(!r.measurable && !r.held);
    // No timescale, or broken readings: the real time.
    LW_CHECK(!M::GateByClock(3.0f, 1.0f, 1.0f, 0.0f).held);
    LW_CHECK(!M::GateByClock(3.0f, 1.0f, nan, 20.0f).held);
}

LW_TEST(J4_RecoveryClockRejectsLoadWaitAndCalendarJumps)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float start = 14.71f;
    const float end = start + 3.0f * 20.0f / 3600.0f;
    LW_CHECK_EQ(Longwinter::Mapper::ThermalRecoveryTime(3.0f, 3.0f, nan, end, 20.0f), 0.0f);
    LW_CHECK_EQ(Longwinter::Mapper::ThermalRecoveryTime(3.0f, 3.0f, start, start, 20.0f), 0.0f);
    LW_CHECK_EQ(Longwinter::Mapper::ThermalRecoveryTime(3.0f, 3.0f, start, start + 1.0f, 20.0f), 0.0f);
    LW_CHECK_EQ(Longwinter::Mapper::ThermalRecoveryTime(3.0f, 3.0f, end, start, 20.0f), 0.0f);
    LW_CHECK_EQ(Longwinter::Mapper::ThermalRecoveryTime(3.0f, 0.0f, start, end, 20.0f), 0.0f);
    LW_CHECK_EQ(Longwinter::Mapper::ThermalRecoveryTime(3.0f, 2.0f, start, end, 20.0f), 2.0f);
    LW_CHECK_EQ(Longwinter::Mapper::ThermalRecoveryTime(3.0f, 3.0f, start, end, 20.0f), 3.0f);
}

// Held, the core does not move the body (delta zero is a no-op).
LW_TEST(Rodada5_Clock_ZeroSecondsDoNotMoveTheBody)
{
    ThermalParams p;
    ThermalInput in;
    in.ambient_temp = 0.0f;
    in.heat_sources = ThreeHearths();
    in.prev_body_temp = 31.686f;
    in.delta_seconds = 0.0f;
    LW_CHECK_NEAR(Tick(in, p).body_temp, 31.686f, 1e-4f);
}

// --- Item 4 (D215): the heat faint in an inhabited interior ---

LW_TEST(Rodada5_HeatFaint_InhabitedInteriorStaysInside)
{
    A::ConsequenceParams q;
    A::FaintWorld w;
    w.side = A::FaintSide::Calor;
    w.interior = true;
    w.exit_m = 6.1f;
    w.inhabited = true;
    w.cool_m = 8.0f;
    A::FaintOutcome where = A::FaintOutcome::NoLugar;
    float d = -1.0f;
    LW_CHECK(A::HeatDestination(w, q, where, d));
    LW_CHECK(where == A::FaintOutcome::Dentro);
    LW_CHECK_NEAR(d, 8.0f, 1e-6f);
    // A mine: the way out, as before.
    w.inhabited = false;
    LW_CHECK(A::HeatDestination(w, q, where, d) && where == A::FaintOutcome::Saida);
    // Inhabited with no spot found: the way out still serves.
    w.inhabited = true;
    w.cool_m = -1.0f;
    LW_CHECK(A::HeatDestination(w, q, where, d) && where == A::FaintOutcome::Saida);

    // The decision: rescued, moved, with the rescued body and the hours.
    w.cool_m = 8.0f;
    A::FaintRolls rolls;
    rolls.rescue = 0.0f;
    const A::FaintDecision fd = A::DecideFaint(w, q, rolls);
    LW_CHECK(fd.outcome == A::FaintOutcome::Dentro);
    LW_CHECK(fd.moves);
    LW_CHECK_NEAR(fd.body_temp, q.resgate_corpo_resgatado_calor, 1e-6f);
    LW_CHECK(fd.hours >= q.resgate_horas_min && fd.hours <= q.resgate_horas_max);
    LW_CHECK(A::FaintMessage(fd, 0) == "You collapsed in the heat. Someone carried you away from the fire.");
    A::FaintOutcome parsed = A::FaintOutcome::NoLugar;
    LW_CHECK(A::ParseFaintOutcome("dentro", parsed) && parsed == A::FaintOutcome::Dentro);
}

LW_TEST(Rodada5_CoolestSpot_FarthestFromTheHeat)
{
    LW_CHECK_EQ(A::CoolestSpot({}), static_cast<std::size_t>(-1));
    LW_CHECK_EQ(A::CoolestSpot({ 2.0f, 9.5f, 4.0f }), static_cast<std::size_t>(1));
    // No heat found from a spot: the coolest there is.
    LW_CHECK_EQ(A::CoolestSpot({ 2.0f, -1.0f, 4.0f }), static_cast<std::size_t>(1));
}

// --- Item 5 (D216): the rescue stays in the hold ---

// The round's case: fallen by Winterhold, the draw had Winterhold (212 m),
// Whistling Mine (356 m, Winterhold hold) and Anga's Mill (1004 m, the
// Pale) and picked Anga's Mill. Now only the hold's two enter.
LW_TEST(Rodada5_Rescue_SameHold_WinterholdNotAngasMill)
{
    A::ConsequenceParams q;
    LW_CHECK_NEAR(q.resgate_sorteio_raio_m, 1500.0f, 1e-6f);
    const std::uint32_t winterhold = 0x0001676B;
    const std::uint32_t pale = 0x0001676D;
    const std::vector<std::uint32_t> holds{ winterhold, winterhold, pale };
    const std::vector<float> distances{ 212.0f, 356.0f, 1004.0f };
    const auto keep = A::SameHold(holds, winterhold);
    LW_CHECK_EQ(keep.size(), static_cast<std::size_t>(2));
    std::vector<float> kept;
    for (const auto i : keep) {
        LW_CHECK(i != 2);
        kept.push_back(distances[i]);
    }
    const auto candidates = A::RescueCandidates(kept, q);
    LW_CHECK_EQ(candidates.size(), static_cast<std::size_t>(2));
    // Unknown hold: today's filter, everyone.
    LW_CHECK_EQ(A::SameHold(holds, 0).size(), static_cast<std::size_t>(3));
    // A hold with none of them: everyone, never an empty draw.
    LW_CHECK_EQ(A::SameHold(holds, 0x00016772).size(), static_cast<std::size_t>(3));
}

// --- Item 6 (D217): the widget reads the fire ---

LW_TEST(Rodada5_Widget_ReadsTheFire)
{
    ThermalParams p;
    const float place = 0.0f;
    const float shown = place + FireWarmth(SumHeatSources(ThreeHearths(), p), place, p);
    LW_CHECK_NEAR(shown, 36.0f, 1e-4f);
    const A::ThermometerWidgetReading reading = A::ThermometerWidget(shown);
    LW_CHECK(reading.text.rfind("36 ", 0) == 0);
    LW_CHECK_EQ(reading.side, 1);
    // A cold place by a small fire: the place plus what the fire gives.
    const float cold = -20.0f + FireWarmth(SumHeatSources({ { 10.0f, 0.0f } }, p), -20.0f, p);
    LW_CHECK_NEAR(cold, -10.0f, 1e-4f);
}

// --- Item 7 (D218): the heat does not shake ---

LW_TEST(Rodada5_Heat_NoShake)
{
    LW_CHECK(!A::ShakesIn(Stage::Exaustao));
    LW_CHECK(!A::ShakesIn(Stage::Desmaio));
    LW_CHECK(A::ShakesIn(Stage::Hipotermia));
}

// --- Item 8 (D219): the kill from negative health ---

LW_TEST(Rodada5_KillDamage_NeverHeals)
{
    // The round: health -2535.66, max 387.50; the old sum was -2147.16.
    LW_CHECK_NEAR(A::KillDamage(-2535.66f, 387.5f), 388.5f, 1e-3f);
    LW_CHECK_NEAR(A::KillDamage(100.0f, 200.0f), 301.0f, 1e-4f);
    LW_CHECK_NEAR(A::KillDamage(-5.0f, -5.0f), 1.0f, 1e-6f);
    LW_CHECK(A::KillDamage(std::nanf(""), 50.0f) > 0.0f);
}
