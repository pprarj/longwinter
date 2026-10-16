#include "Engine/Thermal/DifficultyTable.h"

namespace Longwinter::Engine::Thermal
{
    DifficultyMultipliers GetDifficultyMultipliers(Difficulty difficulty)
    {
        switch (difficulty) {
        case Difficulty::Basico:
            return DifficultyMultipliers{
                .severidade_ambiente = 0.6f,
                .inercia = 1.5f,
                .dano = 0.5f,
                .calor = HeatRegime::Ignorado,
                .frio = ColdRegime::Ignorado,
            };
        case Difficulty::Realista:
            return DifficultyMultipliers{
                .severidade_ambiente = 1.4f,
                .inercia = 0.7f,
                .dano = 1.5f,
                .calor = HeatRegime::Letal,
                .frio = ColdRegime::Letal,
            };
        case Difficulty::Intermediario:
        default:
            return DifficultyMultipliers{
                .severidade_ambiente = 1.0f,
                .inercia = 1.0f,
                .dano = 1.0f,
                .calor = HeatRegime::SoDesmaio,
                .frio = ColdRegime::Ignorado,
            };
        }
    }
}
