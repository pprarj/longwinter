#pragma once

// Rest.h
// Longwinter - Runtime (Fase 3b)
//
// O descanso vive no JOGO, como um efeito de duracao no jogador, e nao na
// memoria da DLL - e o que o faz sobreviver ao save sem co-save: a DLL
// nao guarda o temporizador. A cada tique ela le quanto resta do efeito, pede
// ao Mapper o que fazer (Mapper/Rest.h, puro) e escreve so o que voltou. Fora
// do acampamento ela nao escreve nada - o relogio do proprio efeito corre.
//
// Nunca AddSpell/RemoveSpell de habilidade: o efeito e uma magia
// comum, conjurada em si mesmo, e a duracao da instancia viva e acertada no
// ActiveEffect.

#include "Mapper/Assemble.h"
#include "Mapper/MapperParams.h"
#include "Mapper/Rest.h"

namespace Longwinter::Runtime::Rest
{
    // O que o tique precisa, e o que o log mostra.
    struct Result
    {
        Mapper::CampComfort camp;
        float cap = 0.0f;       // o teto de agora, em segundos de efeito
        float read = 0.0f;      // o restante lido do efeito, antes de escrever
        float written = -1.0f;  // o que se escreveu; -1: nada escrito
        float remaining = 0.0f; // o que vale depois deste tique
        float elapsed = -1.0f;  // ActiveEffect::elapsedSeconds lido (-1: sem efeito)
        float timescale = 0.0f;
        bool had_effect = false;
        bool cast = false;      // conjurou neste tique
        bool slept = false;     // aplicou o fim de um sono neste tique
        bool rested = false;
    };

    // kDataLoaded: resolve a magia e o efeito no Longwinter_Core.esp e registra
    // o evento de fim de sono.
    void Initialize();

    // kPostLoadGame / kNewGame: esquece um sono pendente de antes da carga.
    void Reset();

    // Um tique: `dt` e o tempo que o tique mediu.
    Result Update(RE::PlayerCharacter* player, const Mapper::Harvest& harvest, float dt, const Mapper::MapperParams& params);
}
