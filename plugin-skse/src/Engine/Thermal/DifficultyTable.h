#pragma once

// DifficultyTable.h
// Longwinter - Engine/Thermal (nucleo puro)
//
// Q34: os tres niveis de dificuldade, como multiplicadores da MESMA
// equacao - nunca como tres equacoes. Tabela do documento da Fase 1,
// literal.
//
// Invariante que a Fase 1 manda testar: em nenhum ponto da curva o
// Realista pode ser mais brando que o Basico (nem em severidade, nem em
// inercia, nem em dano/calor-letal).
//
// ATENCAO ao sinal de `inercia`: a tabela da Fase 1 descreve Basico como
// "x1.5 (mais lenta)" e Realista como "x0.7 (mais rapida)" - o numero
// escala a INERCIA (resistencia a mudar), nao a taxa de mudanca
// diretamente. Por isso ThermalModel aplica `taxa_final = taxa_base /
// multiplicadores.inercia`, e nao uma multiplicacao direta: 1.5 de
// inercia precisa produzir uma taxa MENOR, e dividir e o que faz isso.

#include "Engine/Thermal/ThermalTypes.h"

namespace Longwinter::Engine::Thermal
{
    DifficultyMultipliers GetDifficultyMultipliers(Difficulty difficulty);
}
