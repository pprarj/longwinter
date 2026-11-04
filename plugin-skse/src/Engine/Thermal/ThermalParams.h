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

        // esfriar do conforto a hipotermia ~5 min exposto; P1 acelerado norte letal
        float taxa_esfriar = 0.022f;

        // perto de uma fogueira, sair da hipotermia em cerca de 3 min
        float taxa_aquecer = 0.035f;

        // Warming from the comfort band UP - heating past comfort, not
        // recovering from the cold. taxa_aquecer only carries the body up to
        // the lower edge of the band; from there on, this one. Next to a
        // forge, in four pieces of hide, on the middle level, the body goes
        // from comfort to fainting (90) in about 6 real minutes - 2 game
        // hours at the default timescale of 20. A few items at the anvil
        // cost nothing; an evening of levelling Smithing does.
        float taxa_calor = 0.019f;

        // molhado no frio agrava ~55% (P1 - agua gelida letal)
        float agravo_molhado = 0.55f;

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

        // How a heat source's contribution falls with distance in meters:
        // contribution = output / (1 + d*d * this factor). QUADRATIC, so the
        // heat dies away from the fire instead of leaving a long tail across
        // a hall. Calibrated so that, naked beside a tavern hearth, the
        // hardest level is warm and not overheated. What it gives: a Medium
        // at 2.7 m 20.93, at 10 m 1/13.5 of its output; a Large camp fire at
        // 1.5 m 46.83, at 3 m 28.24, at 4.5 m 16.99.
        float calor_queda_por_distancia = 0.125f;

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

        // D129 - roupa REDUZ, nunca anula: teto no frio (<100%). Naked em
        // -90/+90, vestido + fogo recupera; com teto <1 o mesmo frio intenso
        // ainda penetra. 0.88 = no maximo 88% do frio e bloqueado: em -100
        // restam -12 mesmo com isolamento infinito; em -50 restam -6.
        // Parametro, ini [Modelo] fIsolamentoTeto.
        float isolamento_teto = 0.88f;

        // D156 - wet in the cold does not recover. With wetness at or above
        // `molhado_sem_recuperar`, a place colder than `molhado_frio_limiar`
        // and less than `molhado_calor_limiar` from heat sources (fires,
        // forges - SumHeatSources), the body does not warm at all; it may
        // still cool. Next to heat it recovers as before. 0 for the cold
        // line puts a clear day on the Dawnstar coast (about -23) on the
        // cold side and a clear day in Whiterun (about +1) on the mild one.
        // 5 for the heat is the same "near a fire" line the drying uses.
        // A wetness line above 1 turns the rule off.
        float molhado_sem_recuperar = 0.30f;
        float molhado_frio_limiar = 0.0f;
        float molhado_calor_limiar = 5.0f;

        // D160 (M2) - drying costs heat. The part of the drying the body pays
        // for (ThermalInput::evaporation, wetness per second) enters the
        // ENVIRONMENT as a loss, the same place the wind enters - never the
        // body's accumulator (Q25: that diverged to -100). The cost
        // saturates: cost = maximo * rate / (rate + meia). Physics gives a
        // cost proportional to the rate, but the game dries clothing many
        // times faster than the world does, so a linear cost would turn a
        // short drying in mild air into a deep freeze; the saturation keeps
        // the paid total honest in the cold and bounded in the mild.
        // 30 is about what a dressed body loses to a clear Dawnstar day
        // (resting metabolism, ~100 W, against ~5 W per degree for 1.5 clo,
        // ~1.2 points of this scale per degree); 0.048 per minute (0.0008/s) is
        // the paid rate of a dressed traveller drying on that day in a light
        // breeze. The half rate is per MINUTE so the menu can show it.
        // [Modelo] fCustoSecarMaximo, fCustoSecarMeia.
        float custo_secar_maximo = 30.0f;
        float custo_secar_meia = 0.048f; // wetness per minute

        // The cold-water terms, as parameters (D160). Values are the ones
        // the code carried since the swim-shock rule: the target drops by
        // `choque_nado` when swimming wet in a cold target; cooling runs
        // `esfriar_agua_gelida` times faster soaked in a deep cold target,
        // and `esfriar_agua_gelida_plena` times in frigid water.
        // [Modelo] fChoqueNado, fEsfriarAguaGelida, fEsfriarAguaGelidaPlena.
        float choque_nado = 22.0f;
        float esfriar_agua_gelida = 3.0f;
        float esfriar_agua_gelida_plena = 6.0f;
    };
}
