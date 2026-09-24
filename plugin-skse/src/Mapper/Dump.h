#pragma once

// Dump.h
// Longwinter - Mapper (Fase 2)
//
// A linha de despejo do tique: TODO campo de ThermalInput e de ThermalOutput,
// mais de onde o ambiente saiu. E o instrumento da Etapa C - uma rodada em
// jogo que so registra a temperatura responde uma pergunta; esta responde
// todas as da colheita de uma vez.
//
// Formato: "TICK chave=valor chave=valor ...", uma linha, sem espaco dentro
// de valor. O runner do harness le por chave, entao a ordem nao e contrato,
// mas o nome da chave e.

#include "Engine/Thermal/ThermalOutput.h"
#include "Mapper/Assemble.h"

#include <string>

namespace Longwinter::Mapper
{
    const char* ToString(Engine::Thermal::Stage stage);
    const char* ToString(Engine::Thermal::ActorForm form);
    const char* ToString(Engine::Thermal::PlayableRace race);
    const char* ToString(Engine::Thermal::Difficulty difficulty);

    std::string FormatTickDump(const Harvest& harvest, const Assembled& assembled, const Engine::Thermal::ThermalOutput& output);
}
