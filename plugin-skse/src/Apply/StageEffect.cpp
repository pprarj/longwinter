#include "Apply/StageEffect.h"

#include "Engine/Thermal/DifficultyTable.h"

#include <cmath>
#include <format>

namespace Longwinter::Apply
{
    namespace
    {
        using Engine::Thermal::Stage;

        int Percent(float fraction)
        {
            if (!std::isfinite(fraction)) {
                return 0;
            }
            return static_cast<int>(std::lround(fraction * 100.0f));
        }

        void Add(std::string& text, const std::string& line)
        {
            if (!text.empty()) {
                text += ' ';
            }
            text += line;
        }
    }

    std::string StageEffectText(Stage stage, const Consequences& c, const ConsequenceParams& params,
        Engine::Thermal::Difficulty difficulty)
    {
        std::string text;
        if (stage == Stage::Morno) {
            return text;
        }
        if (const int slow = Percent(c.thermal_slowness); slow > 0) {
            Add(text, std::format("You move {}% slower.", slow));
        }
        const float per_second = ColdDamagePerSecond(stage, params, difficulty);
        if (c.health_regen_penalty >= 1.0f) {
            Add(text, "Your health no longer recovers.");
        } else if (per_second > 0.0f) {
            Add(text, std::format("You lose about {:.1f}% of your health each second.", per_second * 100.0f));
        }
        if (const int frost = Percent(c.frostbite_health_penalty); frost > 0) {
            Add(text, std::format("Frostbite: maximum health {}% lower.", frost));
        }
        if (const int magicka = Percent(c.magicka_regen_penalty); magicka > 0) {
            Add(text, std::format("Magicka recovers {}% slower.", magicka));
        }
        if (const int stamina = Percent(c.stamina_regen_penalty); stamina > 0) {
            Add(text, std::format("Stamina recovers {}% slower.", stamina));
        }
        if (c.cast_time_offset >= 0.05f) {
            Add(text, std::format("Spells take {:.1f} s longer to cast.", c.cast_time_offset));
        }
        // The two stages that end in a fall say so - but only when they
        // already carry a line: the text tells what the stage does now.
        if (!text.empty() && stage == Stage::Morte) {
            Add(text, "Get warm now, or the cold will bring you down.");
        } else if (!text.empty() && stage == Stage::Desmaio) {
            Add(text, "Cool off now, or the heat will bring you down.");
        }
        return text;
    }
}
