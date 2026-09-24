#pragma once

// MapperParams.h
// Longwinter - Mapper (Fase 2)
//
// Todo numero de balanceamento da camada de colheita. Valor de
// balanceamento e PARAMETRO, nao decisao (CLAUDE.md secao 3): cada um tem
// um padrao defensavel escrito ao lado, e o .ini sobrescreve qualquer um
// sem recompilar. A origem de cada padrao esta em Docs\DECISIONS.md D015,
// com as correcoes medidas em jogo da D023 (amplitude de neve) e da D024
// (interior habitado).
//
// Escala: T_corpo em [-100, 100], o ambiente sem piso. Ancorada na escada
// do autor (D015): um conjunto de pele completo e seco isola 90, e o pior
// lugar vanilla, para quem o veste, e -170. Equipado basta no Basico,
// precisa de fogo no Intermediario, e mata no Realista.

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
    };

    // Os dois numeros de um grau de abrigo (Fase 3a). O abrigo e termo do
    // LUGAR, nao do corpo: `fracao` contrai o ambiente em direcao a 0, e
    // `corte_vento` corta o vento antes de ele chegar a roupa. `raio_metros`
    // e o quanto o ator pode estar do centro da tenda e ainda estar dentro.
    struct ShelterValues
    {
        float fracao = 0.0f;
        float corte_vento = 0.0f;
        float raio_metros = 0.0f;
    };

    struct MapperParams
    {
        // --- Roupa: peso de cada zona do corpo (soma 1.0) ---
        float peso_corpo = 0.50f;
        float peso_cabeca = 0.15f;
        float peso_maos = 0.15f;
        float peso_pes = 0.20f;

        // --- Roupa: camada 2, pelo tipo que o registro declara ---
        MaterialValues classe_roupa{ 26.0f, 0.20f, 10.0f };
        MaterialValues classe_leve{ 51.0f, 0.40f, 30.0f };
        MaterialValues classe_pesada{ 36.0f, 0.45f, 75.0f };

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
        // Ela e ancorada na ESCADA que o autor decidiu (Docs\DECISIONS.md
        // D015): no pior lugar vanilla, com um conjunto de inverno completo e
        // seco (Hide nas quatro zonas: isolamento 90, vedacao 0.40),
        // T_lugar + Vento_efetivo = -170. Pior caso: regiao de neve (fracao
        // 0.990, MEDIDA em jogo na Fase 2 - D023), nevasca SkyrimStormSnow
        // (windSpeed 0.698, o maior dos masters base, medido), de noite:
        //   T_lugar = 10 - 86*0.99 - 43 - 20 = -138.1
        //   Vento_efetivo = -0.698*75 * (1 - 0.40) = -31.4    -> -169.6
        // Pelado, sem vedacao, o vento entra inteiro: -190.5.
        // A D015 calibrou com amplitude 100 e fracao 0.85 (produto 85); a
        // D023 troca a amplitude para recuperar o mesmo produto com a fracao
        // medida. Os dois numeros andam juntos.
        float exterior_ameno = 10.0f;          // regiao sem neve nenhuma na lista de tempos
        float exterior_amplitude_neve = 86.0f; // D023; fracao 1.0 -> 10 - 86 = -76
        float tempo_neve = -43.0f;
        float tempo_chuva = -8.0f;
        float tempo_agradavel = 3.0f;
        float noite = -20.0f;     // entre hora_noite_inicio e hora_noite_fim
        float hora_noite_inicio = 20.0f;
        float hora_noite_fim = 6.0f;
        float vento_max = 75.0f;  // windSpeed 1.0 -> Vento_bruto = -75; a nevasca vanilla da -52

        // --- Estado por celula (cautela da BACKLOG, temperatura de comodo):
        // quanto a temperatura corrente anda por segundo em direcao a
        // derivada. <= 0 = instantaneo, que e o comportamento de hoje ---
        float celula_relaxamento_por_segundo = 0.0f;

        // --- Umidade, por segundo real ---
        float molhar_chuva = 0.020f;    // encharca em ~50 s sem vedacao
        float molhar_neve = 0.005f;     // neve molha devagar
        float secar = 0.004f;           // seca em ~4 min sem vedacao nem calor
        float secar_vedacao_freio = 0.6f; // vedacao 1.0 seca 60% mais devagar
        float secar_por_calor = 0.05f;  // cada ponto de calor recebido acelera 5%

        // --- Atividade (termo unico do nucleo) ---
        float atividade_andar = 0.0f;
        float atividade_correr = 5.0f;
        float atividade_disparar = 12.0f;
        float atividade_combate = 8.0f;
        float atividade_nadar = 2.0f;

        // --- Fontes de calor: saida na distancia zero, por faixa ---
        float calor_grande = 60.0f;
        float calor_medio = 40.0f;
        float calor_pequeno = 25.0f;
        float calor_outro = 15.0f;  // vapor dwemer, fendas - a faixa "outro" da semente
        float raio_busca_metros = 15.0f;

        // --- Abrigo (Fase 3a) - os tres graus da instrucao da fase ---
        // Aritmetica contra a escada (D015/D023), Intermediario, conjunto de
        // inverno vestido, pior frio vanilla: sem abrigo -79.6, lona -50.0,
        // viagem -31.1, inverno -15.4. O fogo continua fechando a conta.
        // O raio sai do ObjectBounds da arte vanilla de cada grau (houseCARL
        // -dev, Skyrim.esm, 2026-09-24), meia-largura media em metros:
        // NorTentSmall 135 u = 1.9 m; ImperialTentSmall 164 x 109 u = 2.3 x
        // 1.6 m; ImperialTentLarge 205 x 290 u = 2.9 x 4.1 m.
        ShelterValues abrigo_lona{ 0.10f, 0.50f, 2.0f };
        ShelterValues abrigo_viagem{ 0.18f, 0.75f, 2.0f };
        ShelterValues abrigo_inverno{ 0.26f, 0.90f, 3.5f };

        // --- Acampamento: a varredura do grupo ao montar (Q21) ---
        // Seguidor recrutado alem disto nao doa material. 25 m cobre quem
        // anda atras do jogador e fica bem abaixo de uma celula exterior
        // (4096 u = 58.5 m); quem ficou na cidade esta muito alem.
        float grupo_raio_metros = 25.0f;

        // --- Tique ---
        float tique_segundos = 3.0f;
        float tique_delta_maximo = 30.0f; // engasgo maior que isto conta como isto

        // --- So de depuracao nesta fase (Docs\DECISIONS.md D021) ---
        // O nivel que o encanamento entrega ao nucleo: 0 Basico, 1
        // Intermediario, 2 Realista. O seletor do jogador e de fase futura;
        // ate la so o harness o troca, por [Debug] iNivel, para rodar a
        // escada de T011 sem recompilar.
        int nivel = 1;
    };

    // 1 unidade do jogo = 1.428 cm (UESP, "Units"): 70 unidades por metro.
    // A distancia do nucleo e em METROS - Docs\DECISIONS.md D016. (A D011
    // dizia "a 10 de distancia cai a metade"; a queda quadratica da D026
    // deixa ~1/6 a 10 m.)
    constexpr float kUnitsPerMeter = 70.0f;
}
