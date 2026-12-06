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

        // D336: the insulation wet clothing loses is a curve of the wetness
        // the body feels (wet_body): perda_por_molhado * wet_body ^
        // perda_molhado_curva. Soaked (1) loses perda_por_molhado - all of it
        // by default: a soaked garment no longer holds the cold back. The
        // exponent 1.5 keeps the damp end near the line it replaces (0.3 lost
        // 15% under 0.5 * w and loses 16% now), so only the soaked end moves.
        // Was 0.50 linear (N-3), which left a soaked fur half its warmth.
        float perda_por_molhado = 1.0f;
        float perda_molhado_curva = 1.5f;
        // D336: in the warm, wet clothing cools - the target on the warm side
        // is env * (1 + retention - wet_body * molhado_resfria_calor). 0.30 is
        // under the 0.6 most dry clothing traps (calor_retido_maximo), so
        // overdressing still weighs more than the water.
        float molhado_resfria_calor = 0.30f;

        // D310: in the water (swimming) the clothing keeps this share of its
        // insulation - 0 = it does not protect at all. Soaked is not enough:
        // a soaked fur still kept half, and a swim in -55 felt like the air.
        float roupa_na_agua = 0.0f;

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

        // D212: the most the fires lift the environment to, together, in any
        // number, at any distance, on any level. The fire fills what is
        // missing up to this line and never past it, and the difficulty does
        // not scale it. 36 leaves the naked body at 36 and the common
        // clothing (18) at about 40 - Quente, never Superaquecido (50) - and
        // the full fur set (64) at 45. Past Quente only the place itself,
        // heavy clothing, effort or magic carry the body.
        float teto_fogo = 36.0f;

        // --- The clothing in the HEAT ---
        // Above zero the clothing does not add heat, it traps the heat the
        // world gives: target = env * (1 + retention), with retention =
        // maximo * insulation / (insulation + meia). 0 with no clothing,
        // saturating at `maximo`. `meia` is the insulation that retains half
        // the maximum; 64 is a full, dry fur set, so that set sits at half.
        // PROVISIONAL maximo: calibrated against the tavern hearth.
        // D339: 0.5/64 -> 0.75/128. Round 10 at the fire (environment 36):
        // the fur (54.4) aimed at 44.3 and the robe (12.6) at 39.0, and the
        // gap read small. The straighter curve keeps the full hide set (64,
        // the forge's calibration) at the same 0.25 and lowers the light
        // clothing more than the heavy: fur 44.1, robe 38.4, same order. The
        // maximum stays under the Exaustao border: 36 * 1.75 = 63 < 70.
        float calor_retido_maximo = 0.75f;
        float calor_retido_meia = 128.0f;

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

        // D262 - extreme cold in the open: the clothing slows the cold, it no
        // longer holds it. The place read for this is the environment with
        // the wind at full strength (no sealing) and no drying cost, after
        // the fire, food, drink and magic - a fire or a skin spell lifts the
        // player out of it. Colder than extremo_inicio the rule starts, at
        // extremo_pleno it is whole, a line between. Under it the target is
        // pulled down to at most extremo_alvo (past the Death border, so the
        // body gets there) and the clothing brakes the cooling instead:
        // rate * 1 / (1 + extremo_freio * share), share = the part of the
        // cold the clothing blocks. Round 8 blizzard: place -55 + wind -14.7
        // = -69.7, whole; a calm snowfall (-55) stays out of it.
        // [Modelo] fExtremoInicio, fExtremoPleno, fExtremoAlvo, fExtremoFreio.
        // An inicio at -200 turns the rule off.
        float extremo_inicio = -58.0f;
        float extremo_pleno = -68.0f;
        float extremo_alvo = -100.0f;
        float extremo_freio = 6.0f;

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
