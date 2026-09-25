#pragma once

// ModifierLedger.h
// Longwinter - Apply (camada de aplicacao, pura)
//
// Um modificador continuo de ActorValue que ESTE mod aplicou, e so ele.
//
// O problema que isto resolve: um modificador mexido a cada tique precisa
// sair inteiro quando sair. Recalcular "quanto tirar" na hora de tirar erra
// sempre que a regra mudou no meio (ini relido, nivel trocado, volume
// diferente), e o erro fica gravado no ator - acumula a cada volta. Por isso
// o ledger GUARDA o que aplicou e so emite deltas: o total no ator e sempre
// a soma exata dos deltas emitidos, e Zero() devolve exatamente o oposto.
//
// A conta imita a do motor de proposito: o motor soma o delta ao
// modificador em float, e o ledger soma o mesmo delta no mesmo float. Assim
// o que o ledger acha que esta aplicado e bit a bit o que o motor recebeu, e
// zerar devolve o modificador ao que era antes - nao "quase". Com outro
// efeito somando no mesmo modificador, a sobra possivel e o arredondamento
// das somas em float - ordem de milesimos depois de horas de tique; o que
// cresce sem limite, e o que isto impede, e remover um numero diferente do
// que se aplicou.

#include <cmath>

namespace Longwinter::Apply
{
    class ModifierLedger
    {
    public:
        // O delta a entregar ao motor para o total aplicado ficar em
        // `target`. Alvo nao finito vale 0. Diferenca menor que `min_step`
        // nao emite nada (devolve 0) e o total fica onde estava - poupa uma
        // escrita por tique sem perder a exatidao.
        float Step(float target, float min_step = 0.0f)
        {
            const float safe = std::isfinite(target) ? target : 0.0f;
            const float delta = safe - _applied;
            if (delta == 0.0f || std::fabs(delta) < min_step) {
                return 0.0f;
            }
            _applied += delta;
            return delta;
        }

        // O delta que remove tudo o que foi aplicado. Depois disto o total
        // e 0 exato, no ledger e no motor.
        float Zero()
        {
            const float delta = -_applied;
            _applied += delta;
            return delta;
        }

        // Esquece sem emitir nada. SO para quando o motor ja perdeu o
        // modificador por conta propria (ator novo, personagem trocado) -
        // em qualquer outro caso, e o jeito de deixar lixo no ator.
        void Forget() { _applied = 0.0f; }

        // Recomeca de um total salvo, sem emitir nada: o motor ja o carrega.
        // SO na carga de um save, e so com o total que este mesmo ledger
        // salvou - ver ActorAxes.h, ClassifyRestore.
        void Adopt(float applied) { _applied = std::isfinite(applied) ? applied : 0.0f; }

        float Applied() const { return _applied; }

    private:
        float _applied = 0.0f;
    };
}
