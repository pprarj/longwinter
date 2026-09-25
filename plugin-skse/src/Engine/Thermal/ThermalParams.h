#pragma once

// ThermalParams.h
// Longwinter - Engine/Thermal (nucleo puro)
//
// A tabela de parametros do modelo, com a ORIGEM de cada numero ao lado.
// Nenhum parametro aqui e decisao: numero de balanceamento e parametro, e
// todos podem ser sobrescritos pelo .ini.

namespace Longwinter::Engine::Thermal
{
    struct ThermalParams
    {
        // --- Da tabela da Fase 1 ("Os padroes, e de onde saem") ---

        // esfriar do conforto a hipotermia leva cerca de 8 min de jogo exposto
        float taxa_esfriar = 0.015f;

        // perto de uma fogueira, sair da hipotermia em cerca de 3 min
        float taxa_aquecer = 0.035f;

        // molhado no frio agrava cerca de um terco
        float agravo_molhado = 0.35f;

        // roupa encharcada perde metade do isolamento (N-3)
        float perda_por_molhado = 0.50f;

        // roupa de viagem normal nao penaliza; so o exagero
        float volume_limiar = 60.0f;

        // no volume maximo, cerca de 16% de penalidade
        float volume_fator = 0.004f;

        // mesma ordem do laco mais rapido do Frostfall, que rodava em Papyrus
        float tique_segundos = 3.0f;

        // --- Acrescentados nesta fase; o documento nao dava numero ---

        // Q20: quanto a divida de exposicao cresce por segundo de excesso
        // (|T_corpo| acima de 50), por grau de excesso. Nao especificado no
        // documento da Fase 1 - estimativa inicial.
        float divida_acumulo_por_grau_segundo = 0.02f;

        // Q20: quanto a divida de exposicao decai por segundo, em conforto
        // (|T_corpo| <= 25). 0.08 = dez minutos a -80 (divida ~280) se pagam
        // em ~1 h de conforto, um dia de jogo na escala 20: "ontem foi pesado"
        // ainda cobra hoje, e nao na semana que vem. O 0.01 original levava
        // ~8 h reais para a mesma divida - invisivel enquanto ela nao mordia,
        // e uma penalidade de dias depois que a recuperacao passou a pagar.
        float divida_decaimento_por_segundo = 0.08f;

        // Q24/Q38: queda da contribuicao de uma fonte de calor com a
        // distancia em metros - contribuicao = output / (1 + d*d * este
        // fator). QUADRATICA: a forma
        // linear da Fase 1, output / (1 + d * 0.10), tinha cauda longa e
        // deixava metade da saida a 10 m. O NOME do fator ficou, o
        // significado mudou: 0.05 aqui nao e "metade do alcance" do 0.10
        // antigo - perto do fogo as duas curvas quase coincidem, e longe a
        // nova morre (Medium a 13.7 m: 3.85 contra 16.88).
        float calor_queda_por_distancia = 0.05f;

        // --- The clothing in the HEAT ---
        // Above zero the clothing does not add heat, it traps the heat the
        // world gives: target = env * (1 + retention), with retention =
        // maximo * insulation / (insulation + meia). 0 with no clothing,
        // saturating at `maximo`. `meia` is the insulation that retains half
        // the maximum; 64 is a full, dry fur set, so that set sits at half.
        // PROVISIONAL maximo: calibrated against the tavern hearth.
        float calor_retido_maximo = 0.5f;
        float calor_retido_meia = 64.0f;

        // --- Descanso - o que o descanso FAZ ---

        // Com descanso, a taxa de aquecer vale taxa_aquecer * (1 + isto) -
        // SO do lado frio (T_corpo anterior < 0). Do lado quente, aquecer
        // mais rapido seria superaquecer mais rapido, e o descanso nao pode
        // piorar quem ja esquenta. 0.5 = sair da Hipotermia em cerca de dois tercos dos
        // tiques.
        float descanso_bonus_aquecer = 0.5f;

        // Com descanso, o acumulo da divida de exposicao vale o de sempre *
        // (1 - isto). O decaimento nao muda. 0.5 = metade.
        float descanso_reducao_divida = 0.5f;
    };
}
