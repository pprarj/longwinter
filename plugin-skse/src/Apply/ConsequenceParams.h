#pragma once

// ConsequenceParams.h
// Longwinter - Apply (camada de aplicacao, pura)
//
// Quanto cada consequencia custa. Nenhum numero aqui e decisao de mecanica:
// e parametro de balanceamento, com a origem ao lado, exposto no .ini
// ([Consequencias]). Todos se aplicam ANTES do `dano` do nivel - a tabela de
// dificuldade e uma so (DifficultyTable), e e ela que escala.
//
// Unidades: vida e fracao da vida MAXIMA do ator (0..1), para o frio morder
// igual no nivel 1 e no nivel 60; tempo em segundos reais, o mesmo relogio
// do tique.

#include <string>

namespace Longwinter::Apply
{
    struct ConsequenceParams
    {
        // --- Dano de frio (Q23): continuo, por segundo, por estagio ---

        // Congelando: de vida cheia ate o piso em ~7,5 min. Mesma ordem de
        // grandeza do "conforto -> hipotermia em ~8 min" do modelo: quem fica
        // parado na faixa tem o tempo de uma descida inteira para reagir.
        float dano_congelando_por_segundo = 0.002f;

        // Hipotermia: de vida cheia ate o piso em ~2 min. Quatro vezes o de
        // cima - e o estagio que antecede a Morte, e tem de doer como tal.
        float dano_hipotermia_por_segundo = 0.008f;

        // O dano de frio nunca leva a vida abaixo desta fracao. Quem mata e
        // o estagio Morte, e so ele: a letalidade fica legivel pelo estagio,
        // e ninguem morre de "dor acumulada" numa faixa que diz "doi".
        float dano_frio_piso_vida = 0.10f;
        // D164: within this fraction of maximum health above the floor, while
        // cold damage runs, natural health regeneration stops. Without it the
        // engine regenerates a sliver, the next tick takes it back, and the
        // bar saws against the floor (2026-11-04 round).
        float dano_frio_piso_margem = 0.02f;

        // --- Congelamento terminal (Q29) ---

        // Enquanto o marcador estiver aceso, esta fracao da vida maxima fica
        // fora de alcance - e aquecer nao devolve; so as tres curas. Um
        // sexto: visivel na barra, sem virar sentenca.
        float congelamento_penalidade_vida = 0.15f;

        // --- Frio -> regeneracao de magicka + stamina (Q37 + Frostfall paridade) ---
        // Frostfall Hypothermia Spell 2..5: -10/-25/-50/-75% em Health/Magicka/Stamina Regen.
        // Nosso eixo StaminaRateMult espelha magicka: mesma rampa 25..90, mesmo dano escalado.

        // A penalidade comeca na borda da banda de conforto do modelo (25) e
        // fica plena no limiar da Morte (90), linear entre os dois.
        float magicka_frio_inicio = 25.0f;
        float magicka_frio_pleno = 90.0f;
        // Fracao da regeneracao removida no pleno. Metade: sentido em
        // combate, sem desligar o mago.
        float magicka_frio_maximo = 0.5f;

        float stamina_frio_inicio = 25.0f;
        float stamina_frio_pleno = 90.0f;
        float stamina_frio_maximo = 0.5f;

        // --- Calor -> tempo de conjuracao, offset ABSOLUTO (Q37) ---

        // Comeca no Superaquecido (50) e fica pleno no teto do modelo (100).
        float conjuracao_calor_inicio = 50.0f;
        float conjuracao_calor_pleno = 100.0f;
        // Segundos somados a carga no pleno. 0,5 s = uma carga inteira de
        // Fireball a mais: o motivo de ser offset e nao fracao e justamente
        // que uma fracao de 0,5 s nao se percebe.
        float conjuracao_calor_maximo_segundos = 0.5f;

        // --- Divida de exposicao (Q20): paga no tempo de recuperacao ---

        // A divida em que a recuperacao anda na METADE da velocidade.
        // Recuperacao = aquecer vindo do frio, esfriar vindo do calor.
        // 100 = ~2 min na borda da Morte (excesso 40 * 0,02 = 0,8 por s).
        float divida_referencia = 100.0f;
        // A recuperacao nunca fica mais lenta que esta fracao da normal. E o
        // piso que garante que o laco "divida -> recuperacao lenta -> mais
        // tempo fora da banda -> mais divida" converge em vez de disparar.
        float divida_recuperacao_piso = 0.4f;
        // Faixas do aviso ao jogador: a divida nao pode ser invisivel.
        float divida_aviso_leve = 25.0f;
        float divida_aviso_pesada = 100.0f;

        // --- Desmaio por calor ---

        // Entre dois desmaios seguidos, parado no estagio. Sem isto o
        // desmaio dispara a cada tique e vira trava.
        float desmaio_intervalo_segundos = 30.0f;

        // --- Volume (Q31/Q33) ---

        // Teto por eixo. O modelo da ~16% no volume maximo; o teto so
        // protege contra roupa modada absurda levar a velocidade a zero.
        float volume_teto = 0.5f;

        // --- D204 (over D133/D163) - Lentidao em rampa (frio e calor) ---

        // The slowness grows with the body temperature, without a step:
        // 0 at `inicio` (the entry of Congelando / Superaquecido, |body| 50),
        // `maximo` at `pleno` (the entry of Morte / Desmaio, |body| 90) and
        // held past it. Composition with the bulk is multiplicative on the
        // Speed axis: (1 - volume) * (1 - termico).
        // 0.79: NPC_Default_MT runs at 370 and walks at 80.1 units/s (MOVT,
        // Skyrim.esm, read 2026-11-17); a run is no faster than a walk when
        // (1 - s) * 370 <= 80.1, s >= 0.7835. At 0.79 a run is 77.7 u/s.
        // SpeedMult scales walk and run alike.
        float lentidao_frio_inicio = 50.0f;
        float lentidao_frio_pleno = 90.0f;
        float lentidao_frio_maximo = 0.79f;
        float lentidao_calor_inicio = 50.0f;
        float lentidao_calor_pleno = 90.0f;
        float lentidao_calor_maximo = 0.79f;

        // --- D205 - A luta suspende as penalidades ---

        // On, while the player is in combat the thermal slowness and the
        // magicka and stamina regeneration penalties are taken off, and a
        // faint waits for the fight to end. The body temperature still moves.
        bool combate_suspende = true;

        // --- Calor letal no Realista ---

        // O Realista mata por calor SO com isto ligado. Desligado, o calor
        // do Realista se comporta como o do Intermediario (desmaia). Nasce
        // desligado: hoje o conjunto de inverno sozinho leva um interior
        // habitado a Superaquecido, e ligar a morte sobre isso publicaria
        // o defeito com dentes.
        bool calor_letal_ligado = false;

        // D171 - a ceiling on what the last cold stage does, set by the
        // player: 0 nothing past the damage and the slowness, 1 a faint at
        // most, 2 what the level does (only Realistic kills, D134). The
        // default 2 is today's behaviour on every level.
        int desfecho_frio_maximo = 2;

        // --- A aplicacao no ator ---

        // Interruptor geral. Desligado, nada morde: os modificadores voltam
        // a zero, o offset de conjuracao vai a zero, e a divida deixa de
        // atrasar a recuperacao. O nucleo continua medindo.
        bool ligado = true;

        // O arco nao tem base de onde escalar - o bonus de puxar descansa em
        // 0. Quanto vale a penalidade inteira no ActorValue: 1 = a fracao
        // vai direto, "0,16 mais lento". A escala real do motor se mede em
        // jogo; este numero e a primeira aposta.
        float arco_escala = 1.0f;

        // A menor mudanca que vale uma escrita no ator, como fracao da escala
        // do eixo: 0,002 de 100 de velocidade = 0,2 ponto. Poupa escrita por
        // tique sem perder a conta (o ledger guarda o total exato).
        float passo_minimo = 0.002f;

        // A velocidade de movimento so e recalculada pelo motor quando o peso
        // carregado muda. Ligado, cada troca do modificador de velocidade vem
        // com um toque de `refresco_carga` na capacidade de carga - pelo
        // mesmo ledger, entao sai inteiro.
        bool refrescar_velocidade = true;
        float refresco_carga = 0.01f;

        // O desmaio: o vigor vai a zero e o corpo cai, com este empurrao a
        // partir de onde o jogador esta. 0 = cai onde esta, sem ser lancado.
        float desmaio_empurrao = 0.0f;

        // --- NPCs and followers (the NPC module, section [NPCs]) ---

        // Module switch. Off, no actor other than the player is harvested,
        // and everything this mod put on one is taken back the next tick.
        // Born OFF: a module that never ran in game does not run by default,
        // and a build of another session's work in this tree cannot carry it
        // live into a measurement. Fase 6, Etapa C turns it on after measuring.
        bool npc_ligado = false;

        // The most NPCs the tick handles at once, followers not counted.
        // Above it the rest go untouched - a ceiling the player can read,
        // instead of a cost discovered in a crowded town at night.
        // PROVISIONAL: nobody has measured the cost per actor yet; the first
        // measurement in a full town replaces this number.
        int npc_teto_atores = 40;

        // Where a follower's cold damage may go at the Death stage:
        //   0 - nowhere: it stops at the damage floor, never down;
        //   1 - essential followers go to zero and the game takes them into
        //       bleedout (an essential actor cannot die);
        //   2 - protected followers too. A protected actor dies only to the
        //       player - unmeasured for damage with no attacker, so off by
        //       default until it is.
        // A follower that may not go to zero stays at the floor: never dead.
        int seguidor_bleedout = 1;

        // How a follower's movement speed change is refreshed:
        //   0 - no nudge at all;
        //   1 - a PULSE on carry weight, up and back down in the same call,
        //       so no save can catch it standing (a follower's modifiers live
        //       only in memory, and a nudge left standing would stay on the
        //       actor after a load);
        //   2 - the player's standing alternation. UNSAFE across a save on a
        //       follower - it exists only as the control arm of the
        //       measurement that decides between 0 and 1.
        // Whether the engine needs any nudge at all is unmeasured.
        int seguidor_refresco = 1;

        // --- Desmaio e resgate (D134, D158) ---
        // What happens AFTER a faint: the pure draw is Apply/Faint, the world
        // is read only when the faint happens. Defaults: defensible picks,
        // not measured; the A outcome (wake where you fell) is the common one.
        // Off, a faint is the ragdoll and the fade in place (0.2.20).
        bool resgate_ligado = true;
        // On a lethal level the last stage faints FIRST and only a failed
        // rescue can kill (D134: death is the outcome of a failure). Off,
        // the lethal stage kills on the spot, as before.
        bool resgate_desmaio_antes_da_morte = true;
        // Cold: settlement and road ADD (D134), linear with distance - full at
        // 0 m, nothing at the reach. A standing follower adds a flat share;
        // one in bleedout adds nothing. Never a certainty: capped.
        float resgate_aldeia_chance = 0.60f;
        float resgate_aldeia_alcance_m = 1000.0f;
        float resgate_estrada_chance = 0.35f;
        float resgate_estrada_alcance_m = 40.0f;
        float resgate_seguidor_chance = 0.30f;
        float resgate_seguidor_alcance_m = 30.0f;
        float resgate_chance_teto = 0.95f;
        // Not rescued on a road: robbed (this chance), a fraction of the gold
        // drawn between the two values.
        float resgate_roubo_chance = 1.0f;
        float resgate_roubo_ouro_min = 0.25f;
        float resgate_roubo_ouro_max = 0.60f;
        // Not rescued where the level makes that side lethal: death with this
        // chance, otherwise wake where you fell.
        float resgate_morte_chance = 0.35f;
        // Heat: the place takes you in - the nearest of water and shade
        // outside, the exit door inside. A standing follower carries you
        // farther (reach multiplied) and adds a share to the chance.
        float resgate_calor_chance = 0.70f;
        float resgate_calor_agua_alcance_m = 60.0f;
        float resgate_calor_sombra_alcance_m = 40.0f;
        float resgate_calor_saida_alcance_m = 150.0f;
        float resgate_calor_seguidor_alcance = 2.0f;
        // The black screen, and the game hours that pass under it (drawn).
        float resgate_tela_preta_segundos = 6.0f;
        // D162: the fall before the black (the knock-out animation plays in
        // it), and the fade back from black. The body stays down through
        // the black and the fade, and gets up only once the screen is back.
        float resgate_queda_segundos = 3.0f;
        float resgate_volta_do_preto_segundos = 3.0f;
        // D162: on waking, a message box (what happened, the hours, the gold)
        // instead of the corner notification.
        bool resgate_caixa_ao_acordar = true;
        float resgate_horas_min = 2.0f;
        float resgate_horas_max = 6.0f;
        // The body on waking. Where you fell: the bottom of the stage before
        // the last (Hypothermia / Heat exhaustion). Rescued: well inside the
        // cold or hot band, not comfortable.
        float resgate_corpo_no_lugar_frio = -89.0f;
        float resgate_corpo_no_lugar_calor = 89.0f;
        float resgate_corpo_resgatado_frio = -55.0f;
        float resgate_corpo_resgatado_calor = 55.0f;
        // Waking at the water's edge, at least this wet.
        float resgate_umidade_agua = 0.5f;
        // After waking, no new faint for this long - on top of the faint
        // interval. What keeps a wet A in the last stage from a faint loop.
        // D232: 180 -> 60. A minute covers getting up and reaching shelter;
        // 180 s held Morte for minutes while held menus paused the count.
        float resgate_intervalo_apos_acordar_segundos = 60.0f;
        // D309: in the water the hold after waking drops to this - 0 = none.
        // Freezing water is the place that kills; a grace there only delays it.
        float resgate_intervalo_apos_acordar_agua_segundos = 0.0f;
        // D315: the animated cold fall (the clip on OAR, the player only, third
        // person). Off, or no ACK from the OAR in resgate_queda_ack_espera, the
        // ragdoll fall. The times are the package's (MAPA-AUDIO): from the ACK,
        // the knees, the body, a sound dropped past resgate_queda_som_atraso of
        // lateness, and the black just after the body is down.
        bool resgate_queda_animada = true;
        float resgate_queda_ack_espera = 2.0f;
        float resgate_queda_som_joelhos = 2.35f;
        float resgate_queda_volume_joelhos = 0.25f;
        float resgate_queda_som_corpo = 4.08f;
        float resgate_queda_volume_corpo = 0.80f;
        float resgate_queda_som_atraso = 0.45f;
        float resgate_queda_escuro = 5.0f;
        // D234: waking in water - how far the dry point is searched.
        float resgate_seco_alcance_m = 150.0f;
        // D185: the places a rescue never takes the player to while they are
        // closed to them - "Place>Key" pairs, comma separated, each a
        // "Plugin|FormID": the place a location or a location keyword, the key
        // a faction the player must be in, a quest with "@stage" the quest
        // must have reached, or a race the player is; a place with no key is
        // closed unless another entry opens it (D185, D193). A closed
        // settlement is skipped and the next nearest serves. Default: the
        // College of Winterhold (its faction), the two Dark Brotherhood
        // sanctuaries (the Brotherhood's faction), the Orc strongholds (the
        // Orc friendship faction, or an Orc player) and the homesteads (the
        // three Hearthfire plots once bought; any other homestead stays
        // closed). Empty: none.
        std::string resgate_lugares_fechados = "Skyrim.esm|076F3A>Skyrim.esm|01F259, Skyrim.esm|019429>Skyrim.esm|01BDB3, Skyrim.esm|03444E>Skyrim.esm|01BDB3, Skyrim.esm|0130E9>Skyrim.esm|024029, Skyrim.esm|0130E9>Skyrim.esm|013747, Skyrim.esm|0130E9>Skyrim.esm|0A82B9, HearthFires.esm|004D57, HearthFires.esm|00308A>HearthFires.esm|00305E@100, HearthFires.esm|005209>HearthFires.esm|00BE09@100, HearthFires.esm|00520A>HearthFires.esm|010BEE@100";

        // D210: the rescue that varies. The settlement is drawn among the
        // nearest open ones - the nearest always, then the others within
        // resgate_sorteio_raio_m of the player, at most resgate_sorteio_quantos
        // in all - each weighted 1 / (1 + distance / resgate_sorteio_escala_m),
        // so the near one is likelier and never certain. Inside it the
        // interior is drawn among the habitable ones (a location keyword in
        // resgate_interiores, none in resgate_interiores_fora), the inn
        // weighing resgate_peso_estalagem and the others 1. The chance of the
        // rescue still reads the nearest (fAldeiaAlcance): only the place varies.
        // D216: 1500 (was 3000), and only settlements of the hold the
        // player fell in enter the draw.
        float resgate_sorteio_raio_m = 1500.0f;
        int resgate_sorteio_quantos = 3;
        float resgate_sorteio_escala_m = 1000.0f;
        float resgate_peso_estalagem = 2.0f;
        // Conserto rodada 10 C (D347): the order of preference inside a
        // settlement - inn 2, temple 1.5, any other house 1 - and the seat of
        // the Jarl out: every Jarl's hall carries LocTypeCastle (read in the
        // houseCARL, 2026-11-27), and Winterhold's longhouse also LocTypeHouse.
        float resgate_peso_templo = 1.5f;
        std::string resgate_interiores = "LocTypeInn, LocTypeHouse, LocTypeTemple";
        std::string resgate_interiores_fora = "LocTypePlayerHouse, LocTypeCemetery, LocTypeJail, LocTypeDungeon, LocTypeCastle";

        // D256: what each cold stage takes besides the slowness, the damage
        // and the magicka and stamina regeneration above: the health
        // regeneration in Cold (from Freezing on D233 already takes all of
        // it), and skill points - combat (One-Handed, Two-Handed, Archery,
        // Block) and magic (the five schools) share one value, lockpicking
        // and pickpocket another, sneak and speech a third, from
        // Hypothermia on. Scaled by the level's multiplier, never held back
        // in a fight (D205 holds back movement and regeneration only), and
        // never taking a skill below zero. Origin: the hypothermia levels of
        // Frostfall (mechanism only), its Cold, Very cold, Freezing and
        // Freezing to death read as ComFrio, Congelando, Hipotermia, Morte.
        float regen_vida_comfrio = 0.10f;
        float pericia_combate_congelando = 10.0f;
        float pericia_combate_hipotermia = 30.0f;
        float pericia_combate_morte = 60.0f;
        float pericia_ladino_congelando = 30.0f;
        float pericia_ladino_hipotermia = 60.0f;
        float pericia_ladino_morte = 100.0f;
        float pericia_furtividade_fala_hipotermia = 30.0f;
        float pericia_furtividade_fala_morte = 60.0f;

        // D257: frostbite by body part. A draw every ulceracao_intervalo_segundos
        // while the body is at least ulceracao_limiar cold (70: the entry of
        // Hypothermia), one roll per bare part at ulceracao_chance; a part
        // climbs a grade per hit up to ulceracao_teto. A cold faint draws
        // once more, at ulceracao_chance_resgate. Warmer than
        // ulceracao_cura_limiar (25: out of Cold), a part heals one grade per
        // ulceracao_cura_segundos; a bed, a shrine or a cure disease potion
        // (D083) heals it all. The penalties are per grade.
        bool ulceracao_ligada = true;
        float ulceracao_limiar = 70.0f;
        float ulceracao_intervalo_segundos = 60.0f;
        float ulceracao_chance = 0.10f;
        int ulceracao_teto = 3;
        float ulceracao_chance_resgate = 0.50f;
        float ulceracao_cura_segundos = 300.0f;
        float ulceracao_cura_limiar = 25.0f;
        float ulceracao_corpo_regen = 0.15f;
        float ulceracao_cabeca_fala = 10.0f;
        float ulceracao_cabeca_magia = 10.0f;
        float ulceracao_maos_armas = 10.0f;
        float ulceracao_maos_ladino = 20.0f;
        float ulceracao_maos_arco = 0.05f;
        float ulceracao_maos_conjuracao = 0.15f;
        float ulceracao_pes_velocidade = 0.10f;
        float ulceracao_pes_furtividade = 10.0f;

        // D260: a faint in first person darkens the screen to black over
        // resgate_blackout_segundos instead of the fall the camera cannot see.
        bool resgate_blackout_primeira_pessoa = true;
        float resgate_blackout_segundos = 3.0f;

        bool operator==(const ConsequenceParams&) const = default;
    };
}
