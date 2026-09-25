// test_apply_debt.cpp
// Fase 4, Etapa A - a divida de exposicao se paga no TEMPO DE RECUPERACAO,
// nunca como dano. E o laco divida x descanso, medido em ciclos no banco
// antes de ir ao jogo.

#include "TestFramework.h"

#include "Apply/Consequences.h"
#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <string>

using namespace Longwinter::Apply;
using namespace Longwinter::Engine::Thermal;

namespace
{
    // Ticks ate o corpo voltar a banda de conforto, partindo de `start`, com
    // um alvo morno, e a divida evoluindo pelo nucleo como no jogo.
    int TicksToComfort(float start, float warm_ambient, float start_debt, bool debt_slows)
    {
        const ThermalParams thermal;
        const ConsequenceParams consequence;
        ThermalInput input;
        input.ambient_temp = warm_ambient;
        input.prev_body_temp = start;
        input.prev_exposure_debt = start_debt;
        for (int tick = 1; tick <= 100000; ++tick) {
            const ThermalParams params = debt_slows
                ? DebtSlowedParams(thermal, input.prev_body_temp, input.prev_exposure_debt, consequence)
                : thermal;
            const ThermalOutput out = Tick(input, params);
            input.prev_body_temp = out.body_temp;
            input.prev_exposure_debt = out.exposure_debt;
            if (std::fabs(out.body_temp) <= 25.0f) {
                return tick;
            }
        }
        return -1;
    }

    bool ProbeRequested()
    {
#ifdef _MSC_VER
        char* value = nullptr;
        std::size_t size = 0;
        const bool set = _dupenv_s(&value, &size, "LW_SONDA_DIVIDA") == 0 && value != nullptr;
        std::free(value);
        return set;
#else
        return std::getenv("LW_SONDA_DIVIDA") != nullptr;
#endif
    }
}

// A divida NUNCA vira dano: nem no estagio que ja doi, nem em nenhum outro,
// nem somando nada ao que o estagio ja tira.
LW_TEST(ApplyDebt_NeverDamages)
{
    const ConsequenceParams params;
    for (const Difficulty level : { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista }) {
        for (float t = -100.0f; t <= 100.0f; t += 5.0f) {
            ThermalOutput clean;
            clean.body_temp = t;
            clean.stage = ClassifyStage(t);
            ThermalOutput indebted = clean;
            indebted.exposure_debt = 1.0e6f;

            ConsequenceState s1;
            ConsequenceState s2;
            ConsequenceInput input;
            input.difficulty = level;
            const auto a = Evaluate(clean, input, params, s1);
            const auto b = Evaluate(indebted, input, params, s2);
            LW_CHECK_EQ(a.health_damage, b.health_damage);
            LW_CHECK_EQ(a.kill, b.kill);
            LW_CHECK_EQ(a.faint, b.faint);
            LW_CHECK_EQ(a.magicka_regen_penalty, b.magicka_regen_penalty);
            LW_CHECK_EQ(a.cast_time_offset, b.cast_time_offset);
        }
    }
}

// Divida alta ALONGA a recuperacao - dos dois lados -, e o piso segura:
// nunca mais lenta que `divida_recuperacao_piso` da normal.
LW_TEST(ApplyDebt_HighDebtLengthensRecovery_Bounded)
{
    const ConsequenceParams params;
    const int clean = TicksToComfort(-80.0f, 15.0f, 0.0f, true);
    const int some = TicksToComfort(-80.0f, 15.0f, params.divida_referencia, true);
    const int heavy = TicksToComfort(-80.0f, 15.0f, 1.0e5f, true);
    const int bare = TicksToComfort(-80.0f, 15.0f, 0.0f, false);
    const int ignored = TicksToComfort(-80.0f, 15.0f, 1.0e5f, false);
    LW_CHECK(bare > 0);
    // Partindo de divida zero ja se paga alguma coisa: a -80 o corpo esta
    // acima do limiar, e a divida nasce durante a propria recuperacao.
    LW_CHECK(clean >= bare);
    LW_CHECK(some > clean);
    LW_CHECK(heavy > some);
    LW_CHECK_EQ(ignored, bare); // sem a camada, a divida nao mexe na recuperacao
    // O piso: com taxa * piso, o numero de tiques cresce por ~1/piso, nao mais.
    LW_CHECK(heavy <= static_cast<int>(std::ceil(bare / params.divida_recuperacao_piso)) + 2);

    // Do lado quente tambem: esfriar vindo do calor fica mais lento.
    const int hot_clean = TicksToComfort(80.0f, 0.0f, 0.0f, true);
    const int hot_heavy = TicksToComfort(80.0f, 0.0f, 1.0e5f, true);
    LW_CHECK(hot_heavy > hot_clean);
}

// A divida so toca a taxa que TRAZ de volta. A que afasta do conforto, a
// divida e o descanso ficam como estavam - e isso que corta o laco com o
// descanso (a divida nao encurta nem enfraquece o descanso).
LW_TEST(ApplyDebt_TouchesOnlyTheRecoveryRate)
{
    const ThermalParams base;
    const ConsequenceParams consequence;
    const ThermalParams cold = DebtSlowedParams(base, -60.0f, 500.0f, consequence);
    LW_CHECK(cold.taxa_aquecer < base.taxa_aquecer);
    LW_CHECK_EQ(cold.taxa_esfriar, base.taxa_esfriar);

    const ThermalParams hot = DebtSlowedParams(base, 60.0f, 500.0f, consequence);
    LW_CHECK(hot.taxa_esfriar < base.taxa_esfriar);
    LW_CHECK_EQ(hot.taxa_aquecer, base.taxa_aquecer);

    for (const auto& p : { cold, hot }) {
        LW_CHECK_EQ(p.divida_acumulo_por_grau_segundo, base.divida_acumulo_por_grau_segundo);
        LW_CHECK_EQ(p.divida_decaimento_por_segundo, base.divida_decaimento_por_segundo);
        LW_CHECK_EQ(p.descanso_bonus_aquecer, base.descanso_bonus_aquecer);
        LW_CHECK_EQ(p.descanso_reducao_divida, base.descanso_reducao_divida);
    }

    // Sem divida, nada muda.
    const ThermalParams none = DebtSlowedParams(base, -60.0f, 0.0f, consequence);
    LW_CHECK_EQ(none.taxa_aquecer, base.taxa_aquecer);

    // Compoe por cima do descanso, sem desfaze-lo.
    const ThermalParams rested = RestedParams(base, -60.0f);
    const ThermalParams both = DebtSlowedParams(rested, -60.0f, consequence.divida_referencia, consequence);
    LW_CHECK_NEAR(both.taxa_aquecer, rested.taxa_aquecer * 0.5f, 1e-7);
    LW_CHECK_EQ(both.divida_acumulo_por_grau_segundo, rested.divida_acumulo_por_grau_segundo);
}

LW_TEST(ApplyDebt_RecoveryFactor_AndBands)
{
    ConsequenceParams params;
    LW_CHECK_EQ(RecoveryFactor(0.0f, params), 1.0f);
    LW_CHECK_NEAR(RecoveryFactor(params.divida_referencia, params), 0.5, 1e-6);
    LW_CHECK_NEAR(RecoveryFactor(1.0e9f, params), params.divida_recuperacao_piso, 1e-6);
    LW_CHECK_EQ(RecoveryFactor(std::numeric_limits<float>::quiet_NaN(), params), 1.0f);
    LW_CHECK_EQ(RecoveryFactor(-50.0f, params), 1.0f);
    params.divida_referencia = 0.0f;
    LW_CHECK_EQ(RecoveryFactor(10.0f, params), params.divida_recuperacao_piso);
    LW_CHECK_EQ(RecoveryFactor(0.0f, params), 1.0f);

    const ConsequenceParams shipped;
    LW_CHECK(ClassifyDebt(0.0f, shipped) == DebtBand::Nenhuma);
    LW_CHECK(ClassifyDebt(24.9f, shipped) == DebtBand::Nenhuma);
    LW_CHECK(ClassifyDebt(25.0f, shipped) == DebtBand::Leve);
    LW_CHECK(ClassifyDebt(100.0f, shipped) == DebtBand::Pesada);
    ConsequenceParams zero_bands;
    zero_bands.divida_aviso_leve = 0.0f;
    zero_bands.divida_aviso_pesada = 0.0f;
    LW_CHECK(ClassifyDebt(0.0f, zero_bands) == DebtBand::Nenhuma);
}

// O laco divida x descanso, em ciclos. Cada ciclo: exposicao no frio, com o
// descanso que sobrou do ciclo anterior correndo; depois recuperacao no
// acampamento, que recarrega o descanso. Tres variantes:
//   A - a divida nao faz nada (so o nucleo): a referencia;
//   B - a escolhida: a divida desacelera a recuperacao, o descanso intacto;
//   C - a descartada: B mais "divida alta encurta o descanso" - o laco
//       fechado, divida -> menos descanso -> divida cresce mais rapido.
// Com LW_SONDA_DIVIDA definido, imprime a divida por ciclo (a sonda).
LW_TEST(ApplyDebt_RestLoop_Cycles)
{
    struct Variant
    {
        const char* name;
        bool debt_slows;
        bool debt_shortens_rest;
    };
    constexpr std::array kVariants{
        Variant{ "A-nucleo", false, false },
        Variant{ "B-escolhida", true, false },
        Variant{ "C-espiral", true, true },
    };
    constexpr int kCycles = 30;
    constexpr float kDt = 3.0f;
    constexpr int kExposureTicks = 200; // 600 s a -80
    constexpr int kRecoveryTicks = 100; // 300 s a +15, no acampamento
    constexpr float kRestCap = 600.0f;  // segundos de efeito ao sair

    const ThermalParams thermal;
    const ConsequenceParams consequence;
    const bool print = ProbeRequested();

    std::array<std::array<float, kCycles>, 3> debt_at_end{};
    for (std::size_t v = 0; v < kVariants.size(); ++v) {
        const Variant& variant = kVariants[v];
        ThermalInput input;
        input.delta_seconds = kDt;
        float rest = 0.0f;
        for (int cycle = 0; cycle < kCycles; ++cycle) {
            float debt_before_rest = 0.0f;
            for (int tick = 0; tick < kExposureTicks + kRecoveryTicks; ++tick) {
                const bool recovering = tick >= kExposureTicks;
                input.ambient_temp = recovering ? 15.0f : -80.0f;
                const bool rested = recovering || rest > 0.0f;
                ThermalParams params = rested ? RestedParams(thermal, input.prev_body_temp) : thermal;
                if (variant.debt_slows) {
                    params = DebtSlowedParams(params, input.prev_body_temp, input.prev_exposure_debt, consequence);
                }
                const ThermalOutput out = Tick(input, params);
                input.prev_body_temp = out.body_temp;
                input.prev_exposure_debt = out.exposure_debt;
                if (!recovering) {
                    rest = std::max(0.0f, rest - kDt);
                }
                if (tick == kExposureTicks - 1) {
                    debt_before_rest = out.exposure_debt;
                }
            }
            // Sair do acampamento: o descanso vem cheio - ou, na C, encurtado
            // pela divida.
            rest = variant.debt_shortens_rest ? kRestCap * RecoveryFactor(input.prev_exposure_debt, consequence) : kRestCap;
            debt_at_end[v][static_cast<std::size_t>(cycle)] = input.prev_exposure_debt;
            if (print) {
                std::cout << "SONDA_DIVIDA variante=" << variant.name << " ciclo=" << (cycle + 1)
                          << " divida_fim_exposicao=" << debt_before_rest
                          << " divida_fim_ciclo=" << input.prev_exposure_debt
                          << " corpo_fim_ciclo=" << input.prev_body_temp
                          << " descanso_seguinte=" << rest << "\n";
            }
        }
    }

    // O que o teste trava e o que a sonda mediu - ver o registro da fase.
    const auto increment = [&](std::size_t v, int cycle) {
        return debt_at_end[v][static_cast<std::size_t>(cycle)] - debt_at_end[v][static_cast<std::size_t>(cycle - 1)];
    };
    for (std::size_t v = 0; v < kVariants.size(); ++v) {
        for (int cycle = 0; cycle < kCycles; ++cycle) {
            LW_CHECK(std::isfinite(debt_at_end[v][static_cast<std::size_t>(cycle)]));
        }
        // Nenhuma variante acelera: o incremento do ultimo ciclo nao passa do
        // terceiro. Na B e o piso da recuperacao que segura - sem ele, divida
        // alta -> aquecer mais devagar -> mais tempo acima de 50 -> mais divida.
        LW_CHECK(increment(v, kCycles - 1) <= increment(v, 2) * 1.01f);
    }
    // A escolhida custa pouco acima do nucleo (medido: 41,7 contra 35,2 por
    // ciclo)...
    LW_CHECK(increment(1, 2) >= increment(0, 2));
    LW_CHECK(increment(1, 2) <= increment(0, 2) * 1.3f);
    // ...e a descartada custa mais que o dobro dela (medido: 101,9) - o descanso
    // encurtado joga o jogador de volta ao frio sem a protecao.
    LW_CHECK(increment(2, 2) > increment(1, 2) * 1.5f);
}
