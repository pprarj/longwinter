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

#include "Engine/Thermal/ThermalOutput.h"
#include "Engine/Thermal/ThermalTypes.h"

namespace Longwinter::Engine::Thermal
{
    Stage ClassifyStage(float body_temp);

    // D126: the relief (a drink, a Soothe) moves the carried body BEFORE the
    // core runs, so the core compares against an already-relieved previous
    // stage and reports no change when the relief crossed the border itself.
    // The caller passes the stage the player was in BEFORE the relief; the
    // change and its direction are then judged against that one. A no-op
    // when the relief crossed nothing.
    void ReconcileStageAcrossRelief(ThermalOutput& output, Stage stage_before_relief);

    // Q27: "o frio mata, nos tres niveis" - Morte e sempre letal. O calor
    // so mata no regime Letal (DifficultyMultipliers::calor). O
    // nucleo nao aplica a morte; isto so classifica se O ESTAGIO ATUAL,
    // dado o regime de calor do nivel, deve ser tratado como letal por
    // quem consome a saida (Apply/).
    bool IsLethalStage(Stage stage, HeatRegime heat);
}
