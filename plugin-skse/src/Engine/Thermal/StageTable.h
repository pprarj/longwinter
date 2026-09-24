#pragma once

// StageTable.h
// Longwinter - Engine/Thermal (nucleo puro)
//
// Q23/Q27: a maquina de estagios, simetrica em posicao e assimetrica em
// consequencia. Classificacao pura de T_corpo -> Stage, sem estado -
// "mudou" e "direcao" se calculam comparando duas chamadas (ver
// ThermalModel), nao aqui.
//
// Convencao de fronteira: cada faixa e [minimo, maximo), fechada a
// esquerda. Zero cai em Morno (fronteira entre Fresco e Morno) - decisao
// de implementacao, nao mecanica: o documento da Fase 1 nao fixa de que
// lado o zero exato cai.

#include "Engine/Thermal/ThermalTypes.h"

namespace Longwinter::Engine::Thermal
{
    Stage ClassifyStage(float body_temp);

    // Q27: "o frio mata, nos tres niveis" - Morte e sempre letal. O calor
    // so mata no Realista (DifficultyMultipliers::calor_letal). O nucleo
    // nao aplica a morte; isto so classifica se O ESTAGIO ATUAL, dado o
    // nivel de dificuldade, deve ser tratado como letal por quem consome
    // a saida (Fase 4).
    bool IsLethalStage(Stage stage, bool heat_is_lethal_this_difficulty);
}
