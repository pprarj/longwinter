// test_apply_follower.cpp
// The follower table: the player's, with bleedout as the ceiling and nothing
// held that the save would keep. The first case fails the day a follower can
// die of the cold; the second, the day a follower stops going down where the
// player would have died.

#include "TestFramework.h"

#include "Apply/FollowerConsequences.h"
#include "Engine/Thermal/StageTable.h"

#include <array>

using namespace Longwinter::Apply;
using namespace Longwinter::Engine::Thermal;

namespace
{
    constexpr std::array kLevels{ Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista };

    ThermalOutput At(float body_temp, bool frostbite)
    {
        ThermalOutput out;
        out.body_temp = body_temp;
        out.stage = ClassifyStage(body_temp);
        out.frostbite_marker = frostbite;
        out.exposure_debt = 150.0f;
        out.volume_penalty = { 0.2f, 0.2f, 0.2f };
        return out;
    }

    constexpr std::array kBodies{ -95.0f, -80.0f, -60.0f, -35.0f, -10.0f, 10.0f, 35.0f, 60.0f, 80.0f, 95.0f };
}

// Down where the player would die, and never dead - at every level, in every
// stage, with lethal heat switched on.
LW_TEST(Apply_Follower_NeverKilled_GoesDownWhereThePlayerWouldDie)
{
    ConsequenceParams params;
    params.calor_letal_ligado = true;
    int downs = 0;
    for (const Difficulty level : kLevels) {
        for (const float body : kBodies) {
            ConsequenceInput in;
            in.difficulty = level;
            in.delta_seconds = 3.0f;
            ConsequenceState player_state;
            ConsequenceState follower_state;
            const Consequences player = Evaluate(At(body, false), in, params, player_state);
            const FollowerConsequences follower = EvaluateFollower(At(body, false), in, params, follower_state);
            LW_CHECK(!follower.consequences.kill);
            LW_CHECK_EQ(follower.down, player.kill);
            downs += follower.down ? 1 : 0;
        }
    }
    // D134: death by cold only on Realista (ColdRegime::Letal), death by
    // heat on Realista with the switch on: 1 cold + 1 heat.
    LW_CHECK_EQ(downs, 2);
}

// Everything that is not death and not held across a save is the player's,
// number for number: damage to the floor, faint, magicka, volume, debt band.
LW_TEST(Apply_Follower_TheRestIsThePlayers_NumberForNumber)
{
    ConsequenceParams params;
    for (const Difficulty level : kLevels) {
        for (const float body : kBodies) {
            for (const float health : { 1.0f, 0.3f, 0.11f }) {
                ConsequenceInput in;
                in.difficulty = level;
                in.health_fraction = health;
                in.delta_seconds = 3.0f;
                ConsequenceState ps;
                ConsequenceState fs;
                const Consequences p = Evaluate(At(body, true), in, params, ps);
                const Consequences f = EvaluateFollower(At(body, true), in, params, fs).consequences;
                LW_CHECK_EQ(f.health_damage, p.health_damage);
                LW_CHECK_EQ(f.faint, p.faint);
                LW_CHECK_EQ(f.magicka_regen_penalty, p.magicka_regen_penalty);
                LW_CHECK_EQ(f.volume.movimento, p.volume.movimento);
                LW_CHECK_EQ(f.volume.velocidade_ataque_corpo_a_corpo, p.volume.velocidade_ataque_corpo_a_corpo);
                LW_CHECK_EQ(f.volume.tempo_de_puxar_arco, p.volume.tempo_de_puxar_arco);
                LW_CHECK(f.debt_band == p.debt_band);
            }
        }
    }
    // The damage the follower takes is real, not zero by accident.
    ConsequenceInput in;
    ConsequenceState s;
    LW_CHECK(EvaluateFollower(At(-80.0f, false), in, params, s).consequences.health_damage > 0.0f);
}

// A lit frostbite marker costs the PLAYER maximum health; on the follower it
// holds nothing, because a held modifier on health would outlive a load.
LW_TEST(Apply_Follower_HoldsNothingTheSaveWouldKeep)
{
    ConsequenceParams params;
    for (const Difficulty level : kLevels) {
        ConsequenceInput in;
        in.difficulty = level;
        ConsequenceState ps;
        ConsequenceState fs;
        LW_CHECK(Evaluate(At(-60.0f, true), in, params, ps).frostbite_health_penalty > 0.0f); // control
        const Consequences f = EvaluateFollower(At(-60.0f, true), in, params, fs).consequences;
        LW_CHECK_EQ(f.frostbite_health_penalty, 0.0f);
    }
    // The cast-time channel is the player's.
    ConsequenceInput hot;
    hot.difficulty = Difficulty::Realista;
    ConsequenceState ps;
    ConsequenceState fs;
    LW_CHECK(Evaluate(At(95.0f, false), hot, params, ps).cast_time_offset > 0.0f); // control
    LW_CHECK_EQ(EvaluateFollower(At(95.0f, false), hot, params, fs).consequences.cast_time_offset, 0.0f);
}

// D134: fora do Realista o seguidor cai no frio como cai no calor - desmaia
// onde o jogador desmaiaria, e nunca vai a down por frio.
LW_TEST(Apply_Follower_ColdFaint_OutsideRealista)
{
    ConsequenceParams params;
    for (const Difficulty level : { Difficulty::Basico, Difficulty::Intermediario }) {
        ConsequenceInput in;
        in.difficulty = level;
        in.delta_seconds = 3.0f;
        ConsequenceState fs;
        const FollowerConsequences f = EvaluateFollower(At(-95.0f, false), in, params, fs);
        LW_CHECK(f.consequences.faint);
        LW_CHECK(!f.down);
        LW_CHECK(!f.consequences.kill);
    }
}
