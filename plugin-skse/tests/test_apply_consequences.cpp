// test_apply_consequences.cpp
// Fase 4, Etapa A - a camada de aplicacao: o que cada estagio FAZ, nos tres
// niveis. Toda tabela aqui roda nos tres niveis de proposito: no
// Intermediario o `dano` vale 1,0, e um caso so ali nao distingue ter
// aplicado o multiplicador de ter esquecido dele.

#include "TestFramework.h"

#include "Apply/Consequences.h"
#include "Apply/ActorAxes.h"
#include "Apply/ModifierLedger.h"
#include "Apply/StageEffect.h"
#include "Engine/Thermal/DifficultyTable.h"
#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <type_traits>

using namespace Longwinter::Apply;
using namespace Longwinter::Engine::Thermal;

LW_TEST(J4_ColdRecoveryUsesBothBodyAndPlaceAndCarriesTheClearedMarker)
{
    ThermalInput input;
    input.prev_frostbite_marker = true;
    ThermalParams thermal;
    ThermalRecovery recovery = RestoreThermalRecovery(true, 0.0f, 0.0f);
    input.ambient_temp = 84.69f; // archived desert air
    const float desert = EffectiveEnvironment(input, thermal);
    auto output = Tick(input, thermal);
    LW_CHECK(output.stage == Stage::Morno); // a transient comfortable body
    AdvanceThermalRecovery(recovery, output, { Stage::Morno, desert, input.ambient_temp, 3.0f, true });
    AdvanceThermalRecovery(recovery, output, { Stage::Morno, 15.0f, input.ambient_temp, 3.0f, true });
    LW_CHECK_EQ(recovery.cold_elapsed, 0.0f);
    LW_CHECK(output.frostbite_marker);

    input.ambient_temp = 14.0f;
    const float shelter = EffectiveEnvironment(input, thermal);
    const RecoverySample rest{ Stage::Morno, shelter, input.ambient_temp, 3.0f, true };
    AdvanceThermalRecovery(recovery, output, { Stage::Quente, shelter, input.ambient_temp, 3.0f, true });
    AdvanceThermalRecovery(recovery, output, { Stage::Morno, -25.0f, -25.0f, 3.0f, true });
    AdvanceThermalRecovery(recovery, output, { Stage::Morno, 36.1f, 36.0f, 3.0f, true });
    LW_CHECK_EQ(recovery.cold_elapsed, 0.0f);
    AdvanceThermalRecovery(recovery, output, { Stage::Morno, 36.0f, 36.0f, 3.0f, true });
    LW_CHECK_EQ(recovery.cold_elapsed, 3.0f);
    for (int i = 1; i < 40; ++i) {
        output = Tick(input, thermal);
        AdvanceThermalRecovery(recovery, output, rest);
        input.prev_frostbite_marker = output.frostbite_marker;
        input.prev_body_temp = output.body_temp;
        if (i == 19) {
            LW_CHECK_EQ(recovery.cold_elapsed, 60.0f);
            ConsequenceInput info;
            info.cold_recovery_seconds = recovery.cold_elapsed;
            ConsequenceState state;
            LW_CHECK_NEAR(Evaluate(output, info, {}, state).frostbite_health_penalty, 0.075f, 1e-6f);
        }
        if (i == 38) {
            LW_CHECK_EQ(recovery.cold_elapsed, 117.0f);
            LW_CHECK(output.frostbite_marker);
        }
    }
    LW_CHECK_EQ(recovery.cold_elapsed, 0.0f);
    LW_CHECK(!output.frostbite_marker);
    LW_CHECK(!Tick(input, thermal).frostbite_marker);
}

LW_TEST(J4_RecoveryRestoresLegacyAndPartialSavesAndRetainsAllFastCures)
{
    const auto legacy = RestoreThermalRecovery(true, 0.0f, 0.0f);
    LW_CHECK_EQ(legacy.cold_elapsed, 0.0f);
    LW_CHECK_EQ(legacy.heat_left, 0.0f);
    auto recovery = RestoreThermalRecovery(true, 45.0f, 90.0f);
    LW_CHECK_EQ(recovery.cold_elapsed, 45.0f);
    LW_CHECK_EQ(recovery.heat_left, 90.0f);
    const auto other_save = RestoreThermalRecovery(false, recovery.cold_elapsed, 0.0f);
    LW_CHECK_EQ(other_save.cold_elapsed, 0.0f);
    LW_CHECK_EQ(other_save.heat_left, 0.0f);
    const auto malformed = RestoreThermalRecovery(true, 120.0f, std::numeric_limits<float>::infinity());
    LW_CHECK_EQ(malformed.cold_elapsed, 0.0f);
    LW_CHECK_EQ(malformed.heat_left, 0.0f);
    for (const auto cure : { FrostbiteCure::Cama, FrostbiteCure::Templo, FrostbiteCure::Pocao }) {
        ThermalOutput output;
        recovery = RestoreThermalRecovery(true, 45.0f, 90.0f);
        output.frostbite_marker = NextFrostbiteMarker(true, cure);
        AdvanceThermalRecovery(recovery, output, {});
        LW_CHECK(!output.frostbite_marker);
        LW_CHECK_EQ(recovery.cold_elapsed, 0.0f);
        LW_CHECK_EQ(recovery.heat_left, 90.0f);
    }
}

LW_TEST(J5_FalkreathReplayClearsBothInjuriesAtTheirRecoveryThresholds)
{
    // Round 3, cell 00009C81, lines 2050–3948. The previous stage of the
    // first eligible tick was Morno. The first 55 outputs are Morno.
    constexpr std::array dt{
        3.010f, 3.011f, 3.009f, 3.013f, 3.001f, 3.011f, 3.012f, 3.010f,
        3.011f, 3.013f, 3.000f, 3.013f, 3.004f, 3.003f, 3.004f, 3.013f,
        3.010f, 3.000f, 3.010f, 3.015f, 3.002f, 3.008f, 3.009f, 3.012f,
        3.000f, 3.010f, 3.010f, 3.005f, 3.005f, 3.007f, 3.015f, 3.007f,
        3.006f, 3.005f, 3.003f, 3.011f, 3.004f, 3.003f, 3.009f, 3.003f,
        3.014f, 3.013f, 3.004f, 3.006f, 3.010f, 3.008f, 3.001f, 3.010f,
        3.006f, 3.001f, 3.002f, 3.011f, 3.015f, 3.001f, 3.003f, 3.001f,
        3.013f, 3.015f, 3.001f, 3.001f, 3.011f, 3.007f, 3.015f, 3.008f,
        3.005f, 3.004f, 3.004f, 3.006f, 3.013f, 3.015f, 3.015f, 3.008f,
        3.012f, 3.005f, 3.008f, 3.002f, 3.006f, 3.013f, 3.009f, 3.007f,
        3.008f, 3.010f, 3.009f, 3.007f, 3.004f, 3.012f, 3.000f, 3.010f,
        3.015f, 3.012f, 3.011f, 3.012f, 3.005f, 3.009f, 3.000f, 3.000f
    };
    auto recovery = RestoreThermalRecovery(true, 6.01f, 120.0f);
    ThermalOutput output{ .stage = Stage::Morno, .exposure_debt = 45.572f, .frostbite_marker = true };
    double elapsed = 0.0;
    double cold_finished = 0.0;
    double heat_finished = 0.0;
    for (std::size_t i = 0; i < dt.size(); ++i) {
        const auto previous = output.stage;
        output.stage = i < 55 ? Stage::Morno : Stage::Fresco;
        const bool cold_before = output.frostbite_marker;
        const bool heat_before = recovery.heat_left > 0.0f;
        elapsed += dt[i];
        AdvanceThermalRecovery(recovery, output, { previous, -27.78f, -16.52f, dt[i], true });
        if (i == 0) {
            LW_CHECK_NEAR(recovery.cold_elapsed, 9.020f, 1e-5f);
            LW_CHECK_NEAR(recovery.heat_left, 116.990f, 1e-5f);
        }
        if (cold_before && !output.frostbite_marker) {
            cold_finished = elapsed;
            LW_CHECK_EQ(i + 1, 38u);
        }
        if (heat_before && recovery.heat_left == 0.0f) {
            heat_finished = elapsed;
            LW_CHECK_EQ(i + 1, 40u);
        }
    }
    LW_CHECK_NEAR(elapsed, 288.740, 1e-4);
    LW_CHECK_NEAR(cold_finished, 114.295, 1e-4);
    LW_CHECK_NEAR(heat_finished, 120.307, 1e-4);
    LW_CHECK(!output.frostbite_marker);
    LW_CHECK_EQ(recovery.cold_elapsed, 0.0f);
    LW_CHECK_EQ(recovery.heat_left, 0.0f);
    LW_CHECK_EQ(output.exposure_debt, 45.572f);
    std::printf("FALKREATH replay ticks=%zu elapsed=%.3f cold_finished=%.3f heat_finished=%.3f\n",
        dt.size(), elapsed, cold_finished, heat_finished);
}

LW_TEST(J5_RecoveryDistinguishesColdAirDeepExposureAndMovement)
{
    struct Control
    {
        float effective;
        float local_air;
        bool resting;
        bool cold_recovers;
        bool heat_recovers;
    };
    constexpr std::array controls{
        Control{ -27.78f, -16.52f, false, true, false }, // movement in Falkreath
        Control{ -25.0f, -24.99f, true, true, true },
        Control{ -25.0f, -25.0f, true, false, false },
        Control{ -27.78f, -25.01f, true, false, false },
        Control{ -49.99f, -16.52f, true, true, true },
        Control{ -50.0f, -16.52f, true, false, false },
        Control{ -50.01f, -16.52f, true, false, false },
        Control{ -24.99f, -50.0f, true, true, true }, // effective fire/shelter warmth
        Control{ 36.0f, -50.0f, true, true, false }, // existing warm ceiling for cold
        Control{ 36.01f, -16.52f, true, false, false },
        Control{ 116.28f, 84.69f, true, false, false }, // archived desert
        Control{ -10.0f, 50.0f, true, false, false } // cool effective sample in scorching air
    };
    for (const auto& control : controls) {
        auto recovery = RestoreThermalRecovery(true, 6.01f, 120.0f);
        ThermalOutput output{ .stage = Stage::Fresco, .frostbite_marker = true };
        AdvanceThermalRecovery(recovery, output, { Stage::Morno, control.effective, control.local_air, 3.0f, control.resting });
        LW_CHECK_EQ(recovery.cold_elapsed > 6.01f, control.cold_recovers);
        LW_CHECK_EQ(recovery.heat_left < 120.0f, control.heat_recovers);
    }
}

LW_TEST(J4_HotStageStaminaRespectsDifficultyAndCombatSettings)
{
    constexpr std::array temps{ 25.0f, 49.99f, 50.0f, 70.0f, 90.0f, 100.0f };
    constexpr std::array rates{ 0.0f, 0.0f, 0.15f, 0.35f, 0.50f, 0.50f };
    ConsequenceParams params;
    for (std::size_t i = 0; i < temps.size(); ++i) {
        const ThermalOutput output{ .body_temp = temps[i], .stage = ClassifyStage(temps[i]) };
        for (const auto level : { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista }) {
            ConsequenceState state;
            ConsequenceInput input{ .difficulty = level };
            const auto normal = Evaluate(output, input, params, state);
            const float scale = level == Difficulty::Basico ? 0.0f : GetDifficultyMultipliers(level).dano;
            LW_CHECK_NEAR(normal.stamina_regen_penalty, rates[i] * scale, 1e-6f);
            LW_CHECK_EQ(normal.health_damage, 0.0f);
            input.in_combat = true;
            LW_CHECK_EQ(Evaluate(output, input, params, state).stamina_regen_penalty, 0.0f);
            params.combate_suspende = false;
            LW_CHECK_NEAR(Evaluate(output, input, params, state).stamina_regen_penalty, rates[i] * scale, 1e-6f);
            params.combate_suspende = true;
            params.ligado = false;
            input.in_combat = false;
            LW_CHECK_EQ(Evaluate(output, input, params, state).stamina_regen_penalty, 0.0f);
            params.ligado = true;
        }
    }
}

LW_TEST(J4_HeatstrokeRequiresAFallAndRecoversOnlyAtRest)
{
    ThermalRecovery recovery;
    ConsequenceState state;
    ConsequenceInput input;
    ConsequenceParams params;
    const ThermalOutput hot{ .body_temp = 90.0f, .stage = Stage::Desmaio };
    LW_CHECK(!RecordHeatFaint(recovery, Stage::Exaustao, {}));
    input.difficulty = Difficulty::Basico;
    LW_CHECK(!RecordHeatFaint(recovery, hot.stage, Evaluate(hot, input, params, state)));
    input.difficulty = Difficulty::Realista;
    params.calor_letal_ligado = true;
    LW_CHECK(!RecordHeatFaint(recovery, hot.stage, Evaluate(hot, input, params, state)));
    params.calor_letal_ligado = false;
    input.difficulty = Difficulty::Intermediario;
    input.in_combat = true;
    LW_CHECK(!RecordHeatFaint(recovery, hot.stage, Evaluate(hot, input, params, state)));
    input.in_combat = false;
    auto faint = Evaluate(hot, input, params, state);
    LW_CHECK(faint.faint);
    LW_CHECK(RecordHeatFaint(recovery, hot.stage, faint));
    LW_CHECK(!RecordHeatFaint(recovery, Stage::Morte, faint));
    LW_CHECK(!RecordHeatFaint(recovery, hot.stage, Evaluate(hot, input, params, state))); // cooldown
    LW_CHECK_EQ(recovery.heat_left, 120.0f);
    faint.heatstroke_stamina_penalty = HeatstrokePenalty(recovery, faint, input.difficulty);
    LW_CHECK_NEAR(faint.heatstroke_stamina_penalty, 0.20f, 1e-6f);
    LW_CHECK_NEAR(HeatstrokePenalty(recovery, faint, Difficulty::Realista), 0.30f, 1e-6f);
    LW_CHECK_NEAR(AxisTarget(Axis::Stamina, faint, { 100.0f, 130.0f, 0.0f }, params), -60.0f, 1e-4f);
    faint.frostbite.regen = 0.25f;
    LW_CHECK_NEAR(AxisTarget(Axis::Stamina, faint, { 100.0f, 130.0f, 0.0f }, params), -70.0f, 1e-4f);
    ModifierLedger stamina;
    float other_and_ours = 30.0f;
    other_and_ours += stamina.Step(AxisTarget(Axis::Stamina, faint, { 100.0f, 130.0f, 0.0f }, params));
    other_and_ours += stamina.Zero();
    LW_CHECK_NEAR(other_and_ours, 30.0f, 1e-5f);
    faint.combat_suspended = true;
    LW_CHECK_EQ(HeatstrokePenalty(recovery, faint, input.difficulty), 0.0f);
    LW_CHECK(HeatstrokeEffectText(recovery, faint).find("suspended in combat") != std::string::npos);

    ThermalOutput comfortable{ .stage = Stage::Morno };
    AdvanceThermalRecovery(recovery, comfortable, { Stage::Morno, 10.0f, 10.0f, 3.0f, false });
    AdvanceThermalRecovery(recovery, comfortable, { Stage::Morno, 24.0f, 25.0f, 3.0f, true });
    AdvanceThermalRecovery(recovery, comfortable, { Stage::Morno, 25.0f, 24.0f, 3.0f, true });
    LW_CHECK_EQ(recovery.heat_left, 120.0f);
    const RecoverySample rest{ Stage::Morno, 14.0f, 14.0f, 3.0f, true };
    for (int i = 0; i < 40; ++i) {
        AdvanceThermalRecovery(recovery, comfortable, rest);
        if (i == 19) {
            faint.combat_suspended = false;
            faint.heatstroke_stamina_penalty = HeatstrokePenalty(recovery, faint, input.difficulty);
            LW_CHECK_NEAR(faint.heatstroke_stamina_penalty, 0.10f, 1e-6f);
            LW_CHECK(HeatstrokeEffectText(recovery, faint).find("10% slower") != std::string::npos);
        }
    }
    LW_CHECK_EQ(recovery.heat_left, 0.0f);
    LW_CHECK(HeatstrokeEffectText(recovery, faint).empty());
}

namespace
{
    constexpr std::array kLevels{ Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista };

    // Um ponto no meio de cada faixa - o valor que o estagio carrega.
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

    ThermalOutput At(Stage stage)
    {
        ThermalOutput out;
        out.stage = stage;
        out.body_temp = MidOf(stage);
        return out;
    }

    ThermalOutput AtTemp(float body_temp)
    {
        ThermalOutput out;
        out.body_temp = body_temp;
        out.stage = ClassifyStage(body_temp);
        return out;
    }

    Consequences Once(const ThermalOutput& output, Difficulty difficulty, const ConsequenceParams& params = {},
        float health = 1.0f, float dt = 3.0f)
    {
        ConsequenceState state;
        ConsequenceInput input;
        input.difficulty = difficulty;
        input.health_fraction = health;
        input.delta_seconds = dt;
        return Evaluate(output, input, params, state);
    }
}

// Cada estagio do lado frio, nos tres niveis: o dano esperado e taxa do
// estagio * dano do nivel * dt. A tabela escrita por extenso - e ela que o
// jogo vai conferir.
LW_TEST(Apply_ColdDamage_PerStage_ThreeLevels)
{
    const ConsequenceParams params;
    const float dt = 3.0f;
    for (const Difficulty level : kLevels) {
        const float dano = GetDifficultyMultipliers(level).dano;

        const auto congelando = Once(At(Stage::Congelando), level, params, 1.0f, dt);
        LW_CHECK_NEAR(congelando.health_damage, params.dano_congelando_por_segundo * dano * dt, 1e-7);
        LW_CHECK(!congelando.kill);

        const auto hipotermia = Once(At(Stage::Hipotermia), level, params, 1.0f, dt);
        LW_CHECK_NEAR(hipotermia.health_damage, params.dano_hipotermia_por_segundo * dano * dt, 1e-7);
        LW_CHECK(!hipotermia.kill);
        LW_CHECK(hipotermia.health_damage > congelando.health_damage);

        for (const Stage mild : { Stage::ComFrio, Stage::Fresco }) {
            const auto out = Once(At(mild), level, params, 1.0f, dt);
            LW_CHECK_EQ(out.health_damage, 0.0f);
            LW_CHECK(!out.kill);
        }
    }

    // Os tres niveis dao tres numeros diferentes - o multiplicador chegou.
    const float b = Once(At(Stage::Hipotermia), Difficulty::Basico).health_damage;
    const float i = Once(At(Stage::Hipotermia), Difficulty::Intermediario).health_damage;
    const float r = Once(At(Stage::Hipotermia), Difficulty::Realista).health_damage;
    LW_CHECK(b < i);
    LW_CHECK(i < r);
}

// O calor nunca tira vida - nem no Realista. Ele desmaia, mata, ou atrasa a
// conjuracao; dano por tique e so do frio.
LW_TEST(Apply_HeatSide_NeverDamages)
{
    ConsequenceParams lethal;
    lethal.calor_letal_ligado = true;
    for (const Difficulty level : kLevels) {
        for (const Stage stage : { Stage::Morno, Stage::Quente, Stage::Superaquecido, Stage::Exaustao, Stage::Desmaio }) {
            LW_CHECK_EQ(Once(At(stage), level).health_damage, 0.0f);
            LW_CHECK_EQ(Once(At(stage), level, lethal).health_damage, 0.0f);
        }
    }
}

// D134: Morte so mata no Realista (ColdRegime::Letal). Basico/Intermediario
// desmaiam - "hipotermia no talo" -, e o dano de Morte e o de Hipotermia.
LW_TEST(Apply_Morte_KillsOnlyOnRealista_D134)
{
    ConsequenceParams lethal;
    lethal.calor_letal_ligado = true;
    for (const Difficulty level : { Difficulty::Basico, Difficulty::Intermediario }) {
        for (const auto& params : { ConsequenceParams{}, lethal }) {
            const auto out = Once(At(Stage::Morte), level, params);
            LW_CHECK(!out.kill);
            LW_CHECK(out.faint);
            LW_CHECK_EQ(out.health_damage, Once(At(Stage::Hipotermia), level, params).health_damage);
        }
    }
    for (const auto& params : { ConsequenceParams{}, lethal }) {
        const auto out = Once(At(Stage::Morte), Difficulty::Realista, params);
        LW_CHECK(out.kill);
        LW_CHECK(!out.faint);
        LW_CHECK_EQ(out.health_damage, 0.0f);
    }
}

// Os tres regimes do calor: nada no Basico, so desmaio no Intermediario,
// letal no Realista - quando o calor letal esta ligado. Desligado (o
// padrao), o Realista desmaia como o Intermediario.
LW_TEST(Apply_Desmaio_ThreeHeatRegimes)
{
    ConsequenceParams lethal;
    lethal.calor_letal_ligado = true;
    const ConsequenceParams shipped;

    const auto basico = Once(At(Stage::Desmaio), Difficulty::Basico, lethal);
    LW_CHECK(!basico.kill);
    LW_CHECK(!basico.faint);
    LW_CHECK(basico.heat_regime == HeatRegime::Ignorado);

    for (const auto& params : { shipped, lethal }) {
        const auto inter = Once(At(Stage::Desmaio), Difficulty::Intermediario, params);
        LW_CHECK(!inter.kill);
        LW_CHECK(inter.faint);
        LW_CHECK(inter.heat_regime == HeatRegime::SoDesmaio);
    }

    const auto realista_on = Once(At(Stage::Desmaio), Difficulty::Realista, lethal);
    LW_CHECK(realista_on.kill);
    LW_CHECK(!realista_on.faint);
    LW_CHECK(realista_on.heat_regime == HeatRegime::Letal);

    const auto realista_off = Once(At(Stage::Desmaio), Difficulty::Realista, shipped);
    LW_CHECK(!realista_off.kill);
    LW_CHECK(realista_off.faint);
    LW_CHECK(realista_off.heat_regime == HeatRegime::SoDesmaio);

    // Exaustao nao desmaia nem mata em nivel nenhum.
    for (const Difficulty level : kLevels) {
        const auto out = Once(At(Stage::Exaustao), level, lethal);
        LW_CHECK(!out.kill);
        LW_CHECK(!out.faint);
    }
}

// O invariante da tabela, agora tambem para o calor: em nenhum ajuste o
// Realista e mais brando que o Intermediario, nem este que o Basico.
LW_TEST(Apply_HeatRegime_RealistaNeverMilder)
{
    ConsequenceParams lethal;
    lethal.calor_letal_ligado = true;
    for (const auto& params : { ConsequenceParams{}, lethal }) {
        const int b = static_cast<int>(EffectiveHeatRegime(Difficulty::Basico, params));
        const int i = static_cast<int>(EffectiveHeatRegime(Difficulty::Intermediario, params));
        const int r = static_cast<int>(EffectiveHeatRegime(Difficulty::Realista, params));
        LW_CHECK(i >= b);
        LW_CHECK(r >= i);
    }
}

// Parado no Desmaio, o desmaio dispara, espera o intervalo, e dispara de
// novo - nunca a cada tique.
LW_TEST(Apply_Faint_RespectsInterval)
{
    const ConsequenceParams params;
    ConsequenceState state;
    ConsequenceInput input;
    input.difficulty = Difficulty::Intermediario;
    input.delta_seconds = 3.0f;

    int faints = 0;
    int first_gap = -1;
    int last = -1;
    for (int tick = 0; tick < 40; ++tick) { // 120 s
        if (Evaluate(At(Stage::Desmaio), input, params, state).faint) {
            if (last >= 0 && first_gap < 0) {
                first_gap = tick - last;
            }
            last = tick;
            ++faints;
        }
    }
    LW_CHECK_EQ(faints, 4); // t = 0, 30, 60, 90 s
    LW_CHECK_EQ(first_gap, 10);
}

// O piso: o dano de frio nunca leva a vida abaixo de `dano_frio_piso_vida`,
// e por isso nunca mata. Quem mata e o estagio Morte.
LW_TEST(Apply_ColdDamage_StopsAtHealthFloor)
{
    const ConsequenceParams params;
    const auto near_floor = Once(At(Stage::Hipotermia), Difficulty::Realista, params, 0.11f, 30.0f);
    LW_CHECK_NEAR(near_floor.health_damage, 0.01, 1e-6);
    LW_CHECK(!near_floor.kill);

    const auto below = Once(At(Stage::Hipotermia), Difficulty::Realista, params, 0.05f, 30.0f);
    LW_CHECK_EQ(below.health_damage, 0.0f);
    LW_CHECK(!below.kill);

    // Tique a tique ate estabilizar: a vida para no piso e nao passa dele.
    ConsequenceState state;
    ConsequenceInput input;
    input.difficulty = Difficulty::Realista;
    float health = 1.0f;
    for (int tick = 0; tick < 200; ++tick) {
        input.health_fraction = health;
        health -= Evaluate(At(Stage::Hipotermia), input, params, state).health_damage;
    }
    LW_CHECK_NEAR(health, params.dano_frio_piso_vida, 1e-5);
}

// O dano e continuo: nao depende de `stage_changed`. Dois tiques no mesmo
// estagio doem os dois, e atravessar a borda duas vezes nao dobra nada.
LW_TEST(Apply_ColdDamage_IsContinuous_NotOnStageChange)
{
    ThermalOutput entering = At(Stage::Congelando);
    entering.stage_changed = true;
    ThermalOutput staying = At(Stage::Congelando);
    staying.stage_changed = false;
    LW_CHECK_EQ(Once(entering, Difficulty::Intermediario).health_damage,
        Once(staying, Difficulty::Intermediario).health_damage);
    LW_CHECK(Once(staying, Difficulty::Intermediario).health_damage > 0.0f);
}

// Transformado: o nucleo congela o estagio e aqui congela o evento - sem
// dano, sem morte, sem desmaio. As continuas ficam: pausar nao cura.
LW_TEST(Apply_Transformed_FreezesEvents_KeepsPenalties)
{
    ConsequenceParams params;
    params.calor_letal_ligado = true;
    ConsequenceState state;
    ConsequenceInput input;
    input.difficulty = Difficulty::Realista;
    input.transformed = true;

    for (const Stage stage : { Stage::Morte, Stage::Hipotermia, Stage::Desmaio }) {
        ThermalOutput out = At(stage);
        out.frostbite_marker = true;
        const auto c = Evaluate(out, input, params, state);
        LW_CHECK(!c.kill);
        LW_CHECK(!c.faint);
        LW_CHECK_EQ(c.health_damage, 0.0f);
        LW_CHECK(c.frostbite_health_penalty > 0.0f);
    }
    ThermalOutput cold = At(Stage::Hipotermia);
    LW_CHECK(Evaluate(cold, input, params, state).magicka_regen_penalty > 0.0f);
}

// Frio -> regeneracao de magicka: zero dentro da banda, cresce continuo com
// a profundidade, pleno no limiar da Morte - nos tres niveis.
LW_TEST(Apply_MagickaRegen_ContinuousWithColdDepth)
{
    const ConsequenceParams params;
    for (const Difficulty level : kLevels) {
        const float dano = GetDifficultyMultipliers(level).dano;
        LW_CHECK_EQ(Once(AtTemp(-20.0f), level).magicka_regen_penalty, 0.0f);
        LW_CHECK_EQ(Once(AtTemp(-25.0f), level).magicka_regen_penalty, 0.0f);
        LW_CHECK_EQ(Once(AtTemp(30.0f), level).magicka_regen_penalty, 0.0f);

        const float full = std::min(1.0f, params.magicka_frio_maximo * dano);
        LW_CHECK_NEAR(Once(AtTemp(-90.0f), level).magicka_regen_penalty, full, 1e-6);
        LW_CHECK_NEAR(Once(AtTemp(-100.0f), level).magicka_regen_penalty, full, 1e-6);
        // Metade do caminho, metade da penalidade.
        LW_CHECK_NEAR(Once(AtTemp(-57.5f), level).magicka_regen_penalty, full * 0.5f, 1e-5);

        float previous = 0.0f;
        for (float t = -25.0f; t >= -100.0f; t -= 0.5f) {
            const float now = Once(AtTemp(t), level).magicka_regen_penalty;
            LW_CHECK(now >= previous);
            LW_CHECK(now - previous <= full / 130.0f + 1e-6f); // sem degrau: 0,5 grau de 65
            previous = now;
        }
    }
}

// Calor -> offset ABSOLUTO de conjuracao. Nunca negativo, por nenhum
// caminho - nem com parametro de .ini invertido nem com NaN. No Basico,
// nenhum: o calor nao e levado em conta.
LW_TEST(Apply_CastOffset_NeverNegative)
{
    ConsequenceParams inverted;
    inverted.conjuracao_calor_maximo_segundos = -2.0f;
    ConsequenceParams swapped;
    swapped.conjuracao_calor_inicio = 100.0f;
    swapped.conjuracao_calor_pleno = 50.0f;

    for (const Difficulty level : kLevels) {
        for (const auto& params : { ConsequenceParams{}, inverted, swapped }) {
            for (float t = -100.0f; t <= 100.0f; t += 0.5f) {
                const float offset = Once(AtTemp(t), level, params).cast_time_offset;
                LW_CHECK(offset >= 0.0f);
                LW_CHECK(std::isfinite(offset));
            }
        }
        ThermalOutput nan_out = AtTemp(0.0f);
        nan_out.body_temp = std::numeric_limits<float>::quiet_NaN();
        LW_CHECK_EQ(Once(nan_out, level).cast_time_offset, 0.0f);
    }

    const ConsequenceParams params;
    LW_CHECK_EQ(Once(AtTemp(100.0f), Difficulty::Basico).cast_time_offset, 0.0f);
    LW_CHECK_NEAR(Once(AtTemp(100.0f), Difficulty::Intermediario).cast_time_offset, params.conjuracao_calor_maximo_segundos, 1e-6);
    LW_CHECK_NEAR(Once(AtTemp(100.0f), Difficulty::Realista).cast_time_offset, params.conjuracao_calor_maximo_segundos * 1.5f, 1e-6);
    LW_CHECK_EQ(Once(AtTemp(50.0f), Difficulty::Realista).cast_time_offset, 0.0f);
    LW_CHECK_EQ(Once(AtTemp(-80.0f), Difficulty::Realista).cast_time_offset, 0.0f);
}

// Os tres eixos de volume, e so tres. Escalam continuo com o volume, sem
// degrau, e nao dependem de nivel nem de estagio.
LW_TEST(Apply_Volume_ThreeAxes_Continuous)
{
    static_assert(sizeof(VolumePenalty) == 3 * sizeof(float), "a quarta penalidade de volume nao entra");
    const ThermalParams thermal;
    const ConsequenceParams params;

    float previous = -1.0f;
    for (float volume = 0.0f; volume <= 300.0f; volume += 0.5f) {
        ThermalOutput out = At(Stage::Morno);
        out.volume_penalty = ComputeVolumePenalty(volume, thermal);
        const auto c = Once(out, Difficulty::Intermediario);
        LW_CHECK_EQ(c.volume.movimento, c.volume.velocidade_ataque_corpo_a_corpo);
        LW_CHECK_EQ(c.volume.movimento, c.volume.tempo_de_puxar_arco);
        LW_CHECK(c.volume.movimento >= previous);
        if (previous >= 0.0f) {
            LW_CHECK(c.volume.movimento - previous <= 0.5f * thermal.volume_fator + 1e-6f);
        }
        LW_CHECK(c.volume.movimento <= params.volume_teto);
        previous = c.volume.movimento;

        for (const Difficulty level : kLevels) {
            for (const Stage stage : { Stage::Hipotermia, Stage::Desmaio }) {
                ThermalOutput other = At(stage);
                other.volume_penalty = out.volume_penalty;
                LW_CHECK_EQ(Once(other, level).volume.movimento, c.volume.movimento);
            }
        }
    }
    // Abaixo do limiar, nada.
    ThermalOutput light = At(Stage::Morno);
    light.volume_penalty = ComputeVolumePenalty(thermal.volume_limiar, thermal);
    LW_CHECK_EQ(Once(light, Difficulty::Realista).volume.movimento, 0.0f);
}

// O congelamento terminal, pelo nucleo de verdade: acende na Hipotermia,
// SOBREVIVE a volta para a banda de conforto, e so as tres curas o apagam.
LW_TEST(Apply_Frostbite_SurvivesComfort_OnlyThreeCures)
{
    const ThermalParams thermal;
    const ConsequenceParams params;

    // Ate a Hipotermia.
    ThermalInput input;
    input.ambient_temp = -100.0f;
    input.prev_body_temp = -60.0f;
    ThermalOutput out;
    for (int tick = 0; tick < 60 && out.stage != Stage::Hipotermia; ++tick) {
        out = Tick(input, thermal);
        input.prev_body_temp = out.body_temp;
        input.prev_exposure_debt = out.exposure_debt;
        input.prev_frostbite_marker = NextFrostbiteMarker(out.frostbite_marker, FrostbiteCure::Nenhuma);
    }
    LW_CHECK(out.stage == Stage::Hipotermia);
    LW_CHECK(out.frostbite_marker);

    // De volta ao conforto, sem cura: o marcador fica, e a penalidade tambem.
    input.ambient_temp = 10.0f;
    for (int tick = 0; tick < 400; ++tick) {
        out = Tick(input, thermal);
        input.prev_body_temp = out.body_temp;
        input.prev_exposure_debt = out.exposure_debt;
        input.prev_frostbite_marker = NextFrostbiteMarker(out.frostbite_marker, FrostbiteCure::Nenhuma);
    }
    LW_CHECK(std::fabs(out.body_temp) <= 25.0f);
    LW_CHECK(out.frostbite_marker);
    LW_CHECK(Once(out, Difficulty::Intermediario).frostbite_health_penalty > 0.0f);
    const ThermalInput comfortable = input;

    // Cada uma das tres curas apaga, e o marcador fica apagado no conforto.
    for (const FrostbiteCure cure : { FrostbiteCure::Cama, FrostbiteCure::Templo, FrostbiteCure::Pocao }) {
        ThermalInput cured = comfortable;
        cured.prev_frostbite_marker = NextFrostbiteMarker(true, cure);
        LW_CHECK(!cured.prev_frostbite_marker);
        ThermalOutput after;
        for (int tick = 0; tick < 20; ++tick) {
            after = Tick(cured, thermal);
            cured.prev_body_temp = after.body_temp;
            cured.prev_frostbite_marker = NextFrostbiteMarker(after.frostbite_marker, FrostbiteCure::Nenhuma);
        }
        LW_CHECK(!after.frostbite_marker);
        LW_CHECK_EQ(Once(after, Difficulty::Intermediario).frostbite_health_penalty, 0.0f);
    }

    // A penalidade escala com o nivel, e fica entre 0 e 1.
    ThermalOutput marked = At(Stage::Fresco);
    marked.frostbite_marker = true;
    for (const Difficulty level : kLevels) {
        const float expected = params.congelamento_penalidade_vida * GetDifficultyMultipliers(level).dano;
        LW_CHECK_NEAR(Once(marked, level).frostbite_health_penalty, expected, 1e-6);
    }
}

// Entrada lixo nao produz NaN nem numero negativo em campo nenhum.
LW_TEST(Apply_Degenerate_InputsStayFinite)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    ThermalOutput out = At(Stage::Hipotermia);
    out.exposure_debt = nan;
    out.volume_penalty = { nan, inf, -5.0f };
    for (const float health : { nan, -1.0f, 2.0f }) {
        for (const float dt : { nan, -3.0f, inf }) {
            const auto c = Once(out, Difficulty::Realista, {}, health, dt);
            for (const float v : { c.health_damage, c.frostbite_health_penalty, c.magicka_regen_penalty, c.cast_time_offset,
                     c.volume.movimento, c.volume.velocidade_ataque_corpo_a_corpo, c.volume.tempo_de_puxar_arco }) {
                LW_CHECK(std::isfinite(v));
                LW_CHECK(v >= 0.0f);
            }
        }
    }
}
