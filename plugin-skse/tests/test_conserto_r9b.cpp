// test_conserto_r9b.cpp
// Longwinter - conserto da rodada 9, etapa B: the body, the spells and the
// skills (D309-D316).
//
// The hold after waking, and none in the water (D309); the clothing in the
// water (D310); the drink with the hands out (D311); the Soothe experience
// in the recharge (D314); no Survival experience in the camp blueprint
// (D316); the new keys.

#include "TestFramework.h"

#include "Apply/Consequences.h"
#include "Apply/Faint.h"
#include "Apply/Visual.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Ini.h"
#include "Mapper/Magic.h"
#include "Mapper/MapperParams.h"
#include "Mapper/Skill.h"

#include <string>

namespace
{
    namespace A = Longwinter::Apply;
    namespace E = Longwinter::Engine::Thermal;
    namespace M = Longwinter::Mapper;

    // Ticks of 3 s in Morte until the first faint; -1 = none in `limit`.
    int TicksToFaint(A::ConsequenceState state, bool in_water, int limit)
    {
        E::ThermalOutput out;
        out.stage = E::Stage::Morte;
        out.body_temp = -100.0f;
        A::ConsequenceInput in;
        in.delta_seconds = 3.0f;
        in.rescue_before_death = true;
        in.in_water = in_water;
        const A::ConsequenceParams params;
        for (int i = 1; i <= limit; ++i) {
            if (A::Evaluate(out, in, params, state).faint) {
                return i;
            }
        }
        return -1;
    }

    E::ThermalInput Swim(float insulation, bool swimming)
    {
        E::ThermalInput in;
        in.ambient_temp = -40.0f;
        in.wetness = 1.0f;
        in.wet_weight = 1.0f;
        in.is_swimming = swimming;
        in.clothing_insulation = insulation;
        in.prev_body_temp = 0.0f;
        in.delta_seconds = 3.0f;
        return in;
    }
}

// D309: the round's 60 s were 20 ticks of 3 s each time (log 161034); the
// hold counts the game unpaused, and it still does.
LW_TEST(ConsertoR9B_WakeHold_SixtySecondsOfTicks)
{
    A::ConsequenceState state;
    state.wake_hold = 60.0f;
    LW_CHECK_EQ(TicksToFaint(state, false, 100), 20);
}

// D309: in the water the hold is gone - the faint falls on the first tick.
LW_TEST(ConsertoR9B_WakeHold_NoneInTheWater)
{
    A::ConsequenceState state;
    state.wake_hold = 60.0f;
    LW_CHECK_EQ(TicksToFaint(state, true, 100), 1);
    A::ConsequenceParams params;
    LW_CHECK_NEAR(A::WakeHoldLeft(60.0f, 3.0f, false, params), 57.0f, 1e-5f);
    LW_CHECK_NEAR(A::WakeHoldLeft(60.0f, 3.0f, true, params), 0.0f, 1e-5f);
    params.resgate_intervalo_apos_acordar_agua_segundos = 10.0f;
    LW_CHECK_NEAR(A::WakeHoldLeft(60.0f, 3.0f, true, params), 10.0f, 1e-5f);
    LW_CHECK_NEAR(A::WakeHoldLeft(5.0f, 3.0f, true, params), 2.0f, 1e-5f);
}

// D309: the hold and the faint interval are two clocks - the interval still
// holds after the hold is over.
LW_TEST(ConsertoR9B_WakeHold_ApartFromTheInterval)
{
    A::ConsequenceState state;
    state.faint_cooldown = 30.0f;
    LW_CHECK_EQ(TicksToFaint(state, true, 100), 10);
}

// D310: swimming, the clothing does not protect - the clothed swimmer
// cools as the naked one; out of the water the clothing still counts.
LW_TEST(ConsertoR9B_ClothingInTheWater)
{
    // D336: the D310 rule on the straight half-loss it was measured with
    // (soaked now loses all of it, in the water and out).
    E::ThermalParams params;
    params.perda_por_molhado = 0.5f;
    params.perda_molhado_curva = 1.0f;
    const float wet_body = 1.0f;
    LW_CHECK_NEAR(E::EffectiveInsulation(Swim(30.0f, true), wet_body, params), 0.0f, 1e-6f);
    LW_CHECK_NEAR(E::EffectiveInsulation(Swim(30.0f, false), wet_body, params), 15.0f, 1e-5f);
    E::ThermalParams half = params;
    half.roupa_na_agua = 0.25f;
    LW_CHECK_NEAR(E::EffectiveInsulation(Swim(30.0f, true), wet_body, half), 7.5f, 1e-5f);
    // never more than soaked: a share above the soaked loss changes nothing
    half.roupa_na_agua = 1.0f;
    LW_CHECK_NEAR(E::EffectiveInsulation(Swim(30.0f, true), wet_body, half), 15.0f, 1e-5f);

    const float clothed = E::Tick(Swim(30.0f, true), params).body_temp;
    const float naked = E::Tick(Swim(0.0f, true), params).body_temp;
    LW_CHECK_NEAR(clothed, naked, 1e-5f);
    LW_CHECK(E::Tick(Swim(30.0f, false), params).body_temp > E::Tick(Swim(0.0f, false), params).body_temp);
}

// D311: the hands go down before the drink, out of a fight only.
LW_TEST(ConsertoR9B_Drink_HandsDownFirst)
{
    LW_CHECK(A::PlanDrink(false, false) == A::DrinkPlan::Play);
    LW_CHECK(A::PlanDrink(false, true) == A::DrinkPlan::Play);
    LW_CHECK(A::PlanDrink(true, false) == A::DrinkPlan::SheatheFirst);
    LW_CHECK(A::PlanDrink(true, true) == A::DrinkPlan::Skip);
    LW_CHECK(std::string(A::ToString(A::DrinkPlan::Skip)) == "combat_drawn");
    const A::VisualParams visual;
    // Conserto rodada 10 C (D345): the stop waits for the whole clip, 5.7.
    LW_CHECK_NEAR(visual.beber_idle_segundos, 5.7f, 1e-6f);
    LW_CHECK_NEAR(visual.beber_guardar_segundos, 3.0f, 1e-6f);
}

// D314: a Soothe cast in the recharge gives no Illusion experience; the
// window is the one SootheGated relieves in.
LW_TEST(ConsertoR9B_SootheXp_NotInTheRecharge)
{
    M::MapperParams params;
    LW_CHECK(!M::SootheGivesXp(0.0f, params));
    LW_CHECK(!M::SootheGivesXp(params.magia_alivio_recarga - 0.1f, params));
    LW_CHECK(M::SootheGivesXp(params.magia_alivio_recarga, params));
    LW_CHECK(M::SootheGivesXp(1.0e9f, params));
    for (float since : { 0.0f, 30.0f, 59.9f, 60.0f, 200.0f }) {
        const bool relieves = !M::SootheGated(-50.0f, 0.0f, M::MagicTier::Novato, since, params).held;
        LW_CHECK(M::SootheGivesXp(since, params) == relieves);
    }
    params.magia_alivio_recarga = 0.0f;
    LW_CHECK(M::SootheGivesXp(0.0f, params));
}

// D316: the camp blueprint on, the cold gives no Survival experience.
LW_TEST(ConsertoR9B_ColdXp_NotInTheBlueprint)
{
    const M::MapperParams params;
    M::ColdExposure cold;
    cold.environment = -20.0f;
    cold.stage = E::Stage::ComFrio;
    cold.real_seconds = 3.0f;
    M::SkillLocks locks;
    LW_CHECK(M::GrantCold(locks, cold, 10.0f, params).xp > 0.0f);
    cold.blueprint = true;
    M::SkillLocks fresh;
    const M::SkillGrant g = M::GrantCold(fresh, cold, 10.0f, params);
    LW_CHECK_NEAR(g.xp, 0.0f, 1e-9f);
    LW_CHECK(g.refused && std::string(g.refused) == "blueprint");
}

LW_TEST(ConsertoR9B_Ini_Keys)
{
    const auto ini = M::Ini::Parse("[Modelo]\nfRoupaNaAgua = 0.3\n[Desmaio]\nfIntervaloAposAcordarNaAgua = 20\n"
                                   "[Visual]\nfBeberGuardarSeg = 2.5\nfBeberIdleSeg = 2.2\n");
    M::MapperParams mapper;
    E::ThermalParams thermal;
    A::ConsequenceParams consequences;
    M::DebugFlags debug;
    A::VisualParams visual;
    const auto result = M::ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(result.rejected, 0);
    LW_CHECK_NEAR(thermal.roupa_na_agua, 0.3f, 1e-6f);
    LW_CHECK_NEAR(consequences.resgate_intervalo_apos_acordar_agua_segundos, 20.0f, 1e-6f);
    LW_CHECK_NEAR(visual.beber_guardar_segundos, 2.5f, 1e-6f);
    LW_CHECK_NEAR(visual.beber_idle_segundos, 2.2f, 1e-6f);
}

// D315: the animated fall - the package's times from the ACK, a late frame
// drops its sound, the black after the body.
LW_TEST(ConsertoR9B_Collapse_CuesFromTheAck)
{
    const A::ConsequenceParams params;
    LW_CHECK(params.resgate_queda_animada);
    LW_CHECK_EQ(A::CollapseCues(1.0f, 0u, params).fire, 0u);
    LW_CHECK_EQ(A::CollapseCues(2.40f, 0u, params).fire, A::kCollapseKnees);
    const A::CollapseStep late = A::CollapseCues(2.90f, 0u, params);
    LW_CHECK_EQ(late.fire, 0u);
    LW_CHECK_EQ(late.late, A::kCollapseKnees);
    LW_CHECK_EQ(A::CollapseCues(4.10f, A::kCollapseKnees, params).fire, A::kCollapseBody);
    LW_CHECK_EQ(A::CollapseCues(4.10f, A::kCollapseKnees | A::kCollapseBody, params).fire, 0u);
    LW_CHECK_EQ(A::CollapseCues(5.0f, A::kCollapseKnees | A::kCollapseBody, params).fire, A::kCollapseBlack);
    // a frame that skips past everything: the black still comes, the sounds are dropped
    const A::CollapseStep jump = A::CollapseCues(5.2f, 0u, params);
    LW_CHECK_EQ(jump.fire, A::kCollapseBlack);
    LW_CHECK_EQ(jump.late, A::kCollapseKnees | A::kCollapseBody);
    LW_CHECK(params.resgate_queda_escuro > params.resgate_queda_som_corpo);
}

LW_TEST(ConsertoR9B_Ini_CollapseKeys)
{
    const auto ini = M::Ini::Parse("[Desmaio]\nbQuedaAnimada = 0\nfQuedaAckEspera = 1.5\nfQuedaSomJoelhos = 2.0\n"
                                   "fQuedaVolumeJoelhos = 0.3\nfQuedaSomCorpo = 4.0\nfQuedaVolumeCorpo = 0.9\n"
                                   "fQuedaSomAtraso = 0.5\nfQuedaEscuro = 5.5\n");
    M::MapperParams mapper;
    E::ThermalParams thermal;
    A::ConsequenceParams consequences;
    M::DebugFlags debug;
    A::VisualParams visual;
    const auto result = M::ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(result.rejected, 0);
    LW_CHECK(!consequences.resgate_queda_animada);
    LW_CHECK_NEAR(consequences.resgate_queda_ack_espera, 1.5f, 1e-6f);
    LW_CHECK_NEAR(consequences.resgate_queda_som_joelhos, 2.0f, 1e-6f);
    LW_CHECK_NEAR(consequences.resgate_queda_volume_joelhos, 0.3f, 1e-6f);
    LW_CHECK_NEAR(consequences.resgate_queda_som_corpo, 4.0f, 1e-6f);
    LW_CHECK_NEAR(consequences.resgate_queda_volume_corpo, 0.9f, 1e-6f);
    LW_CHECK_NEAR(consequences.resgate_queda_som_atraso, 0.5f, 1e-6f);
    LW_CHECK_NEAR(consequences.resgate_queda_escuro, 5.5f, 1e-6f);
}
