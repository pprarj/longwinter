#include "Engine/Thermal/RacialTable.h"

namespace Longwinter::Engine::Thermal
{
    namespace
    {
        // Afinidade tradicional (lore vanilla): Nord e povos "do norte"
        // puxam para o calor (ajudam no frio); racas de clima quente
        // puxam para o frio (ajudam no calor). Argonian/Khajiit ficam
        // neutros - a lore deles nao e de clima frio nem quente extremo.
        constexpr float kNord = 3.0f;
        constexpr float kImperial = 0.0f;
        constexpr float kBreton = 1.0f;
        constexpr float kRedguard = -2.0f;
        constexpr float kAltmer = -1.0f;
        constexpr float kBosmer = 0.0f;
        constexpr float kDunmer = 1.0f; // Morrowind ja e mais quente, mas Dunmer tolera cinza vulcanica fria
        constexpr float kOrc = 2.0f;
        constexpr float kKhajiit = -1.0f;
        constexpr float kArgonian = -1.0f;
    }

    float GetRacialThermalBonus(PlayableRace race)
    {
        switch (race) {
        case PlayableRace::Nord:
            return kNord;
        case PlayableRace::Imperial:
            return kImperial;
        case PlayableRace::Breton:
            return kBreton;
        case PlayableRace::Redguard:
            return kRedguard;
        case PlayableRace::Altmer:
            return kAltmer;
        case PlayableRace::Bosmer:
            return kBosmer;
        case PlayableRace::Dunmer:
            return kDunmer;
        case PlayableRace::Orc:
            return kOrc;
        case PlayableRace::Khajiit:
            return kKhajiit;
        case PlayableRace::Argonian:
            return kArgonian;
        case PlayableRace::None:
        default:
            return 0.0f;
        }
    }
}
