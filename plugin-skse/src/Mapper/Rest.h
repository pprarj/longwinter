#pragma once

// Rest.h
// Longwinter - Mapper (Fase 3b)
//
// O conforto do acampamento vira DURACAO de descanso, e o descanso e um
// efeito do jogo que o jogador leva ao sair. Tudo aqui e puro: o runtime le
// o que esta montado perto e quanto resta do efeito, chama isto, e so
// escreve o que voltou.
//
// Unidade: "segundos de efeito" - o relogio do efeito magico, que corre com
// o jogo. O conforto se converte em segundos DE JOGO
// (`segundos_por_ponto_de_conforto`) e dai em segundos de efeito pela escala
// de tempo, para "um acampamento completo da uma hora de jogo" valer em
// qualquer escala.

#include "Mapper/CampPlan.h"
#include "Mapper/MapperParams.h"

#include <vector>

namespace Longwinter::Mapper
{
    // O acampamento em volta do jogador, como o descanso o ve.
    struct CampComfort
    {
        bool in_camp = false; // ha tenda nossa no raio do acampamento
        bool physical_tent = false;
        float comfort = 0.0f; // a soma; 0 fora do acampamento
        int pieces = 0;       // quantas pecas nossas somaram (log)
        bool campfire = false; // a fogueira somou
    };

    // Acampamento = tenda NOSSA dentro de `acampamento_raio_metros`. Sem
    // tenda nao ha acampamento, e o conforto e 0 (nao-escopo 7: dormir no
    // chao nao e acampar). Com tenda, soma o conforto de toda peca nossa no
    // raio, e `conforto_fogueira` se `campfire_in_radius`.
    CampComfort ResolveCampComfort(const std::vector<PlacedPiece>& placed,
        bool campfire_in_radius,
        const MapperParams& params);

    // Fase 5 (D101): the greater conjured camp rests like a camp. A conjured
    // Maior tent in the radius makes a camp and adds `magia_conforto_maior`,
    // once however many there are; the Menor has no bed and adds nothing
    // (Q47). It comes in its OWN list, never as a PlacedPiece: the camp
    // catalog is what breaking camp reads, and it hands back a kit for every
    // piece it recognizes.
    CampComfort ResolveCampComfort(const std::vector<PlacedPiece>& placed,
        const std::vector<ConjuredPiece>& conjured,
        bool campfire_in_radius,
        const MapperParams& params);

    // O teto do descanso, em segundos de efeito: conforto *
    // segundos_por_ponto_de_conforto / escala de tempo. Escala nao positiva
    // ou NaN usa 20, o padrao do jogo.
    float RestCapSeconds(float comfort, const MapperParams& params, float timescale, float seasoned_rest = 0.0f);

    // Um passo do descanso, LIQUIDO: `remaining` e o que restava antes dos
    // `dt` segundos. No acampamento cresce `descanso_ganho_por_segundo` ate
    // o teto; acima do teto (dormiu num acampamento melhor) corre como fora,
    // mas nao desce abaixo dele. Fora, corre: -1 por segundo, ate 0.
    float StepRest(float remaining, bool in_camp, float cap, float dt, const MapperParams& params);

    // Dormir no acampamento entrega cheio, de imediato; fora dele nao muda.
    float RestOnSleep(float remaining, bool in_camp, float cap);

    // Descansado e ter resto: e isto que decide `RestedParams` no tique.
    bool IsRested(float remaining);
}
