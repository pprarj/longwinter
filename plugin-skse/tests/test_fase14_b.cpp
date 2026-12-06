// test_fase14_b.cpp
// Longwinter - Fase 14, etapa B (conserto da rodada 8).
//
// Extreme cold in the open (D262): the round-8 blizzard with fur keeps
// going down to the faint, iron gets there sooner, the best clothing only
// slows it; a calm snowfall, a fire and a skin spell stay out of the rule.
// The damage floor said in the stage text (D263). No drying while getting
// wet (D264). The soothe recharge and its lines (D265). The ice sound, once
// per change of the cold tint (D266). The .ini keys of all of them.

#include "TestFramework.h"

#include "Apply/Consequences.h"
#include "Apply/StageEffect.h"
#include "Apply/Visual.h"
#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Body.h"
#include "Mapper/Clothing.h"
#include "Mapper/Ini.h"
#include "Mapper/Magic.h"

#include <cmath>
#include <string>

namespace
{
    namespace A = Longwinter::Apply;
    namespace E = Longwinter::Engine::Thermal;
    namespace M = Longwinter::Mapper;

    // The round-8 blizzard (Longwinter.log 20261125-062628, L1476-L1537):
    // place -55, raw wind -14.71, soaked.
    E::ThermalInput Blizzard(float insulation, float sealing)
    {
        E::ThermalInput in;
        in.ambient_temp = -55.0f;
        in.wind_raw = -14.71f;
        in.clothing_insulation = insulation;
        in.clothing_sealing = sealing;
        // D342: the round's snow soaked it (1.0); the snow now stops at its ceiling.
        in.wetness = M::MapperParams{}.teto_neve_molhado;
        in.wet_weight = 1.0f;
        in.delta_seconds = 3.0f;
        in.open_sky = true;
        return in;
    }

    struct Run
    {
        float body = 0.0f;
        int ticks_to_death_border = -1; // first tick at or under -90
        bool monotone = true;
    };

    Run Walk(E::ThermalInput in, const E::ThermalParams& params, int ticks, float start = 0.0f)
    {
        Run run;
        in.prev_body_temp = start;
        for (int i = 0; i < ticks; ++i) {
            const E::ThermalOutput out = E::Tick(in, params);
            if (out.body_temp > in.prev_body_temp + 1e-4f) {
                run.monotone = false;
            }
            in.prev_body_temp = out.body_temp;
            in.prev_exposure_debt = out.exposure_debt;
            if (run.ticks_to_death_border < 0 && out.body_temp <= -90.0f) {
                run.ticks_to_death_border = i + 1;
            }
        }
        run.body = in.prev_body_temp;
        return run;
    }

    bool Has(const std::string& text, const char* piece)
    {
        return text.find(piece) != std::string::npos;
    }

    std::string StageText(E::Stage stage, float body)
    {
        E::ThermalOutput out;
        out.stage = stage;
        out.body_temp = body;
        A::ConsequenceInput in;
        A::ConsequenceParams params;
        A::ConsequenceState state;
        state.faint_cooldown = 1000.0f;
        const A::Consequences c = A::Evaluate(out, in, params, state);
        return A::StageEffectText(stage, c, params, E::Difficulty::Intermediario);
    }
}

// --- D262: extreme cold in the open ---

LW_TEST(Fase14B_Extreme_TheRound8BlizzardIsWhole)
{
    const E::ThermalParams params;
    const E::ThermalInput in = Blizzard(32.0f, 0.20f);
    LW_CHECK_NEAR(E::ExtremeColdPlace(in, params), -69.71f, 0.01f);
    LW_CHECK_NEAR(E::ExtremeColdShare(in, params), 1.0f, 1e-6f);
    // The sealing does not take a player out of it: the place reads the wind whole.
    LW_CHECK_NEAR(E::ExtremeColdShare(Blizzard(32.0f, 1.0f), params), 1.0f, 1e-6f);
}

LW_TEST(Fase14B_Extreme_FurInTheBlizzardKeepsFallingToTheFaint)
{
    // Round 8: fur on the body only (insulation 32, sealing 0.20) settled at
    // -79.67 (assenta, L1537) and stopped short of Death. Now it falls on.
    const E::ThermalParams params;
    const Run fur = Walk(Blizzard(32.0f, 0.20f), params, 1200);
    LW_CHECK(fur.monotone);
    LW_CHECK(fur.ticks_to_death_border > 0);
    LW_CHECK(fur.body <= -90.0f);
    // The settled target the reading shows is past the Death border.
    E::ThermalInput probe = Blizzard(32.0f, 0.20f);
    probe.prev_body_temp = -60.0f;
    probe.delta_seconds = 3.0f * 100000.0f;
    LW_CHECK(E::Tick(probe, params).body_temp <= -99.0f);
}

LW_TEST(Fase14B_Extreme_IronGetsThereSoonerThanFur)
{
    // T238/T240 passed: iron against fur is a gap you feel. It stays one.
    E::ThermalParams params;
    const Run iron = Walk(Blizzard(9.0f, 0.10f), params, 1200);
    const Run fur = Walk(Blizzard(32.0f, 0.20f), params, 1200);
    LW_CHECK(iron.ticks_to_death_border > 0 && fur.ticks_to_death_border > 0);
    LW_CHECK(static_cast<float>(fur.ticks_to_death_border) >= 1.3f * static_cast<float>(iron.ticks_to_death_border));
}

LW_TEST(Fase14B_Extreme_NoClothingStopsIt)
{
    // Dry, the best set there is: slower still, never a plateau.
    const E::ThermalParams params;
    E::ThermalInput best = Blizzard(500.0f, 1.0f);
    best.wetness = 0.0f;
    const Run run = Walk(best, params, 4000);
    LW_CHECK(run.monotone);
    LW_CHECK(run.ticks_to_death_border > 0);
    const E::ThermalOutput out = E::Tick(best, params);
    LW_CHECK(out.extreme_brake < 1.0f && out.extreme_brake > 0.0f);
}

LW_TEST(Fase14B_Extreme_CalmSnowfallFireAndSkinStayOut)
{
    const E::ThermalParams params;
    // A calm snowfall: the place alone, no wind.
    E::ThermalInput calm = Blizzard(32.0f, 0.20f);
    calm.wind_raw = 0.0f;
    LW_CHECK_NEAR(E::ExtremeColdShare(calm, params), 0.0f, 1e-6f);
    // A fire close by lifts the place out of it.
    E::ThermalInput fire = Blizzard(32.0f, 0.20f);
    fire.heat_sources.push_back({ 53.0f, 1.0f });
    LW_CHECK_NEAR(E::ExtremeColdShare(fire, params), 0.0f, 1e-6f);
    // The Adept skin of round 8 (+30, L1401-L1449): the place goes to -39.7,
    // out of the rule, and the alteration spell does what it did (passed).
    E::ThermalInput skin = Blizzard(22.0f, 0.40f);
    skin.magic_bonus = 30.0f;
    LW_CHECK_NEAR(E::ExtremeColdShare(skin, params), 0.0f, 1e-6f);
    const E::ThermalOutput out = E::Tick(skin, params);
    LW_CHECK_NEAR(out.extreme_cold, 0.0f, 1e-6f);
    LW_CHECK_NEAR(out.extreme_brake, 1.0f, 1e-6f);
}

LW_TEST(Fase14B_Extreme_LineBetweenTheEdgesAndOff)
{
    E::ThermalParams params;
    E::ThermalInput in = Blizzard(32.0f, 0.20f);
    in.wind_raw = -8.0f; // place -63, halfway between -58 and -68
    LW_CHECK_NEAR(E::ExtremeColdShare(in, params), 0.5f, 1e-4f);
    params.extremo_inicio = -200.0f; // off
    params.extremo_pleno = -210.0f;
    LW_CHECK_NEAR(E::ExtremeColdShare(Blizzard(32.0f, 0.20f), params), 0.0f, 1e-6f);
    // A shelter or an interior is out of the open: no rule.
    E::ThermalInput roof = Blizzard(32.0f, 0.20f);
    roof.open_sky = false;
    LW_CHECK_NEAR(E::ExtremeColdShare(roof, E::ThermalParams{}), 0.0f, 1e-6f);
    // Off, the round-8 plateau is back: fur settles short of Death.
    const Run fur = Walk(Blizzard(32.0f, 0.20f), params, 2000);
    LW_CHECK(fur.body > -90.0f);
}

// --- D263: the damage floor, said in the stage text ---

LW_TEST(Fase14B_Floor_TheStageTextSaysWhereTheHealthStops)
{
    const std::string hypo = StageText(E::Stage::Hipotermia, -80.0f);
    LW_CHECK(Has(hypo, "down to 10% and no further"));
    const std::string freezing = StageText(E::Stage::Congelando, -60.0f);
    LW_CHECK(Has(freezing, "down to 10% and no further"));
    // Death has its own ending (faint or worse), no floor sentence.
    LW_CHECK(!Has(StageText(E::Stage::Morte, -95.0f), "no further"));
    // No damage, no floor sentence.
    LW_CHECK(!Has(StageText(E::Stage::Fresco, -10.0f), "no further"));
}

// --- D264: no drying while getting wet ---

LW_TEST(Fase14B_Wet_RainByTheForgeWarmsButDoesNotDry)
{
    // Round 8, L215-L232: rain, a forge close by, dry_heat 0.02569 against
    // wetting 0.01720 - the clothing dried in the rain.
    const M::MapperParams params;
    M::WetnessEnvironment env;
    env.exposed_rain = true;
    env.heat_received = 60.0f;
    env.ambient_temp = 5.0f;
    const M::WetnessStep step = M::StepWetnessDetailed(0.77f, 0.20f, env, 3.0f, params);
    LW_CHECK(step.wetting > 0.0f);
    LW_CHECK(step.drying_held);
    LW_CHECK_NEAR(step.drying, 0.0f, 1e-9f);
    LW_CHECK_NEAR(step.dry_heat, 0.0f, 1e-9f);
    LW_CHECK(step.wetness > 0.77f);
    // Off, the forge beats the rain as before (D160).
    M::MapperParams old = params;
    old.molhando_nao_seca = false;
    const M::WetnessStep before = M::StepWetnessDetailed(0.77f, 0.20f, env, 3.0f, old);
    LW_CHECK(!before.drying_held);
    LW_CHECK(before.wetness < 0.77f);
}

LW_TEST(Fase14B_Wet_DriesWhenTheWettingIsZero)
{
    const M::MapperParams params;
    M::WetnessEnvironment env; // out of the rain, by the forge
    env.heat_received = 60.0f;
    env.ambient_temp = 5.0f;
    const M::WetnessStep step = M::StepWetnessDetailed(0.77f, 0.20f, env, 3.0f, params);
    LW_CHECK(!step.drying_held);
    LW_CHECK(step.drying > 0.0f);
    LW_CHECK(step.wetness < 0.77f);
    // Rain fully stopped by the sealing: nothing wets, so it dries.
    M::WetnessEnvironment sealed = env;
    sealed.exposed_rain = true;
    const M::WetnessStep closed = M::StepWetnessDetailed(0.77f, 1.0f, sealed, 3.0f, params);
    LW_CHECK_NEAR(closed.wetting, 0.0f, 1e-9f);
    LW_CHECK(!closed.drying_held);
}

LW_TEST(Fase14B_Wet_StandingWaterHoldsTheDrying)
{
    const M::MapperParams params;
    M::WetnessEnvironment env;
    env.heat_received = 60.0f;
    env.ambient_temp = 5.0f;
    env.water_depth_m = 0.40f; // the legs
    // Under the band's ceiling the water wets: the forge dries nothing.
    const M::WetnessStep step = M::StepWetnessDetailed(0.20f, 0.20f, env, 3.0f, params);
    LW_CHECK(step.water_band == M::WaterBand::Pernas);
    LW_CHECK(step.drying_held);
    LW_CHECK(step.wetness > 0.20f);
    // Wetter than the band (out of a swim) the water wets nothing: it dries.
    const M::WetnessStep over = M::StepWetnessDetailed(0.80f, 0.20f, env, 3.0f, params);
    LW_CHECK(!over.drying_held);
    LW_CHECK(over.wetness < 0.80f);
}

// --- D265: the soothe recharge ---

LW_TEST(Fase14B_Soothe_SevenCastsInARowDoNotZeroTheCold)
{
    // Round 8, L1344-L1398: seven Adept soothes in 36 s lifted 177 degrees
    // in all. Now the first lifts and the rest wait for the recharge.
    const M::MapperParams params;
    float body = -77.93f;
    float debt = 114.99f;
    float since = 1.0e9f;
    float lifted = 0.0f;
    const float gaps[] = { 0.0f, 8.0f, 6.0f, 6.0f, 6.0f, 4.0f, 5.0f };
    int held = 0;
    for (const float gap : gaps) {
        since += gap;
        const M::Relief r = M::SootheGated(body, debt, M::MagicTier::Adepto, since, params);
        body = r.body_temp;
        debt = r.exposure_debt;
        lifted += r.applied;
        if (r.applied > 0.0f) {
            since = 0.0f;
        }
        held += r.held ? 1 : 0;
    }
    LW_CHECK_NEAR(lifted, 35.0f, 1e-4f);
    LW_CHECK_EQ(held, 6);
    LW_CHECK_NEAR(body, -42.93f, 1e-3f);
    LW_CHECK_NEAR(debt, 114.99f + 35.0f, 1e-3f); // held casts owe nothing
}

LW_TEST(Fase14B_Soothe_WorksAgainAfterTheRechargeAndOff)
{
    M::MapperParams params;
    const M::Relief again = M::SootheGated(-60.0f, 0.0f, M::MagicTier::Novato, 60.0f, params);
    LW_CHECK(!again.held);
    LW_CHECK_NEAR(again.applied, 15.0f, 1e-4f);
    const M::Relief early = M::SootheGated(-60.0f, 0.0f, M::MagicTier::Novato, 59.0f, params);
    LW_CHECK(early.held);
    LW_CHECK_NEAR(early.applied, 0.0f, 1e-9f);
    params.magia_alivio_recarga = 0.0f; // no recharge
    LW_CHECK(!M::SootheGated(-60.0f, 0.0f, M::MagicTier::Novato, 0.0f, params).held);
}

LW_TEST(Fase14B_Soothe_ThePlayerReadsTheLoanAndTheWait)
{
    M::Relief lent;
    lent.applied = 10.0f;
    LW_CHECK(Has(M::ReliefText(lent), "borrowed"));
    M::Relief wait;
    wait.held = true;
    LW_CHECK(Has(M::ReliefText(wait), "no warmth left"));
    LW_CHECK(M::ReliefText(M::Relief{}) == nullptr);
}

// --- D266: the ice sound ---

LW_TEST(Fase14B_Ice_OncePerChangeInTheDeepCold)
{
    const A::VisualParams params;
    const A::ScreenTarget none{};
    const A::ScreenTarget l1{ A::VisualSide::Cold, 1, 0.33f };
    const A::ScreenTarget l2{ A::VisualSide::Cold, 2, 0.66f };
    const A::ScreenTarget l3{ A::VisualSide::Cold, 3, 1.0f };
    const A::ScreenTarget hot{ A::VisualSide::Hot, 3, 1.0f };
    LW_CHECK(!A::IceSoundOn(none, l1, params)); // Freezing is under the level
    LW_CHECK(A::IceSoundOn(l1, l2, params));
    LW_CHECK(A::IceSoundOn(l2, l3, params));
    LW_CHECK(A::IceSoundOn(l3, l2, params)); // easing is a change too
    LW_CHECK(!A::IceSoundOn(l2, l2, params)); // no change, no loop
    LW_CHECK(!A::IceSoundOn(l2, none, params));
    LW_CHECK(!A::IceSoundOn(none, hot, params));
    A::VisualParams low = params;
    low.som_gelo_nivel = 1;
    LW_CHECK(A::IceSoundOn(none, l1, low));
    A::VisualParams off = params;
    off.som_gelo_ligado = false;
    LW_CHECK(!A::IceSoundOn(l1, l2, off));
}

// --- the .ini keys ---

LW_TEST(Fase14B_Ini_TheNewKeysApply)
{
    using namespace Longwinter::Mapper;
    MapperParams mapper;
    E::ThermalParams thermal;
    A::ConsequenceParams consequences;
    DebugFlags debug;
    A::VisualParams visual;
    const auto result = ApplyIni(Ini::Parse("[Modelo]\nfExtremoInicio = -60\nfExtremoPleno = -75\nfExtremoAlvo = -95\nfExtremoFreio = 3\n"
                                            "[Umidade]\nbMolhandoNaoSeca = 0\n"
                                            "[Magia]\nfAlivioRecarga = 30\n"
                                            "[Visual]\nbSomGelo = 0\niSomGeloNivel = 3\nfSomGeloVolume = 0.5\nsSomGelo = Skyrim.esm|03DDBC\n"),
        mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(result.applied, 10);
    LW_CHECK_EQ(result.rejected, 0);
    LW_CHECK_NEAR(thermal.extremo_inicio, -60.0f, 1e-6f);
    LW_CHECK_NEAR(thermal.extremo_pleno, -75.0f, 1e-6f);
    LW_CHECK_NEAR(thermal.extremo_alvo, -95.0f, 1e-6f);
    LW_CHECK_NEAR(thermal.extremo_freio, 3.0f, 1e-6f);
    LW_CHECK(!mapper.molhando_nao_seca);
    LW_CHECK_NEAR(mapper.magia_alivio_recarga, 30.0f, 1e-6f);
    LW_CHECK(!visual.som_gelo_ligado);
    LW_CHECK_EQ(visual.som_gelo_nivel, 3);
    LW_CHECK_NEAR(visual.som_gelo_volume, 0.5f, 1e-6f);
    LW_CHECK_EQ(visual.som_gelo.local_id, 0x03DDBCu);
    const auto bad = ApplyIni(Ini::Parse("[Visual]\niSomGeloNivel = 4\n"), mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(bad.rejected, 1);
}
// --- the numbers the MEDIDO reads (Dev/MEDIDO-fase-14-B.md, by script) ---

LW_TEST(Fase14B_Medido_Numbers)
{
    struct Case { const char* name; float ins; float seal; float wet; };
    const Case cases[] = {
        { "fur_body_wet", 32.0f, 0.20f, 1.0f },
        { "iron_wet", 9.0f, 0.10f, 1.0f },
        { "fur_body_dry", 32.0f, 0.20f, 0.0f },
        { "best_dry", 500.0f, 1.0f, 0.0f },
    };
    E::ThermalParams off;
    off.extremo_inicio = -200.0f;
    for (const Case& c : cases) {
        E::ThermalInput in = Blizzard(c.ins, c.seal);
        in.wetness = c.wet;
        const Run now = Walk(in, E::ThermalParams{}, 6000);
        const Run before = Walk(in, off, 6000);
        const E::ThermalOutput o = E::Tick(in, E::ThermalParams{});
        std::cerr << "MEDIDO14B blizzard case=" << c.name << " ins=" << c.ins << " seal=" << c.seal << " wet=" << c.wet
                  << " share=" << o.extreme_cold << " brake=" << o.extreme_brake
                  << " min_to_-90=" << (now.ticks_to_death_border < 0 ? -1.0f : now.ticks_to_death_border * 3.0f / 60.0f)
                  << " plateau_rule_off=" << before.body << "\n";
        LW_CHECK(now.ticks_to_death_border > 0);
    }
    const M::MapperParams mp;
    float body = -77.93f, debt = 114.99f, since = 1.0e9f;
    const float gaps[] = { 0.0f, 8.0f, 6.0f, 6.0f, 6.0f, 4.0f, 5.0f };
    for (const float gap : gaps) {
        since += gap;
        const M::Relief r = M::SootheGated(body, debt, M::MagicTier::Adepto, since, mp);
        std::cerr << "MEDIDO14B soothe since=" << (since > 1.0e8f ? -1.0f : since) << " applied=" << r.applied
                  << " held=" << r.held << " body=" << r.body_temp << " debt=" << r.exposure_debt << "\n";
        body = r.body_temp;
        debt = r.exposure_debt;
        if (r.applied > 0.0f) {
            since = 0.0f;
        }
    }
    M::WetnessEnvironment env;
    env.exposed_rain = true;
    env.heat_received = 60.0f;
    env.ambient_temp = 5.0f;
    M::MapperParams old = mp;
    old.molhando_nao_seca = false;
    float a = 0.77f, b = 0.77f;
    for (int i = 0; i < 20; ++i) {
        a = M::StepWetness(a, 0.20f, env, 3.0f, mp);
        b = M::StepWetness(b, 0.20f, env, 3.0f, old);
    }
    std::cerr << "MEDIDO14B rain_forge_60s start=0.77 now=" << a << " rule_off=" << b << "\n";
}
