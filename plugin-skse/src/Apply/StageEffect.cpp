#include "Apply/StageEffect.h"

#include "Engine/Thermal/DifficultyTable.h"

#include <algorithm>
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

    std::string FrostbiteEffectText(const Consequences& c)
    {
        std::string text;
        const int frost = Percent(c.frostbite_health_penalty);
        if (frost <= 0) {
            return text;
        }
        Add(text, std::format("Your maximum health is {}% lower.", frost));
        Add(text, "Getting warm does not heal it: sleep in a bed, pray at a shrine or drink a cure disease potion.");
        return text;
    }

    std::string WetEffectText(WetLevel level, float wetness, float wet_weight,
        const Engine::Thermal::ThermalParams& thermal)
    {
        std::string text;
        switch (level) {
        case WetLevel::Seco: return text;
        case WetLevel::Umido: Add(text, "Your clothes are damp."); break;
        case WetLevel::Molhado: Add(text, "Your clothes are wet."); break;
        case WetLevel::Encharcado: Add(text, "Your clothes are soaked."); break;
        }
        // The wetness the body feels (D166), as the core reads it.
        const float w = std::isfinite(wetness) ? std::clamp(wetness, 0.0f, 1.0f) : 0.0f;
        const float weight = std::isfinite(wet_weight) ? std::clamp(wet_weight, 0.0f, 1.0f) : 1.0f;
        const float body = w * weight;
        if (const int loss = Percent(std::clamp(body * thermal.perda_por_molhado, 0.0f, 1.0f)); loss > 0) {
            Add(text, std::format("They keep {}% less of your warmth.", loss));
        }
        if (const int worse = Percent(std::max(0.0f, body * thermal.agravo_molhado)); worse > 0) {
            Add(text, std::format("The cold bites {}% harder.", worse));
        }
        const float line = thermal.molhado_sem_recuperar;
        if (body > 0.0f && std::isfinite(line) && body >= line) {
            Add(text, "Below freezing and away from a fire, you cannot warm up until you dry.");
        }
        Add(text, "Drying out costs warmth.");
        return text;
    }

    std::string DebtEffectText(float debt, const ConsequenceParams& params)
    {
        std::string text;
        if (!std::isfinite(debt) || debt <= 0.0f) {
            return text;
        }
        const int slower = Percent(1.0f - RecoveryFactor(debt, params));
        if (slower > 0) {
            Add(text, std::format("You recover from cold and heat {}% slower.", slower));
        } else {
            Add(text, "You recover from cold and heat a little slower.");
        }
        Add(text, "The debt pays off while you stay comfortable.");
        return text;
    }
}
