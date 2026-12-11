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

#include <string>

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
        // Fase 12 C (D250): how far ahead of the center, through the
        // entrance, the canvas ends - where the campfire goes (plus the fire
        // gap). The radius is the reach of the shelter, the widest side; the
        // fire sits at the front, which is shorter. 0 = the radius.
        float frente_metros = 0.0f;
        // Fase 12 D (D272): how far to the side of the center the stations
        // outside stand - the canvas edge, measured on the mesh
        // (Dev/Sondas/fase12-d/medir_kits.py). The station gap goes on top.
        // 0 = the radius.
        float lado_metros = 0.0f;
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
        // Fase 12 C (D245): how much of the place's wind the canvas keeps
        // out [0,1]. 1 is the tent of before: no wind inside.
        float veda_vento = 1.0f;
        // D335: wet clothing warms inside (the wet-cold hold of D156 does not
        // apply under this canvas). Lined only: the fur lining is the warm one.
        bool solta_molhado = false;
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
        float interior_mina_quente = 76.0f; // somente as minas selecionadas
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
        float calor_regiao_vulcanica = 34.0f;
        float calor_termas = 30.0f;
        float escala_calor_regional = 1.0f;
        float agua_vulcanica = 35.0f;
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
        // D337: the water's share of the wetness reaches the body whole where
        // the place (before the shelter) is colder: none of it at
        // agua_inteira_inicio, all of it at agua_inteira_plena. -15 is the mild
        // clear night D166 measured (it stays mild); -25 the round 10 coast
        // (-24.6 to -30) where a long swim left the fur its warmth.
        float agua_inteira_inicio = -15.0f;
        float agua_inteira_plena = -25.0f;
        // D192: the snow on the ground, in place of the latitude coast of
        // D160/D186. Outside, the place is pulled toward neve_chao_teto in
        // proportion to how much of the ground around the actor is snow or
        // ice: nothing at or under neve_chao_inicio, all of it at or over
        // neve_chao_cheio; a place already colder keeps its own value. It
        // runs BEFORE the shelter (D160), so the tent's floor and sun hold.
        // -39 is the D186 value (open Winterhold reaches the cold stage
        // standing still, T164); 0.10 and 0.70 come from the terrain
        // measured at the D192 points (the mild cities read up to 0.13, open
        // Winterhold 0.83 to 0.94; 0.70 leaves room for the game's samples,
        // each of them snow or not).
        float neve_chao_teto = -39.0f;
        float neve_chao_inicio = 0.10f;
        float neve_chao_cheio = 0.70f;
        // D194: the cold sea. The shore of the northern sea is cold with no
        // snow on the ground; the place is pulled toward mar_gelado_teto by
        // the larger of two weights: the open sea around the actor (a line
        // from mar_aberto_inicio to mar_aberto_cheio of the samples) and the
        // ice placed near it (a line from none to gelo_flutuante_cheio
        // pieces within gelo_flutuante_raio_metros). The colder of this and
        // the snowy ground wins; a place already colder keeps its own value.
        // -30 puts the cold shore under Ysgramor's Tomb (-26.6 in the D192
        // bench) and over snowy Winterhold (-39); 0.20 leaves a river mouth
        // (Windhelm, Ysgramor: 0.12) alone and 0.70 is under the measured
        // shore (Icewater Jetty and the Eastmarch coast: 0.82); 24 pieces in
        // 58.5 m (4096 units, one cell) put Morthal's frozen marsh (12) half
        // way. Measured in DECISIONS D194.
        float mar_gelado_teto = -30.0f;
        float mar_aberto_inicio = 0.20f;
        float mar_aberto_cheio = 0.70f;
        float gelo_flutuante_cheio = 24.0f;
        float gelo_flutuante_raio_metros = 58.5f;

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
        // D264: while anything wets the clothing - rain or snow that gets
        // through, or standing water - nothing dries it: heat warms, it does
        // not dry. Drying starts when the wetting is zero. [Umidade]
        // bMolhandoNaoSeca; off, a big fire beats the rain again (D160).
        bool molhando_nao_seca = true;
        // D288 (Fase 16): fire damage received dries the clothing (the
        // Frostfall mechanism, our amount): a fire hit takes fogo_seca of the
        // wetness, never below fogo_seca_piso, at most once per fogo_seca_trava
        // real seconds, and never in the water. 0 = off.
        float fogo_seca = 0.35f;
        float fogo_seca_piso = 0.0f;
        float fogo_seca_trava = 4.0f;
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
        // D342: falling snow wets only up to this wetness, under the soaked
        // line (nivel_encharcado 0.73): only water and rain soak. 0.60 is the
        // top of wet with room under that line; there the D336 loss is 0.46,
        // so fur in the round 8 blizzard keeps half its insulation.
        float teto_neve_molhado = 0.60f;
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

        // D184: standing water wets by its depth on the body, in meters
        // (70 units = 1 m; a Nord is about 1.83 m). Four bands - feet, legs,
        // torso, head - each from its depth up; in a band the clothing rises
        // at that band's rate (wetness per second) up to that band's ceiling,
        // and does not dry below the ceiling while the water is there.
        // Swimming still soaks at once. Starting values: ankle-deep (0.05 m)
        // reaches damp, knee-deep (0.25 m) wet, waist-deep (0.90 m) soaked,
        // the head (1.55 m) all of it; the rates take 20 to 40 s to the
        // ceiling - slower than the 0.020 rain under nothing.
        float agua_pes_fundo = 0.05f;
        float agua_pernas_fundo = 0.25f;
        float agua_tronco_fundo = 0.90f;
        float agua_cabeca_fundo = 1.55f;
        float agua_pes_teto = 0.10f;
        float agua_pernas_teto = 0.35f;
        float agua_tronco_teto = 0.75f;
        float agua_cabeca_teto = 1.0f;
        float agua_pes_taxa = 0.005f;
        float agua_pernas_taxa = 0.010f;
        float agua_tronco_taxa = 0.020f;
        float agua_cabeca_taxa = 0.050f;

        // --- Atividade (termo unico do nucleo) ---
        float atividade_andar = 0.0f;
        float atividade_correr = 5.0f;
        float atividade_disparar = 12.0f;
        float atividade_combate = 8.0f;
        float atividade_nadar = 2.0f;

        // --- Fontes de calor: saida na distancia zero, por faixa ---
        // Smelter/Forja: calor alto (forja funde metal, mais que lenha) -> Large 60
        float calor_grande = 60.0f;
        float calor_lava = 54.0f;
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
        //
        // Fase 12 C (D244): the art is now the Nordic tents. Improvisada is
        // the small one (NorTentSmall, the old Basica art: same 2.0 m) and
        // the floor of the Basica - what sets it below is its material. The
        // other three are the large Nordic tent at 1.0 / 1.3 / 1.5; the
        // radius is the half length of the canvas, measured from inside the
        // mesh (Dev/Sondas/tendas-c: covered x -228..228, y -160..140 units at
        // 1.0): 228 u = 3.25 m, x1.3 = 4.25 m, x1.5 = 4.9 m.
        // Front (D250): the measured canvas of the Nordic tent ends 176 units
        // = 2.5 m ahead of its center at scale 1.0, x1.3 and x1.5 for the
        // other two. The single-use tent front is not measured: its radius.
        // Radius = front + 0.75 m: it covers the side walls (2.9 m x scale:
        // 2.9 / 3.8 / 4.35) and stays short of the fire, at front + 1 m, so
        // standing at the fire is not standing in the tent.
        ShelterGradeValues abrigo_improvisada{ -80.0f, 2.0f, 2.0f, 1.95f };
        ShelterGradeValues abrigo_basica{ -80.0f, 3.25f, 2.5f, 4.2f };
        ShelterGradeValues abrigo_avancada{ -60.0f, 4.0f, 3.25f, 5.5f };
        ShelterGradeValues abrigo_especial{ -37.0f, 4.5f, 3.75f, 6.3f };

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
        //
        // Fase 12 C (D245): the wind is a second axis of the canvas. The two
        // materials of the six tents keep all of it out - D030 stands: naked
        // and dry the body settles at the floor, the same on every level. A
        // leak there costs the body about 52 points per unit of leaked wind
        // in the worst vanilla blizzard (measured by the suite: 15% of it
        // cost the hide 7.85, putting it below the waxed canvas, and the
        // number changed with the level). The plain canvas of the single-use
        // tent lets 7% in: it sits below both, and never drops a naked body
        // into Morte (<= -90) - Fase12C_SingleUse_NeverKills. Simples: floor
        // -3, no rain kept out, the hide's drying, no sun held.
        ShelterMaterialValues material_encerada{ -2.0f, 1.0f, 0.004f, 0.0f, 1.0f };
        ShelterMaterialValues material_forrada{ 2.0f, 0.0f, 0.002f, 1.0f, 1.0f, true };
        ShelterMaterialValues material_simples{ -3.0f, 0.0f, 0.002f, 0.0f, 0.93f };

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
        // D223: e mais esta, para ACENDER - a fogueira monta e acende sozinha
        // por fogueira_lenha + fogueira_lenha_acender (2 + 4 = 6, rodada 5).
        // fogueira_lenha 0 continua desligando a fogueira.
        float fogueira_lenha_acender = 4.0f;
        // Fase 12 A (D239): a fogueira acesa queima isto de horas de jogo e
        // apaga sozinha (8 h, pelo documento da fase); apagada e esquecida,
        // some depois disto de dias de jogo (3). 0 = nunca, nos dois.
        float fogueira_queima_horas = 8.0f;
        float fogueira_some_dias = 3.0f;
        // D241: o kit de cozinha assenta sobre uma fogueira nossa a ate isto
        // do jogador. 3 m: o jogador ao lado da fogueira, nao no acampamento
        // inteiro (o raio do acampamento e 15).
        float fogueira_panela_raio_metros = 3.0f;
        // Conserto rodada 10 A (D328): one of our fires (lit or not) within
        // this of the player stands for the camp fire - a whole camp builds
        // no second one. 10 m: the far side of the largest camp (tent 3.5 m,
        // the fire ahead of it) seen from where one stands to pitch it.
        float fogueira_existente_metros = 10.0f;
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
        // Fase 12 D (D273): putting out or taking apart our fire gives back
        // the cooking pot set on it within this of it (the pot stands on the
        // fire's own point, so 1 m is the fire and nothing else).
        float fogueira_panela_recolher_metros = 1.0f;
        // Conserto rodada 9 A (D301): the cooking pot stands this far from the
        // fire center, on the side away from the tent, facing it. The
        // furniture marker is where the cook stands; at the center the cook
        // stood in the fire. 1.7 m: the stones of the campfire mesh reach 107
        // units (1.53 m, measured on Campfire01LandOff.nif), plus half a body.
        float fogueira_panela_recuo_metros = 1.7f;
        // D271: a lit lantern inside each permanent tent, always on; the
        // light this high over the floor (the candle of the vanilla lantern
        // sits at about 0.4 m).
        bool luz_na_tenda = true;
        // Fase 12 E (D278): the tents' art - 0 the Nordic tents of before,
        // 1 the Longwinter tents (their own size and layout). Fase 12 F
        // (D352): default 1, the Codex consolidated meshes.
        int modelo_tenda = 1;
        float luz_altura_metros = 0.4f;

        // --- Acampamento: o blueprint (Fase 10G, D154) ---
        // O poder de montar mostra o acampamento inteiro como silhueta a
        // frente do jogador, que acompanha, e so monta quando ele confirma.
        // Desligado, o poder monta na hora, como antes da 10G.
        bool blueprint_ligado = true;
        // A silhueta fica a frente do jogador: o raio da tenda (ou a
        // distancia sem tenda) mais isto. 2 m deixa o jogador fora da tenda
        // e o acampamento inteiro no campo de visao.
        float blueprint_distancia_metros = 2.0f;
        // Conserto rodada 10 A (D331): a conjured shelter goes up ahead of the
        // caster, its edge this far away (the tent radius plus this). 1 m is
        // a step: the caster stands at the door, never inside the canvas.
        float magia_conjurado_distancia_metros = 1.0f;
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
        // Conserto rodada 9 A (D305): the ground under the tent door against
        // the ground under its center. Past this (either way) the camp is
        // refused; within it, a door uphill lifts the tent to the door ground,
        // so the entrance is not buried (rodada 9: it sank and the player
        // could not get in). 0.3 m: about the height of a step.
        float blueprint_porta_desnivel_metros = 0.3f;
        // Quanto a silhueta gira por segundo com a tecla segurada.
        float blueprint_giro_graus_por_segundo = 90.0f;
        // Teclas, em codigo DirectInput (0 = sem tecla). E = 18 confirma;
        // V = 47 e B = 48 giram; Backspace = 14 cancela. Sacar arma, abrir
        // menu ou entrar em combate tambem cancelam.
        int blueprint_tecla_confirmar = 18;
        int blueprint_tecla_girar_esquerda = 47;
        int blueprint_tecla_girar_direita = 48;
        int blueprint_tecla_cancelar = 14;
        // Fase 12 B: the camp wheel - a key opens it (K = 37, free in the
        // vanilla controls); its radius in pixels on a 1080-pixel-high screen,
        // scaled to the real one. Off, the kits still work from the pack.
        bool roda_ligada = true;
        int roda_tecla = 37;
        float roda_raio_px = 230.0f;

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
        // D293 (Fase 16): 1440 = 24 game minutes per point, so a full camp
        // (20) rests like the vanilla Rested, 8 game hours (was 180, one hour,
        // 3 real minutes - the Camp Comfort the author saw run out in 1-2).
        float segundos_por_ponto_de_conforto = 1440.0f;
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
        // D265: real seconds after a relief that moved the body before the
        // next one does anything. A cast inside it lifts nothing and owes
        // nothing; the player is told. 0 = no recharge.
        float magia_alivio_recarga = 60.0f;
        // Cold drink (Alteration): degrees the body drops at once, from the
        // warm side, never past zero. Relieves the symptom, not the cause.
        float magia_bebida = 20.0f;
        // D286 (Fase 16): Rainward (Alteration, lasting) - the share of the
        // wetting it stops while active, rain, snow and standing water alike
        // (a swim still soaks at once). 0.75 = the rain that soaks bare
        // clothing in ~50 s takes ~200 s.
        float magia_protecao_agua = 0.75f;
        // D287 (Fase 16): Steam Dry (Alteration, instant) - all the water off
        // the clothing at once, and the body pays in degrees per full soak
        // (D114/D160: drying costs heat). 15 = half of fCustoSecarMaximo, the
        // most a steady drying takes from the target, paid once instead.
        float magia_secar_custo = 15.0f;
        // D289 (Fase 16): with the cooling wind active the body does not keep
        // rising on the warm side - next to a fire the wind takes what it must
        // to hold the body, never past the zero of the environment.
        bool magia_vento_segura = true;
        // D338: how much of the rise beside a fire the hold takes, by tier
        // (1 = all of it, the body stops; 0 = none). Round 10: the Novice
        // held the body still beside the fire (22.5 for a minute and more), so
        // the Apprentice and the Adept had nothing left to give. Novice lets
        // 60% of the rise through, Apprentice 30%, Adept holds as D289.
        MagicTierValues magia_vento_segura_fracao{ 0.40f, 0.70f, 1.0f };
        // D290 (Fase 16): the vanilla Resist Frost from potions and spells (the
        // temporary part only - race and enchantments stay out) warms like the
        // skin line: degrees per 100%, sharing the deficit cap of the skin. 40 =
        // a 50% potion gives 20, the Apprentice skin. The percent is capped at
        // magia_resist_frio_teto (85, the resistance cap of the game).
        float magia_resist_frio_graus = 40.0f;
        float magia_resist_frio_teto = 85.0f;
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
        float perk_rainwise = 0.15f;
        float perk_trail_cook = 0.25f;
        float perk_dry_gear = 0.25f;
        float perk_seasoned_rest = 0.20f;

        // O interruptor do modulo CSF, depois dos floats para nao quebrar
        // o layout trivial do header (o teste de .ini compara MapperParams por
        // memcmp). Valor fora do bloco de floats, la embaixo, preserva a
        // comparacao existente.
        bool csf_ligado = true; // [CSF] bLigado (D298: on; the FOMOD option installs the plugin)

        // --- Fase 17 (D294-D297): the skills rise by playing, [CSF] ---
        // The level runs from the start to the top like a vanilla skill on
        // the CSF menu; a perk point every iNiveisPorPonto levels (25, 50,
        // 75), never more than the perks left to buy (D296).
        int pericia_nivel_inicial = 15;    // iNivelInicial
        int pericia_nivel_maximo = 100;    // iNivelMaximo
        int pericia_niveis_por_ponto = 25; // iNiveisPorPonto
        // Experience per level: fXpPorNivel + fXpPorNivelPasso * (level - start).
        float pericia_xp_por_nivel = 1.0f; // fXpPorNivel
        float pericia_xp_passo = 0.0f;     // fXpPorNivelPasso
        // Survival (D294): per REAL minute of cold outdoors, no shelter, no
        // fire, in Com frio or colder; at most this much per game day (D295).
        float pericia_xp_frio_minuto = 0.5f;  // fXpFrioPorMinuto
        float pericia_xp_frio_teto_dia = 10.0f; // fXpFrioTetoDia
        // Camping (D294): a camp pitched, a fire lit, a night in our tent;
        // each with its lock (D295) in GAME hours, the sleep once per day.
        float pericia_xp_montar = 3.0f;           // fXpMontar
        float pericia_trava_montar_horas = 12.0f; // fTravaMontarHoras
        float pericia_xp_fogueira = 3.0f;         // fXpFogueira
        float pericia_trava_fogueira_horas = 6.0f; // fTravaFogueiraHoras
        float pericia_xp_dormir = 3.0f;           // fXpDormir
        bool pericia_aviso_nivel = true;          // bAvisoNivel: the CSF level-up line

        // O nivel que o encanamento entrega ao nucleo: 0 Basico, 1
        // Intermediario, 2 Realista. O jogador o escolhe em [Geral]
        // iDificuldade (D171); o harness o forca por [Debug] iNivel (D021),
        // que vence quando o arquivo o tem.
        int nivel = 1;

        // --- Fase 15 (D280-D284): hot food and hot drink, [Comida] ---
        // The heat a hot food gives while its clock runs, in degrees of
        // hot_food_bonus: the weakest warming spell (fPeleNovato 10), D281.
        // It only fills the cold the body is missing (CapHotHeat, D280).
        float comida_calor = 10.0f;
        // How long it lasts, in GAME hours, and the most a clock holds after
        // eating again (D282: equal to the duration = renew, never stack).
        float comida_horas = 2.0f;
        float comida_teto_horas = 2.0f;
        // The hot drink: half the food, for half as long (D281). Gole
        // Aquecido adds perk_survival_warm_sip on top while it runs.
        float bebida_calor = 5.0f;
        float bebida_horas = 1.0f;
        float bebida_teto_horas = 1.0f;
        bool comida_ligado = true;      // [Comida] bLigado
        bool comida_cartao = true;     // [Comida] bCartaoCalor
        bool comida_no_basico = false;  // [Comida] bNoBasico: heat has no influence at Basic (D282)
        // What counts as hot, Plugin|FormID separated by commas (D281): the
        // vanilla soups and stews, and our brew.
        std::string comida_lista = "Skyrim.esm|0EBA01, Skyrim.esm|0F4314, Skyrim.esm|0F4315, Skyrim.esm|0F431B, Skyrim.esm|0F431C, Skyrim.esm|0F431D, Skyrim.esm|0F431E, Skyrim.esm|0F4320, Skyrim.esm|0EBA02, HearthFires.esm|00353D, HearthFires.esm|00353E, Dragonborn.esm|03CD5B";
        std::string bebida_lista = "Longwinter_Core.esp|000929";
        std::string alcool_lista;
        bool comida_impulso_ligado = true;
        float comida_impulso_quente = 4.0f;
        float comida_impulso_bebida = 3.0f;
        float comida_impulso_alcool = 2.0f;
        float comida_impulso_resfriar = 2.0f;
        float comida_impulso_teto = 64.0f;
        float comida_impulso_piso = 25.0f;
        std::string comida_refrescante_lista = "HearthFires.esm|003534, HearthFires.esm|00353B";
        bool operator==(const MapperParams&) const = default;
    };

    // 1 unidade do jogo = 1.428 cm (UESP, "Units"): 70 unidades por metro.
    // A distancia do nucleo e em METROS - decisao D016. (A D011
    // dizia "a 10 de distancia cai a metade"; a queda quadratica da D026
    // deixa ~1/6 a 10 m.)
    constexpr float kUnitsPerMeter = 70.0f;
}
