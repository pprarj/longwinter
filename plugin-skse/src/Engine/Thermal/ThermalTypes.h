#pragma once

// ThermalTypes.h
// Longwinter - Engine/Thermal (nucleo puro, zero dependencia de engine)
//
// Enumeracoes e structs de dado simples compartilhados entre entrada, saida
// e o modelo. Nenhum tipo aqui aponta para nada do jogo (CLAUDE.md secao 3).

#include <vector>

namespace Longwinter::Engine::Thermal
{
    // Q34 - os tres niveis de dificuldade, como multiplicadores.
    enum class Difficulty
    {
        Basico,
        Intermediario,
        Realista
    };

    // Q40 - as tres formas que pausam a progressao da hipotermia sem curar.
    // "Vampiro" comum e "Vampire Lord" sao formas distintas (M7/D006): o
    // levantamento cita "vampiro" generico, mas a deteccao (M7) usa Actor::
    // HasKeyword(kKeywordVampire) para o estagio comum e Actor::GetRace()
    // para Vampire Lord - duas fontes diferentes, entao o tipo distingue.
    enum class ActorForm
    {
        None,
        Lobisomem,
        VampiroComum,
        VampireLord
    };

    // Q36 - a tabela racial fica fora do ResistFrost vanilla. So as dez
    // racas jogaveis: NPC generico usa None (sem bonus).
    enum class PlayableRace
    {
        None,
        Nord,
        Imperial,
        Breton,
        Redguard,
        Altmer,
        Bosmer,
        Dunmer,
        Orc,
        Khajiit,
        Argonian
    };

    // Q24/Q38 - uma fonte de calor proxima, como dado simples (sem
    // ponteiro para o objeto do jogo). Fase 2 preenche a lista a cada
    // tique, a partir de qualquer coisa que ela considere "fonte de
    // calor" (fogueira, forja, chao aquecido temporario de Q38).
    struct ThermalHeatSource
    {
        float output = 0.0f;   // magnitude na distancia zero, escala abstrata
        float distance = 0.0f; // distancia ao ator, unidade que a Fase 2 define
        float rain_cooling_protection = 0.0f; // fraction at close range
        bool radiant_in_rain = false; // large fire
    };

    using ThermalHeatSources = std::vector<ThermalHeatSource>;

    // Os dez estagios (Q23/Q27), do frio mais extremo ao calor mais
    // extremo. A ordem do enum e a ordem da escala - util para comparar
    // "esfriou/esquentou" por (int)novo - (int)velho.
    enum class Stage
    {
        Morte,
        Hipotermia,
        Congelando,
        ComFrio,
        Fresco,
        Morno,
        Quente,
        Superaquecido,
        Exaustao,
        Desmaio
    };

    // Q28 - "o nucleo devolve o estagio e se ele MUDOU, com a direcao."
    enum class StageDirection
    {
        Nenhuma,
        Esfriando,
        Aquecendo
    };

    // Q31/Q33 - penalidade de volume, decomposta em tres eixos. Nunca em
    // pericia (Q33 e explicito nisso).
    struct VolumePenalty
    {
        float movimento = 0.0f;
        float velocidade_ataque_corpo_a_corpo = 0.0f;
        float tempo_de_puxar_arco = 0.0f;
    };

    // O que o calor faz, por nivel. Sao TRES regimes - Basico ignora,
    // Intermediario desmaia, Realista mata -, e um bool so expressava dois. A ordem do enum e a
    // ordem da severidade: o invariante "Realista nunca mais brando que o
    // Basico" se confere por (int).
    enum class HeatRegime
    {
        Ignorado,  // Basico: o calor nao tem consequencia nenhuma
        SoDesmaio, // Intermediario: desmaia, nunca mata
        Letal      // Realista: mata
    };

    // D134 - o que o frio faz, por nivel. Espelho do HeatRegime para o lado
    // frio: Basico nunca mata por frio (Morte nao e letal), Realista mata.
    // Intermediario segue o Basico aqui - a morte por frio e a mais cara das
    // letalidades e fica so no ultimo nivel.
    enum class ColdRegime
    {
        Ignorado, // Morte nao e letal neste nivel
        Letal     // Morte e letal
    };

    // Q34 - o conjunto de multiplicadores de um nivel de dificuldade.
    // `dano` e `calor` nao sao usados pelo Tick() (o nucleo nao aplica dano
    // nem mata ninguem); quem os consome e a camada de aplicacao (Apply/),
    // pela MESMA tabela - "como conjunto de multiplicadores" e o proprio
    // texto da Fase 1.
    struct DifficultyMultipliers
    {
        float severidade_ambiente = 1.0f;
        float inercia = 1.0f;
        float dano = 1.0f;
        HeatRegime calor = HeatRegime::SoDesmaio;
        ColdRegime frio = ColdRegime::Ignorado; // padrao = Intermediario, como o calor
    };
}
