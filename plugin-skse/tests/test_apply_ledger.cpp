// test_apply_ledger.cpp
// Fase 4, Etapa A - o delta aplicado e EXATAMENTE o delta removido.
//
// O caso existe porque modificador continuo mexido a cada tique acumula lixo
// no ator se quem tira calcular um numero diferente do que pos. O "motor"
// aqui e um float que recebe `+= delta`, que e a conta que o jogo faz no
// modificador.

#include "TestFramework.h"

#include "Apply/ModifierLedger.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

using namespace Longwinter::Apply;

namespace
{
    // Gerador deterministico: a sequencia e a mesma em toda rodada.
    struct Lcg
    {
        std::uint32_t state = 12345u;
        float Next(float lo, float hi)
        {
            state = state * 1664525u + 1013904223u;
            const float unit = static_cast<float>(state >> 8) / static_cast<float>(1u << 24);
            return lo + (hi - lo) * unit;
        }
    };

    bool SameBits(float a, float b)
    {
        return std::memcmp(&a, &b, sizeof(float)) == 0;
    }
}

// Sozinho no modificador: a cada passo o motor tem bit a bit o que o ledger
// diz, e depois de zerar o motor esta em 0 exato - apos dez mil tiques de
// alvos que mudam o tempo todo.
LW_TEST(Ledger_AppliedEqualsRemoved_Exactly)
{
    Lcg rng;
    ModifierLedger ledger;
    float engine = 0.0f;
    bool in_step = true;
    for (int tick = 0; tick < 10000; ++tick) {
        engine += ledger.Step(rng.Next(-40.0f, 5.0f));
        in_step = in_step && SameBits(engine, ledger.Applied());
    }
    LW_CHECK(in_step);
    engine += ledger.Zero();
    LW_CHECK(SameBits(engine, 0.0f));
    LW_CHECK_EQ(ledger.Applied(), 0.0f);

    // Zerar de novo nao emite nada, e reaplicar depois de zerar recomeca limpo.
    LW_CHECK_EQ(ledger.Zero(), 0.0f);
    engine += ledger.Step(-12.5f);
    LW_CHECK(SameBits(engine, -12.5f));
    engine += ledger.Zero();
    LW_CHECK(SameBits(engine, 0.0f));
}

// Com outro efeito somando no mesmo modificador, o que volta e o que havia,
// ate o arredondamento das somas - que nao cresce ao ponto de se ver.
// O que o ledger impede e o outro erro, o que cresce a cada volta.
LW_TEST(Ledger_SharedModifier_ReturnsToBaseline)
{
    Lcg rng;
    ModifierLedger ledger;
    const float baseline = 37.3f; // de outro mod, de uma pocao, do jogo
    float engine = baseline;
    for (int tick = 0; tick < 10000; ++tick) {
        engine += ledger.Step(rng.Next(-40.0f, 5.0f));
        if (tick % 97 == 0) {
            engine += 0.25f; // o outro efeito tambem mexe
            engine -= 0.25f;
        }
    }
    engine += ledger.Zero();
    LW_CHECK_NEAR(engine, baseline, 1e-3);
}

// O erro que motiva o ledger, medido: recalcular "quanto tirar" pela regra
// de agora, e nao pelo que se aplicou, deixa sobra no ator quando a regra
// mudou no meio. Nao e hipotese - e este numero.
LW_TEST(Ledger_RecomputingOnRemoval_LeavesResidue)
{
    float engine = 0.0f;
    const float applied_under_old_rule = -12.0f; // volume 90, fator 0,004 -> 12%
    engine += applied_under_old_rule;
    const float recomputed_under_new_rule = -8.0f; // .ini relido com outro fator
    engine -= recomputed_under_new_rule;
    LW_CHECK(std::fabs(engine) > 1.0f); // sobra -4 no ator, e a cada volta mais

    ModifierLedger ledger;
    float engine2 = 0.0f;
    engine2 += ledger.Step(applied_under_old_rule);
    engine2 += ledger.Zero(); // o ledger tira o que POS, qualquer que seja a regra agora
    LW_CHECK(SameBits(engine2, 0.0f));
}

// Passo menor que o minimo nao escreve nada e nao perde a conta.
LW_TEST(Ledger_MinStep_SkipsWithoutDrift)
{
    ModifierLedger ledger;
    float engine = 0.0f;
    engine += ledger.Step(-10.0f, 0.01f);
    LW_CHECK_EQ(ledger.Step(-10.005f, 0.01f), 0.0f);
    LW_CHECK_EQ(ledger.Applied(), -10.0f);
    engine += ledger.Step(-10.02f, 0.01f);
    LW_CHECK(SameBits(engine, ledger.Applied()));
    engine += ledger.Zero();
    LW_CHECK(SameBits(engine, 0.0f));
}

// Alvo nao finito vale 0 - nunca vai NaN para o ator.
LW_TEST(Ledger_NonFiniteTarget_IsZero)
{
    ModifierLedger ledger;
    float engine = 0.0f;
    engine += ledger.Step(-5.0f);
    engine += ledger.Step(std::numeric_limits<float>::quiet_NaN());
    LW_CHECK(SameBits(engine, 0.0f));
    engine += ledger.Step(std::numeric_limits<float>::infinity());
    LW_CHECK(SameBits(engine, 0.0f));
    LW_CHECK(std::isfinite(ledger.Applied()));
}
