// test_apply_npc.cpp
// The NPC table: no damage, no death, at any level, in any stage. The first
// case fails the day someone lets any of the player's consequences through -
// it feeds the table the worst output the core can give, on every level,
// with lethal heat switched on.

#include "TestFramework.h"

#include "Apply/NpcConsequences.h"
#include "Engine/Thermal/StageTable.h"

#include <array>

using namespace Longwinter::Apply;
using namespace Longwinter::Engine::Thermal;

namespace
{
    constexpr std::array kLevels{ Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista };
    constexpr std::array kStages{ Stage::Morte, Stage::Hipotermia, Stage::Congelando, Stage::ComFrio, Stage::Fresco,
        Stage::Morno, Stage::Quente, Stage::Superaquecido, Stage::Exaustao, Stage::Desmaio };

    float MidOf(Stage stage)
    {
        switch (stage) {
        case Stage::Morte: return -95.0f;
        case Stage::Hipotermia: return -80.0f;
        case Stage::Congelando: return -60.0f;
        case Stage::ComFrio: return -35.0f;
        case Stage::Fresco: return -10.0f;
        case Stage::Morno: return 10.0f;
        case Stage::Quente: return 35.0f;
        case Stage::Superaquecido: return 60.0f;
        case Stage::Exaustao: return 80.0f;
        case Stage::Desmaio: return 95.0f;
        }
        return 0.0f;
    }

    // The worst the core can hand over: the stage, a terminal frostbite
    // marker, a heavy debt and a bulky coat - everything the player's table
    // turns into a bite.
    ThermalOutput Worst(Stage stage)
    {
        ThermalOutput out;
        out.stage = stage;
        out.body_temp = MidOf(stage);
        out.frostbite_marker = true;
        out.exposure_debt = 500.0f;
        out.volume_penalty = { 0.3f, 0.3f, 0.3f };
        return out;
    }
}

LW_TEST(Apply_Npc_NeverDamaged_NeverKilled_AtAnyLevel_InAnyStage)
{
    ConsequenceParams params;
    params.calor_letal_ligado = true; // the harshest switch the player can flip

    int checked = 0;
    for (const Difficulty level : kLevels) {
        for (const Stage stage : kStages) {
            for (const bool transformed : { false, true }) {
                for (const float health : { 1.0f, 0.5f, 0.05f }) {
                    ConsequenceInput in;
                    in.difficulty = level;
                    in.health_fraction = health;
                    in.delta_seconds = 30.0f;
                    in.transformed = transformed;
                    const Consequences npc = EvaluateNpc(Worst(stage), in, params);

                    LW_CHECK_EQ(npc.health_damage, 0.0f);
                    LW_CHECK(!npc.kill);
                    LW_CHECK(!npc.faint);
                    LW_CHECK_EQ(npc.frostbite_health_penalty, 0.0f);
                    LW_CHECK_EQ(npc.cast_time_offset, 0.0f);
                    LW_CHECK_EQ(npc.volume.movimento, 0.0f);
                    LW_CHECK_EQ(npc.volume.velocidade_ataque_corpo_a_corpo, 0.0f);
                    LW_CHECK_EQ(npc.volume.tempo_de_puxar_arco, 0.0f);
                    LW_CHECK(npc.debt_band == DebtBand::Nenhuma);
                    ++checked;
                }
            }
        }
    }
    LW_CHECK_EQ(checked, 180);
}

// The control that makes the case above bite: the same worst output DOES
// damage, kill and faint the player - so "the NPC took nothing" is the NPC
// table at work, and not an input that never hurt anyone.
LW_TEST(Apply_Npc_TheSameInputHurtsThePlayer_PositiveControl)
{
    ConsequenceParams params;
    params.calor_letal_ligado = true;
    ConsequenceInput in;
    in.difficulty = Difficulty::Realista;
    in.delta_seconds = 30.0f;

    ConsequenceState state;
    LW_CHECK(Evaluate(Worst(Stage::Morte), in, params, state).kill);
    LW_CHECK(Evaluate(Worst(Stage::Hipotermia), in, params, state).health_damage > 0.0f);
    LW_CHECK(Evaluate(Worst(Stage::Hipotermia), in, params, state).frostbite_health_penalty > 0.0f);
    ConsequenceState fresh;
    const Consequences hot = Evaluate(Worst(Stage::Desmaio), in, params, fresh);
    LW_CHECK(hot.faint || hot.kill);
}

// What the NPC does feel is the player's magicka penalty, number for number -
// one rule for the cold's reach into magicka, whoever wears the body.
LW_TEST(Apply_Npc_FeelsTheMagickaPenalty_ExactlyAsThePlayer)
{
    ConsequenceParams params;
    for (const Difficulty level : kLevels) {
        for (const float body : { -30.0f, -60.0f, -80.0f, -95.0f, 10.0f }) {
            ThermalOutput out;
            out.body_temp = body;
            out.stage = ClassifyStage(body);
            ConsequenceInput in;
            in.difficulty = level;
            ConsequenceState state;
            const float player = Evaluate(out, in, params, state).magicka_regen_penalty;
            LW_CHECK_NEAR(EvaluateNpc(out, in, params).magicka_regen_penalty, player, 1e-7);
        }
    }
    ThermalOutput deep;
    deep.body_temp = -80.0f;
    deep.stage = ClassifyStage(deep.body_temp);
    LW_CHECK(EvaluateNpc(deep, ConsequenceInput{}, params).magicka_regen_penalty > 0.0f);
}
