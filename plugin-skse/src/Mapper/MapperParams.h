#pragma once

// MapperParams.h
// Longwinter - Mapper (Fase 2)
//
// Todo numero de balanceamento da camada de colheita. Valor de
// balanceamento e PARAMETRO, nao decisao (CLAUDE.md secao 3): cada um tem
// um padrao defensavel escrito ao lado, e o .ini sobrescreve qualquer um
// sem recompilar. A origem de cada padrao esta na decisao D015,
// com as correcoes medidas em jogo da D023 (amplitude de neve) e da D024
// (interior habitado).
//
// Escala: T_corpo em [-100, 100], o ambiente sem piso. Ancorada na escada
// da D015: um conjunto de pele completo e seco isola 64, e o pior
// lugar vanilla, para quem o veste, e -144. Equipado basta no Basico,
// precisa de fogo no Intermediario, e mata no Realista. A D015 fixou 90 e
// -170; a D040 moveu os DOIS lados em 26, casados - a soma, que e o que
// define a escada, ficou onde estava.

namespace Longwinter::Mapper
{
    // Os tres numeros de um material: isolamento (soma no alvo), vedacao
    // [0,1] (barra vento e agua, atrasa a secagem), volume (penalidade
    // acima de ThermalParams::volume_limiar).
    struct MaterialValues
    {
        float insulation = 0.0f;
        float sealing = 0.0f;
        float volume = 0.0f;
        bool operator==(const MaterialValues&) const = default;
    };

    // O grau de abrigo (Fase 3a, D030): um PISO no ambiente, e nao uma
    // fracao dele. `piso` e o valor na escala do ALVO, depois da severidade -
    // o Mapper divide pela severidade antes de entregar (Camp.cpp). `raio_metros`
    // e o quanto o ator pode estar do centro da tenda e ainda estar dentro.
    struct ShelterGradeValues
    {
        float piso = 0.0f;
        float raio_metros = 0.0f;
        bool operator==(const ShelterGradeValues&) const = default;
    };

    // O material do abrigo (D031): troca chuva por calor. `piso_desloca`
    // soma no piso do grau (e nao pode atravessar a faixa do grau - D030);
    // `barra_chuva` [0,1] e quanto da chuva ele segura; `secar` e a secagem
    // que o abrigo da POR SI, por segundo, mesmo sem roupa. `retem_sol`
    // [0,1] (D046) e quanto do sol DO NIVEL a tenda retem: o sol sobe o piso
    // em dia agradavel e fora da noite - quanto, quem decide e o nivel
    // (`sol_basico`/`sol_intermediario`/`sol_realista`), e o material so diz
    // se segura.
    struct ShelterMaterialValues
    {
        float piso_desloca = 0.0f;
        float barra_chuva = 0.0f;
        float secar = 0.0f;
        float retem_sol = 0.0f;
        bool operator==(const ShelterMaterialValues&) const = default;
    };

    // One line of spells, by tier: Novice, Apprentice, Adept. The plugin
    // record only says WHICH line and WHICH tier is active; the number lives
    // here, in the .ini, so balancing never needs the plugin regenerated.
    struct MagicTierValues
    {
        float novato = 0.0f;
        float aprendiz = 0.0f;
        float adepto = 0.0f;
        bool operator==(const MagicTierValues&) const = default;
    };

    struct MapperParams
    {
        // --- Roupa: peso de cada zona do corpo (soma 1.0) ---
        float peso_corpo = 0.50f;
        float peso_cabeca = 0.15f;
        float peso_maos = 0.15f;
        float peso_pes = 0.20f;

        // --- Roupa: camada 2, pelo tipo que o registro declara ---
        // D040: os tres multiplicados por 64/90, com a tabela de material.
        MaterialValues classe_roupa{ 18.0f, 0.20f, 10.0f };
        MaterialValues classe_leve{ 36.0f, 0.40f, 30.0f };
        MaterialValues classe_pesada{ 26.0f, 0.45f, 75.0f };

        // --- Celula: interior ---
        // Habitado NAO presume a lareira (D024): paredes, teto e gente valem
        // perto de nada, e o calor de um interior vem so das fontes que o
        // leitor encontra na celula. Com 15 a lareira contava duas vezes.
        float interior_habitado = 0.0f;   // casa, taverna, castelo: so as paredes
        // Ressalva da D024, nao decidida: o vapor do "brando" tambem pode
        // estar contado duas vezes, se a semente medir a fonte (calor_outro).
        float interior_brando = -5.0f;    // forte, ruina dwemer (vapor)
        float interior_frio = -15.0f;     // caverna, cripta, mina, toca
        float interior_padrao = -5.0f;    // sem Location nem template: pedra fechada
        float luz_amplitude = 20.0f;      // quanto a cor da luz ambiente desloca o padrao

        // --- Celula: exterior ---
        // A escala do AMBIENTE nao e a do corpo: ambient_temp nao tem piso.
        // Ela e ancorada na ESCADA (decisao
        // D015): no pior lugar vanilla, com um conjunto de inverno completo e
        // seco (Hide nas quatro zonas: isolamento 64, vedacao 0.40),
        // T_lugar + Vento_efetivo = -143.6. Pior caso: regiao de neve (fracao
        // 0.990, MEDIDA em jogo na Fase 2 - D023), nevasca SkyrimStormSnow
        // (windSpeed 0.698, o maior dos masters base, medido), de noite:
        //   T_lugar = 10 - 59.74*0.99 - 43 - 20 = -112.1
        //   Vento_efetivo = -0.698*75 * (1 - 0.40) = -31.4    -> -143.6
        // Pelado, sem vedacao, o vento entra inteiro: -164.5.
        // A D015 calibrou com amplitude 100 e fracao 0.85 (produto 85); a
        // D023 troca a amplitude para recuperar o mesmo produto com a fracao
        // medida (86). A D040 tira 26 do produto (85.14 -> 59.14), casado com
        // os 26 que saem do isolamento da pele. Mexer na AMPLITUDE, e nao no
        // exterior_ameno, e o que deixa a regiao amena onde estava: la a
        // roupa passa a esquentar menos, e quem esta pelado nao muda.
        float exterior_ameno = 10.0f;           // regiao sem neve nenhuma na lista de tempos
        float exterior_amplitude_neve = 59.74f; // D040 (era 86, D023); fracao 1.0 -> 10 - 59.74 = -49.7
        float tempo_neve = -43.0f;
        float tempo_chuva = -8.0f;
        float tempo_agradavel = 3.0f;
        // D160 (M5): the night in two values. A cloudy night (and any night
        // with rain or snow) keeps -20 - the D015 ladder's worst case is a
        // snowy night, so it does not move. A clear night loses heat to the
        // open sky and is colder: 8 more (clear nights run some 5 to 8 C
        // under overcast ones; ~1.2 points of this scale per degree).
        float noite = -20.0f;       // cloudy night, between hora_noite_inicio and hora_noite_fim
        float noite_limpa = -28.0f; // clear night (the weather flagged pleasant)
        float hora_noite_inicio = 20.0f;
        float hora_noite_fim = 6.0f;
        float vento_max = 75.0f;  // windSpeed 1.0 -> Vento_bruto = -75; a nevasca vanilla da -52
        // D160 (M5): the sun of a clear day, out in the open, warms the place
        // by sol_dia, shrinking in a line with the wind to nothing at
        // sol_vento_anula (windSpeed 0..1). 8 is about 6.5 C of direct sun
        // on a dressed body in calm air (the radiant gain of a clear day in
        // apparent-temperature terms) at ~1.2 points per degree; 0.6 is a
        // strong wind, which carries the gain away. Inside a shelter the
        // general sun is shaded and the tent's own (sol x retem_sol) takes
        // its place - never both.
        float sol_dia = 8.0f;
        float sol_vento_anula = 0.6f;
        // D160: the precipitation caps, as parameters (they were fixed in
        // the code, same values). Falling snow over teto_neve drops to it -
        // and to teto_neve_regiao where the region's snow share is at least
        // teto_neve_regiao_fracao; rain over teto_chuva drops to it. A cap
        // set to 100 never fires and leaves the weather term alone.
        float teto_neve = -55.0f;
        float teto_neve_regiao = -75.0f;
        float teto_neve_regiao_fracao = 0.45f;
        float teto_chuva = -28.0f;
        // D166: a mild region (snow share under chuva_amena_fracao, linear
        // from 0) feels rain slowly. Just wet, the wetness reaches the body
        // only by umidade_amena_peso and the rain holds the place under
        // teto_chuva_ameno; under steady rain both grow to the full value
        // (weight 1, teto_chuva) in chuva_amena_minutos real minutes, and
        // fall back as fast out of it. A region at or over the fraction is
        // as before. 0.30 leaves the Dawnstar coast (0.60) alone; 15 minutes
        // is D166's "hypothermia only after a long exposure".
        float chuva_amena_fracao = 0.30f;
        float chuva_amena_minutos = 15.0f;
        float teto_chuva_ameno = 0.0f;
        float umidade_amena_peso = 0.0f;
        // D160: the cold coast, as parameters (same values): outside, the
        // place is held at or under SeaColdFloor * costa_fator where that is
        // colder than costa_limiar. It runs BEFORE the shelter now, so the
        // tent's floor and sun hold on the northern coast.
        float costa_fator = 0.5f;
        float costa_limiar = -8.0f;

        // --- Estado por celula (cautela da BACKLOG, temperatura de comodo):
        // quanto a temperatura corrente anda por segundo em direcao a
        // derivada. <= 0 = instantaneo, que e o comportamento de hoje ---
        float celula_relaxamento_por_segundo = 0.0f;

        // --- Umidade, por segundo real ---
        float molhar_chuva = 0.020f;    // encharca em ~50 s sem vedacao
        // D160 (M4): the rate of WET snow, near freezing - 0.8 of the rain
        // (the study, rule 5: snow near 0 soaks almost like rain). Colder
        // snow wets less: see neve_* below. Was 0.005 for every snow.
        float molhar_neve = 0.016f;
        float secar = 0.004f;           // seca em ~4 min sem vedacao nem calor
        float secar_vedacao_freio = 0.6f; // vedacao 1.0 seca 60% mais devagar
        // D160 (M1): the heat received ADDS a drying of its own,
        // secar * secar_por_calor * heat (with the sealing brake), instead of
        // multiplying the air's. 0.10 makes a large fire at 1 m (53) dry
        // 5.3 times the base rate - inside the Frostfall range (a fire dries
        // 3 to 10 times its base) - and is the value that lets that fire
        // beat the rain under a Forrada tent while a small fire in the open
        // does not (Docs/FASE-10-UMIDADE-ANEXO.md, S4a and S4b). Was 0.05.
        float secar_por_calor = 0.10f;
        // D160 (M1): the wind on the clothing's surface speeds the drying:
        // f_vento = 1 + secar_vento * windSpeed (0..1). 2 gives 2.4 at the
        // strongest vanilla blizzard (0.698) - convective transfer grows with
        // the wind (study, rules 2-3), kept linear and modest. Interior and
        // inside a shelter: no wind.
        float secar_vento = 2.0f;
        // D160 (M1): a clear day out in the open dries 1 + secar_sol faster.
        // 0.35 is the 1.35 the code carried; Frostfall's sun is 15/10.5 = 1.43.
        float secar_sol = 0.35f;
        // D160 (M1): what the air itself allows, besides its temperature.
        // Indoors the air barely moves (0.55, the code's old "A"). In the
        // rain the air is saturated: 0, the code's old "rain without fire".
        // In falling snow 0.15, the old "snow without fire". The fire's own
        // drying is not touched by these.
        float secar_interior = 0.55f;
        float secar_chuva_ar = 0.0f;
        float secar_neve_ar = 0.15f;
        // D160 (M4): snow wets by the air temperature of the place (the
        // climate's base, with the night, before the weather terms):
        // molhar_neve at or above neve_umida_acima, molhar_neve *
        // neve_seca_fator at or below neve_seca_abaixo, linear between.
        // Scale conversion (study rule 5: wet snow -7 to +4 C; this scale
        // runs about 1.2 points per degree, Whiterun clear near +1, Dawnstar
        // clear near -23): -5 is the wet line, -25 the dry one.
        float neve_umida_acima = -5.0f;
        float neve_seca_abaixo = -25.0f;
        float neve_seca_fator = 0.02f;
        // D157: no frio a secagem anda devagar, salvo perto de calor. De
        // secar_frio_inicio para baixo cai em linha ate secar_frio_minimo em
        // secar_frio_pleno. Dawnstar em tempo firme (~-23): fator ~0.22, a
        // metade da umidade em ~9 min reais em vez de ~2; de noite (~-43) 0.15.
        float secar_frio_inicio = 0.0f;
        float secar_frio_pleno = -25.0f;
        float secar_frio_minimo = 0.15f;
        // D160: the named levels of the clothing's water - damp from
        // nivel_umido, wet from nivel_molhado, soaked from nivel_encharcado;
        // dry is 0. Frostfall's documented ranges (damp above 0, wet from
        // 200, drenched from 550, of 750) give 0.27 and 0.73; damp starts at
        // 0.05 rather than above 0 so a few flakes do not speak. The player
        // is told when the level worsens and when the clothing is dry again;
        // going down a level waits nivel_histerese under its line, so a
        // balance hovering on a line does not repeat the message (0.03 is
        // half a tick of rain without sealing, 0.020 x 3 s).
        float nivel_umido = 0.05f;
        float nivel_molhado = 0.27f;
        float nivel_encharcado = 0.73f;
        float nivel_histerese = 0.03f;

        // --- Atividade (termo unico do nucleo) ---
        float atividade_andar = 0.0f;
        float atividade_correr = 5.0f;
        float atividade_disparar = 12.0f;
        float atividade_combate = 8.0f;
        float atividade_nadar = 2.0f;

        // --- Fontes de calor: saida na distancia zero, por faixa ---
        // Smelter/Forja: calor alto (forja funde metal, mais que lenha) -> Large 60
        float calor_grande = 60.0f;
        float calor_medio = 40.0f;
        float calor_pequeno = 25.0f;
        float calor_outro = 15.0f;  // vapor dwemer, fendas - a faixa "outro" da semente
        float raio_busca_metros = 15.0f;

        // --- Abrigo (Fase 3a) - o grau e um PISO (D030) ---
        // ambiente_abrigado = max(ambiente, piso / severidade), vento 0 dentro.
        // Pelado e seco o alvo e o piso mais o bonus racial (-2 a +3), e cada
        // piso fica no MEIO de uma faixa do StageTable: basica -80 Hipotermia
        // (-90, -70], avancada -60 Congelando (-70, -50], especial -37 ComFrio
        // (-50, -25] - fora da faixa de conforto, de proposito: o fogo fecha
        // a conta. Com o material (+-2) e a raca, a folga minima e 5.
        // O raio sai do ObjectBounds da arte vanilla de cada grau (houseCARL
        // -dev, Skyrim.esm, 2026-09-24), meia-largura media em metros:
        // NorTentSmall 135 u = 1.9 m; ImperialTentSmall 164 x 109 u = 2.3 x
        // 1.6 m; ImperialTentLarge 205 x 290 u = 2.9 x 4.1 m.
        ShelterGradeValues abrigo_basica{ -80.0f, 2.0f };
        ShelterGradeValues abrigo_avancada{ -60.0f, 2.0f };
        ShelterGradeValues abrigo_especial{ -37.0f, 3.5f };

        // --- Abrigo: o material (D031) ---
        // Encerada: escorre a chuva, isola pior, seca mais rapido. Forrada:
        // isola melhor, a chuva passa, seca mais devagar. NEVE nenhuma das
        // duas deixa entrar - "nao protege da chuva" e literal (D034). O
        // deslocamento de +-2 cabe dentro da faixa de todo grau com a raca
        // somada. A secagem soma a da roupa: 0.004/s e a de quem esta pelado
        // ao ar livre, entao a Encerada dobra a de um pelado e a Forrada da
        // metade disso. Encharcado (1.0), a basica volta a segurar em ~90 s
        // reais nas duas: a Encerada a 0.008/s ate w = 0.279 (piso -82), a
        // Forrada a 0.006/s ate 0.440 (piso -78) - (90/|piso| - 1) / 0.35.
        //
        // O sol so na Forrada, que isola melhor e retem (D041); a Encerada
        // nao retem nada.
        ShelterMaterialValues material_encerada{ -2.0f, 1.0f, 0.004f, 0.0f };
        ShelterMaterialValues material_forrada{ 2.0f, 0.0f, 0.002f, 1.0f };

        // --- Abrigo: o sol, POR NIVEL (D046, substitui a escala da D041) ---
        // Na escala do LUGAR, somado ao piso depois da divisao pela
        // severidade: no alvo vale sol * severidade. A regra e que
        // so o Realista superaquece dentro da tenda, e a D041 chegava a ela
        // pela severidade com 17 - margem de 0.8 no Realista (Redguard 50.8)
        // e 1.0 no Intermediario (Nord 49), apertada demais para uma regra.
        // Com o sol escolhido pelo nivel, Basico e Intermediario nao tem sol
        // nenhum, e a margem se abre dos dois lados. Com a pele de referencia
        // (64) na especial Forrada, ao meio dia do pior frio (lugar -46.14):
        //   Realista: -35 + 20 * 1.4 + 64 = 57, racas 55 (Redguard) a 60
        //   (Nord) - `Superaquecido`, 5 acima da borda de 50 e 10 abaixo da
        //   `Exaustao` (70).
        //   Intermediario: -35 + 64 = 29, racas 27 a 32 - `Quente`, 18
        //   abaixo de 50.
        //   Basico: o lugar vence o piso (-46.14 > -35 / 0.6), -46.14 * 0.6
        //   + 64 = 36.3, racas 34.3 a 39.3 - `Quente`, 10.7 abaixo de 50.
        float sol_basico = 0.0f;
        float sol_intermediario = 0.0f;
        float sol_realista = 20.0f;

        // --- Acampamento: a varredura do grupo ao montar (Q21) ---
        // Seguidor recrutado alem disto nao doa material. 25 m cobre quem
        // anda atras do jogador e fica bem abaixo de uma celula exterior
        // (4096 u = 58.5 m); quem ficou na cidade esta muito alem.
        float grupo_raio_metros = 25.0f;

        // --- Acampamento: montar e levantar (Etapa B, D039) ---
        // Lenha que a fogueira consome do grupo. 2 toras de 5 = 10 de peso:
        // pesa o bastante para ser escolha, e cabe no bolso de quem planeja.
        float fogueira_lenha = 2.0f;
        // Levantar recolhe o que e nosso neste raio, e montar recusa se ja ha
        // tenda nossa nele. 15 m cobre o acampamento maior (tenda especial
        // 3.5 m + estacao a 5 m do centro, tres fileiras atras) com folga, e
        // fica longe o bastante para dois acampamentos vizinhos nao se
        // confundirem - quem monta de novo ali monta sobre o proprio.
        float acampamento_raio_metros = 15.0f;
        // Onde as pecas vao, alem do raio da tenda: a fogueira a frente, as
        // estacoes aos lados, em fileiras para tras. Sem tenda, tudo a 1.5 m.
        float acampamento_fogueira_folga_metros = 1.0f;
        float acampamento_estacao_folga_metros = 1.5f;
        float acampamento_estacao_passo_metros = 1.5f;
        float acampamento_sem_tenda_metros = 1.5f;

        // --- Acampamento: o blueprint (Fase 10G, D154) ---
        // O poder de montar mostra o acampamento inteiro como silhueta a
        // frente do jogador, que acompanha, e so monta quando ele confirma.
        // Desligado, o poder monta na hora, como antes da 10G.
        bool blueprint_ligado = true;
        // A silhueta fica a frente do jogador: o raio da tenda (ou a
        // distancia sem tenda) mais isto. 2 m deixa o jogador fora da tenda
        // e o acampamento inteiro no campo de visao.
        float blueprint_distancia_metros = 2.0f;
        // Um ponto alem disto do jogador e recusado. So o harness chega la -
        // a silhueta do jogador fica sempre a distancia acima.
        float blueprint_distancia_maxima_metros = 20.0f;
        // A pegada de cada peca, em raio: a da tenda e o raio do grau
        // ([Abrigo] f*RaioMetros); fogueira e estacao, estes. 0.6 m e o meio
        // da fogueira vanilla (ObjectBounds ~80 u); 0.8 m, o de uma bancada.
        float blueprint_pegada_fogueira_metros = 0.6f;
        float blueprint_pegada_estacao_metros = 0.8f;
        // Recusa se um canto da pegada fica mais inclinado que isto em
        // relacao ao centro. 20 graus: a tenda vanilla posta no CK raramente
        // passa de um declive desses sem afundar um lado.
        float blueprint_inclinacao_maxima_graus = 20.0f;
        // Recusa se algo (pedra, tronco, parede) fica mais que isto acima do
        // chao dentro da pegada. 0.4 m deixa passar raiz e pedrisco.
        float blueprint_obstaculo_metros = 0.4f;
        // Quanto a silhueta gira por segundo com a tecla segurada.
        float blueprint_giro_graus_por_segundo = 90.0f;
        // Teclas, em codigo DirectInput (0 = sem tecla). E = 18 confirma;
        // V = 47 e B = 48 giram; Backspace = 14 cancela. Sacar arma, abrir
        // menu ou entrar em combate tambem cancelam.
        int blueprint_tecla_confirmar = 18;
        int blueprint_tecla_girar_esquerda = 47;
        int blueprint_tecla_girar_direita = 48;
        int blueprint_tecla_cancelar = 14;

        // --- Conforto e descanso ---
        // A fogueira vanilla soma isto ao conforto quando ha tenda nossa no
        // raio do acampamento. 3 = o mesmo que a panela: e o que se cozinha
        // nela, e fogo aceso e o marco de acampar.
        float conforto_fogueira = 3.0f;
        // Segundos DE JOGO de descanso por ponto de conforto. O descanso e
        // conforto * isto, um produto e mais nada (sem curva - Q20 pede que
        // o jogador estime de cabeca). 180 = 3 min de jogo por ponto: o
        // acampamento completo (tenda Especial Forrada 9 + as quatro
        // estacoes 8 + fogueira 3 = 20) da 1 hora de jogo; so a tenda
        // Basica Encerada (4) da 12 min.
        float segundos_por_ponto_de_conforto = 180.0f;
        // Quanto o descanso cresce por segundo passado no acampamento, em
        // segundos do efeito, LIQUIDO (ja descontado o relogio do efeito).
        // 1 = o acampamento completo enche em cerca de 3 min reais, na
        // escala de tempo padrao (20).
        float descanso_ganho_por_segundo = 1.0f;

        // --- Magias (Fase 5) ---
        // Skin (Alteration): degrees added to the environment while active,
        // but never past the environment's deficit - it protects from the
        // cold and cannot warm anyone above neutral (Magic.h).
        MagicTierValues magia_pele{ 10.0f, 20.0f, 30.0f };
        // Cooling wind (Alteration): the same with the sign flipped - it
        // removes at most the environment's surplus and never chills.
        MagicTierValues magia_vento{ 10.0f, 20.0f, 30.0f };
        // Soothe-like relief (Illusion): degrees the BODY is lifted toward
        // zero at once, from the cold side, never past zero.
        MagicTierValues magia_alivio{ 15.0f, 25.0f, 35.0f };
        // The rebound of that relief: exposure debt added per degree the
        // body was actually lifted.
        float magia_alivio_rebote = 1.0f;
        // Cold drink (Alteration): degrees the body drops at once, from the
        // warm side, never past zero. Relieves the symptom, not the cause.
        float magia_bebida = 20.0f;
        // Conjured shelters, in GAME hours. The greater one never lasts less
        // than a night (kGreaterShelterMinimumHours, Magic.h).
        float magia_abrigo_menor_horas = 2.0f;
        float magia_abrigo_maior_horas = 8.0f;
        // Comfort of the greater conjured camp - it rests like a camp (D101).
        // 8 = the tent it looks like, the Especial Encerada; its vanilla
        // campfire adds conforto_fogueira on top, as in any camp. A whole
        // built camp gives 20. THIS NUMBER IS THE TENSION, not a detail: at
        // 20 a mage skips the camping system - weight, inventory, materials -
        // entirely, and it is calibrated in game.
        float magia_conforto_maior = 8.0f;

        // --- Agua (geografia, nao flat) ---
        // Frostfall paridade: Ilinalta ~0 nao congela, norte congela em segundos.
        // agua = agua_base + region_share * agua_amplitude_neve + SeaColdFloor(worldY),
        // aplicada so quando nadando, como piso frio ao ambiente (D015/CellClimate).
        // 0.05 Ilinalta -> -11.5 ; 0.60 Dawnstar -> -50 -15(geo) ; 0.99 Winterhold -> -77 -25(geo)
        // Y norte adiciona ate -25 em Winterhold mesmo se region_share mentir (shipwreck).
        // com wetness 0.55 o alvo vira -18 / -100 / -130 -> norte Morte <60s
        float agua_base = -12.0f;
        float agua_amplitude_neve = -70.0f; // 0.99 -> -77.3

        // --- Tique ---
        float tique_segundos = 3.0f;
        float tique_delta_maximo = 30.0f; // engasgo maior que isto conta como isto

        // --- CSF - perks (Fase 8, D136/D137) ---
        // Bonus por perk (1 rank na v1), lido do Runtime pelo perk id. Cada
        // campo cai no axis que o G4 permite: isolamento/vedacao em
        // ThermalInput, nunca volume (G4/Q33). Valores sao parametro, nao
        // decisao - expostos em [CSF] no .ini. Modulo nasce desligado [CSF]
        // bLigado=0 (D113/D138) - perk so morde se ligado.
        float perk_survival_tenacity = 6.0f; // +isolamento (Survival Tenacidade)
        float perk_survival_sealing = 0.08f; // +vedacao (Survival Costura Vedada)
        float perk_survival_warm_sip = 8.0f; // +hot_drink_bonus (Survival Gole Aquecido)
        float perk_camping_hearth = 4.0f;    // +isolamento (Camping Fogueira Duradoura)
        float perk_camping_rest = 0.06f;     // +vedacao (Camping Descanso Revigorante)
        float perk_camping_conjure = 12.0f;  // +magic_bonus (Camping Abrigo Conjurado)

        // O interruptor do modulo CSF, depois dos floats para nao quebrar
        // o layout trivial do header (o teste de .ini compara MapperParams por
        // memcmp). Valor fora do bloco de floats, la embaixo, preserva a
        // comparacao existente.
        bool csf_ligado = false; // [CSF] bLigado

        // --- So de depuracao nesta fase (decisao D021) ---
        // O nivel que o encanamento entrega ao nucleo: 0 Basico, 1
        // Intermediario, 2 Realista. O seletor do jogador e de fase futura;
        // ate la so o harness o troca, por [Debug] iNivel, para rodar a
        // escada de T011 sem recompilar.
        int nivel = 1;
        bool operator==(const MapperParams&) const = default;
    };

    // 1 unidade do jogo = 1.428 cm (UESP, "Units"): 70 unidades por metro.
    // A distancia do nucleo e em METROS - decisao D016. (A D011
    // dizia "a 10 de distancia cai a metade"; a queda quadratica da D026
    // deixa ~1/6 a 10 m.)
    constexpr float kUnitsPerMeter = 70.0f;
}
