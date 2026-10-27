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

        // --- D133 - Lentidao por estagio (frio e calor) ---

        // Fracao removida da velocidade em cada estagio profundo, em
        // [0,1]. Composicao com o volume e multiplicativa no eixo Speed:
        // (1 - volume) * (1 - termico). Valores defensaveis, parametro.
        float lentidao_congelando = 0.15f;
        float lentidao_hipotermia = 0.30f;
        float lentidao_superaquecido = 0.15f;
        float lentidao_exaustao = 0.30f;

        // --- Calor letal no Realista ---

        // O Realista mata por calor SO com isto ligado. Desligado, o calor
        // do Realista se comporta como o do Intermediario (desmaia). Nasce
        // desligado: hoje o conjunto de inverno sozinho leva um interior
        // habitado a Superaquecido, e ligar a morte sobre isso publicaria
        // o defeito com dentes.
        bool calor_letal_ligado = false;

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

        bool operator==(const ConsequenceParams&) const = default;
    };
}
