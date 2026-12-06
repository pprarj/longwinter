// test_conserto_r10b.cpp
// Longwinter - conserto da rodada 10, etapa B: the body (D335-D341).
//
// The lined tent lets wet clothing warm (D335); the wet loss curve and the
// wet clothing in the warm (D336); the water's share of the wetness (D337);
// the cooling wind's hold by tier (D338); the clothing at the fire (D339);
// the cold damage warning and its line (D341).

#include "TestFramework.h"

#include "Apply/Intro.h"
#include "Apply/StageEffect.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Body.h"
#include "Mapper/Camp.h"
#include "Mapper/Magic.h"
#include "Mapper/MapperParams.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace
{
    namespace E = Longwinter::Engine::Thermal;
    namespace M = Longwinter::Mapper;
    namespace A = Longwinter::Apply;

    // Round 10, 14:59-15:04 (log 20261127-143736): inside the Special lined
    // tent, floor -35, the starting robe (12.6), soaked, no fire, the body in
    // Hypothermia.
    E::ThermalInput LinedTentSoaked()
    {
        E::ThermalInput in;
        in.ambient_temp = -35.0f;
        in.clothing_insulation = 12.6f;
        in.clothing_sealing = 0.2f;
        in.wetness = 0.9f;
        in.wet_weight = 1.0f;
        in.race = E::PlayableRace::Nord;
        in.prev_body_temp = -77.6f;
        in.delta_seconds = 3.0f;
        return in;
    }
}

// D335: the bench case - Forrada in the cold, the player inside, soaked: the
// exposure falls (the body warms). Without the release it is held (D156).
// D342: snow wets up to its ceiling and no further, out of a swim it dries
// down to it; rain still soaks.
LW_TEST(ConsertoR10B_Snow_StopsUnderSoaked)
{
    const M::MapperParams m;
    M::WetnessEnvironment snow;
    snow.exposed_snow = true;
    snow.air_temp = 0.0f;
    snow.ambient_temp = -10.0f;
    float w = 0.0f;
    for (int i = 0; i < 2000; ++i) {
        w = M::StepWetnessDetailed(w, 0.0f, snow, 3.0f, m).wetness;
    }
    LW_CHECK(w <= m.teto_neve_molhado + 1e-5f && w >= m.teto_neve_molhado - 0.01f);
    LW_CHECK(w < m.nivel_encharcado);
    float swum = 1.0f;
    for (int i = 0; i < 4000; ++i) {
        swum = M::StepWetnessDetailed(swum, 0.0f, snow, 3.0f, m).wetness;
    }
    LW_CHECK(swum < 1.0f && swum >= m.teto_neve_molhado - 0.01f);
    M::WetnessEnvironment rain = snow;
    rain.exposed_snow = false;
    rain.exposed_rain = true;
    float r = 0.0f;
    for (int i = 0; i < 2000; ++i) {
        r = M::StepWetnessDetailed(r, 0.0f, rain, 3.0f, m).wetness;
    }
    LW_CHECK(r >= m.nivel_encharcado);
    std::printf("  [D342] snow settles %.3f, out of a swim %.3f, rain %.3f\n", w, swum, r);
}

LW_TEST(ConsertoR10B_LinedTent_SoakedBodyWarms)
{
    const E::ThermalParams t;
    E::ThermalInput in = LinedTentSoaked();
    LW_CHECK(E::WetColdHoldsWarming(in, t));
    const float held = E::Tick(in, t).body_temp;
    LW_CHECK(held <= in.prev_body_temp + 1e-4f);
    in.wet_hold_released = true;
    LW_CHECK(!E::WetColdHoldsWarming(in, t));
    float body = in.prev_body_temp;
    for (int i = 0; i < 100; ++i) { // five game minutes of ticks
        in.prev_body_temp = body;
        body = E::Tick(in, t).body_temp;
    }
    LW_CHECK(body > -70.0f); // out of Hypothermia (D074 line at -70)
    std::printf("  [D335] lined tent soaked: held %.2f; released -77.60 -> %.2f in 100 ticks\n", held, body);

    const M::MapperParams m;
    LW_CHECK(M::MaterialValuesOf(M::ShelterMaterial::Forrada, m).solta_molhado);
    LW_CHECK(!M::MaterialValuesOf(M::ShelterMaterial::Encerada, m).solta_molhado);
    LW_CHECK(!M::MaterialValuesOf(M::ShelterMaterial::Simples, m).solta_molhado);
}

// D336: soaked clothing loses its insulation; damp stays near the old line.
LW_TEST(ConsertoR10B_WetCold_SoakedLosesTheInsulation)
{
    const E::ThermalParams t;
    LW_CHECK_NEAR(E::WetInsulationLoss(1.0f, t), 1.0, 1e-6);
    LW_CHECK_NEAR(E::WetInsulationLoss(0.0f, t), 0.0, 1e-6);
    LW_CHECK_NEAR(E::WetInsulationLoss(0.3f, t), std::pow(0.3, 1.5), 1e-5);
    LW_CHECK(std::fabs(E::WetInsulationLoss(0.3f, t) - 0.15f) < 0.02f); // the damp end barely moves
    E::ThermalInput fur;
    fur.clothing_insulation = 54.4f;
    LW_CHECK_NEAR(E::EffectiveInsulation(fur, 1.0f, t), 0.0, 1e-4);
    LW_CHECK_NEAR(E::EffectiveInsulation(fur, 0.0f, t), 54.4, 1e-4);
    // In the cold the soaked fur gives nothing back: the target is the place.
    LW_CHECK_NEAR(E::ClothedTarget(-40.0f, E::EffectiveInsulation(fur, 1.0f, t), t, 1.0f), -40.0, 1e-3);
    std::printf("  [D336] loss at 0.3/0.6/1.0: %.3f %.3f %.3f\n", E::WetInsulationLoss(0.3f, t),
        E::WetInsulationLoss(0.6f, t), E::WetInsulationLoss(1.0f, t));
}

// D336: in the warm, soaked clothing no longer traps the heat - it cools.
LW_TEST(ConsertoR10B_WetHeat_SoakedClothingCools)
{
    const E::ThermalParams t;
    const float dry = E::ClothedTarget(36.0f, 54.4f, t, 0.0f);
    E::ThermalInput fur;
    fur.clothing_insulation = 54.4f;
    const float soaked = E::ClothedTarget(36.0f, E::EffectiveInsulation(fur, 1.0f, t), t, 1.0f);
    LW_CHECK(dry > 36.0f);
    LW_CHECK(soaked < 36.0f);
    LW_CHECK_NEAR(soaked, 36.0 * (1.0 - 0.30), 1e-3);
    E::ThermalParams off = t;
    off.molhado_resfria_calor = 0.0f;
    LW_CHECK_NEAR(E::ClothedTarget(36.0f, 0.0f, off, 1.0f), 36.0, 1e-4);
    std::printf("  [D336] fire env 36: dry fur %.2f, soaked fur %.2f\n", dry, soaked);
}

// D339: the clothing at the fire - the gap widens, the order stays.
LW_TEST(ConsertoR10B_ClothingAtTheFire_GapWidens)
{
    const E::ThermalParams t;
    E::ThermalParams before = t;
    before.calor_retido_maximo = 0.5f;
    before.calor_retido_meia = 64.0f;
    LW_CHECK_NEAR(E::HeatRetention(64.0f, t), E::HeatRetention(64.0f, before), 1e-5); // the forge's hide set
    const float fur = E::ClothedTarget(36.0f, 54.4f, t);
    const float robe = E::ClothedTarget(36.0f, 12.6f, t);
    const float fur0 = E::ClothedTarget(36.0f, 54.4f, before);
    const float robe0 = E::ClothedTarget(36.0f, 12.6f, before);
    LW_CHECK_NEAR(fur0, 44.27, 0.01); // what round 10 logged (assenta, 112653:530)
    LW_CHECK_NEAR(robe0, 38.96, 0.01); // (112653:605)
    LW_CHECK(fur > robe);
    LW_CHECK(fur - robe > fur0 - robe0 + 0.25f);
    LW_CHECK(fur - robe < 2.0f * (fur0 - robe0)); // a little, not double
    std::printf("  [D339] fur %.2f robe %.2f gap %.2f (was %.2f %.2f gap %.2f)\n", fur, robe, fur - robe, fur0, robe0,
        fur0 - robe0);
}

// D337: the water's share of the wetness - a swim is all water, drying keeps
// the share, rain on top lowers it; the water reaches the body whole.
LW_TEST(ConsertoR10B_WaterShare_SurvivesDryingAndMildRegion)
{
    M::WetnessStep step;
    step.wetness = 1.0f;
    LW_CHECK_NEAR(M::StepWaterShare(0.0f, 0.2f, step, true), 1.0, 1e-6);
    step.wetness = 0.8f; // drying on the ice
    LW_CHECK_NEAR(M::StepWaterShare(1.0f, 1.0f, step, false), 1.0, 1e-6);
    step.wetness = 0.9f; // the rain adds 0.1 on top of 0.8 of water
    step.wetting = 0.01f;
    LW_CHECK_NEAR(M::StepWaterShare(1.0f, 0.8f, step, false), 0.8 / 0.9, 1e-5);
    step.wetting = 0.0f; // wading: standing water adds water
    step.water_wetting = 0.02f;
    step.wetness = 0.5f;
    LW_CHECK_NEAR(M::StepWaterShare(0.0f, 0.3f, step, false), 0.2 / 0.5, 1e-5);
    step.water_wetting = 0.0f;
    step.wetness = 0.0f;
    LW_CHECK_NEAR(M::StepWaterShare(1.0f, 0.1f, step, false), 0.0, 1e-6);
    // Round 10: mild cell (0.825), weight 0.175 for the sky's water.
    LW_CHECK_NEAR(M::WaterWetWeight(1.0f, 0.175f), 1.0, 1e-6);
    LW_CHECK_NEAR(M::WaterWetWeight(0.0f, 0.175f), 0.175, 1e-6);
    LW_CHECK_NEAR(M::WaterWetWeight(0.5f, 0.175f), 0.5875, 1e-5);
    // Only where the place is cold: the mild night of D166 (-15) keeps the
    // mild weight; the round 10 coast (-24.6, -30) gets the water whole.
    const M::MapperParams m;
    LW_CHECK_NEAR(M::ColdWaterFactor(-15.0f, m), 0.0, 1e-6);
    LW_CHECK_NEAR(M::ColdWaterFactor(5.0f, m), 0.0, 1e-6);
    LW_CHECK_NEAR(M::ColdWaterFactor(-20.0f, m), 0.5, 1e-5);
    LW_CHECK(M::ColdWaterFactor(-24.56f, m) > 0.95f);
    LW_CHECK_NEAR(M::ColdWaterFactor(-30.0f, m), 1.0, 1e-6);
}

// D338: the cooling wind holds a share of the rise by tier; the Adept holds
// as D289, the Novice lets the body rise, slower.
LW_TEST(ConsertoR10B_CoolingWind_HoldShareByTier)
{
    const E::ThermalParams t;
    E::ThermalInput in;
    in.ambient_temp = 36.0f;
    in.clothing_insulation = 12.6f;
    in.race = E::PlayableRace::Nord;
    in.prev_body_temp = 20.0f;
    in.delta_seconds = 3.0f;
    const float free_body = E::Tick(in, t).body_temp;
    LW_CHECK(free_body > 20.0f);
    const auto body_with = [&](float share) {
        E::ThermalInput probe = in;
        probe.magic_bonus -= M::CoolingHold(in, t, share);
        return E::Tick(probe, t).body_temp;
    };
    const float adept = body_with(1.0f);
    const float apprentice = body_with(0.7f);
    const float novice = body_with(0.4f);
    LW_CHECK(adept <= 20.0f + 1e-3f);
    LW_CHECK(novice > 20.0f + 1e-3f);
    LW_CHECK(novice < free_body);
    LW_CHECK(apprentice < novice);
    LW_CHECK(apprentice > adept);
    LW_CHECK_NEAR(novice - 20.0f, (free_body - 20.0f) * 0.6f, 0.02);
    LW_CHECK_NEAR(M::CoolingHold(in, t, 0.0f), 0.0, 1e-6);
    const M::MapperParams m;
    LW_CHECK_NEAR(M::TierDegrees(m.magia_vento_segura_fracao, M::MagicTier::Novato), 0.40, 1e-6);
    LW_CHECK_NEAR(M::TierDegrees(m.magia_vento_segura_fracao, M::MagicTier::Adepto), 1.0, 1e-6);
    std::printf("  [D338] body 20 -> free %.3f novice %.3f apprentice %.3f adept %.3f\n", free_body, novice,
        apprentice, adept);
}

// D341: the warning when the cold starts to wound, at most once per interval.
LW_TEST(ConsertoR10B_DamageWarning_OnStartWithCooldown)
{
    A::IntroParams p;
    p.aviso_dano_intervalo_segundos = 120.0f;
    A::DamageWarningState s;
    LW_CHECK(!A::StepDamageWarning(s, false, 3.0f, p));
    LW_CHECK(A::StepDamageWarning(s, true, 3.0f, p)); // starts
    LW_CHECK(!A::StepDamageWarning(s, true, 3.0f, p)); // goes on
    LW_CHECK(!A::StepDamageWarning(s, false, 3.0f, p));
    LW_CHECK(!A::StepDamageWarning(s, true, 3.0f, p)); // starts again inside the interval
    for (int i = 0; i < 40; ++i) {
        A::StepDamageWarning(s, false, 3.0f, p);
    }
    LW_CHECK(A::StepDamageWarning(s, true, 3.0f, p)); // past it
    A::IntroParams off = p;
    off.aviso_dano = false;
    A::DamageWarningState s2;
    LW_CHECK(!A::StepDamageWarning(s2, true, 3.0f, off));
}

// D341: the damage named in its own Active Effects line while it bites.
LW_TEST(ConsertoR10B_ColdDamageLine_NamesTheDamage)
{
    const A::ConsequenceParams cp;
    const std::string freezing = A::ColdDamageEffectText(E::Stage::Congelando, cp, E::Difficulty::Intermediario);
    const std::string hypo = A::ColdDamageEffectText(E::Stage::Hipotermia, cp, E::Difficulty::Intermediario);
    LW_CHECK(!freezing.empty());
    LW_CHECK(!hypo.empty());
    LW_CHECK(freezing.find("wounding") != std::string::npos);
    LW_CHECK(A::ColdDamageEffectText(E::Stage::Morno, cp, E::Difficulty::Intermediario).empty());
    LW_CHECK(A::ColdDamageEffectText(E::Stage::ComFrio, cp, E::Difficulty::Intermediario).empty());
    std::printf("  [D341] %s\n", hypo.c_str());
}
