#include "Apply/StageEffect.h"
#include "Engine/Thermal/ThermalModel.h"

#include "Apply/Frostbite.h"
#include "Engine/Thermal/DifficultyTable.h"

#include <algorithm>
#include <array>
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

        int Points(float points)
        {
            return std::isfinite(points) ? static_cast<int>(std::lround(points)) : 0;
        }

        // D256: the skill lines - a pair that loses the same says it once.
        void AddSkills(std::string& text, const SkillPenalty& k)
        {
            const int combat = Points(k.combat);
            const int magic = Points(k.magic);
            if (combat > 0 && combat == magic) {
                Add(text, std::format("Your combat and magic skills are {} lower.", combat));
            } else {
                if (combat > 0) {
                    Add(text, std::format("Your combat skills are {} lower.", combat));
                }
                if (magic > 0) {
                    Add(text, std::format("Your magic skills are {} lower.", magic));
                }
            }
            if (const int thievery = Points(k.thievery); thievery > 0) {
                Add(text, std::format("Lockpicking and Pickpocket are {} lower.", thievery));
            }
            const int sneak = Points(k.sneak);
            const int speech = Points(k.speech);
            if (sneak > 0 && sneak == speech) {
                Add(text, std::format("Sneak and Speech are {} lower.", sneak));
            } else {
                if (sneak > 0) {
                    Add(text, std::format("Sneak is {} lower.", sneak));
                }
                if (speech > 0) {
                    Add(text, std::format("Speech is {} lower.", speech));
                }
            }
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
        } else if (const int heal = Percent(c.health_regen_penalty); heal > 0) {
            Add(text, std::format("Health recovers {}% slower.", heal)); // D256
        }
        // D263: the floor the cold damage stops at, said where it stops - a bar
        // that halts at it is the floor, not the cold letting go.
        if (per_second > 0.0f && stage != Stage::Morte) {
            const int floor = static_cast<int>(std::lround(std::clamp(params.dano_frio_piso_vida, 0.0f, 1.0f) * 100.0f));
            if (floor > 0) {
                Add(text, std::format("The cold takes your health down to {}% and no further; colder, it knocks you out.", floor));
            }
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
        AddSkills(text, c.stage_skills);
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
        if (!(c.frostbite_health_penalty > 0.0f)) {
            return text;
        }
        const int frost = Percent(c.frostbite_health_penalty);
        Add(text, frost > 0 ? std::format("Your maximum health is {}% lower.", frost) : "Your maximum health is slightly lower.");
        Add(text, "Stay comfortably warm in a mild place to recover. To heal at once, sleep in a bed, pray at a shrine or drink a cure disease potion.");
        return text;
    }

    std::string HeatstrokeEffectText(const ThermalRecovery& recovery, const Consequences& c)
    {
        std::string text;
        if (!(recovery.heat_left > 0.0f) || c.heat_regime == Engine::Thermal::HeatRegime::Ignorado) {
            return text;
        }
        if (c.combat_suspended) {
            Add(text, "The stamina penalty is suspended in combat.");
        } else if (const int stamina = Percent(c.heatstroke_stamina_penalty); stamina > 0) {
            Add(text, std::format("Stamina recovers {}% slower.", stamina));
        } else {
            Add(text, "Stamina recovers slightly slower.");
        }
        Add(text, "Rest in a cool place and stay comfortable to recover.");
        return text;
    }

    std::string FrostbitePartText(BodyPart part, int grade, const ConsequenceParams& params,
        Engine::Thermal::Difficulty difficulty)
    {
        std::string text;
        if (grade <= 0) {
            return text;
        }
        const float dano = std::max(0.0f, Engine::Thermal::GetDifficultyMultipliers(difficulty).dano);
        std::array<int, kBodyPartCount> grades{};
        grades[static_cast<std::size_t>(part)] = grade;
        const FrostbitePenalty p = FrostbitePenaltyOf(grades, params, dano);
        Add(text, std::format("Grade {} of {}.", grade, FrostbiteCap(params)));
        switch (part) {
        case BodyPart::Corpo:
            if (const int regen = Percent(p.regen); regen > 0) {
                Add(text, std::format("Health, magicka and stamina recover {}% slower.", regen));
            }
            break;
        case BodyPart::Cabeca:
            AddSkills(text, p.skills);
            break;
        case BodyPart::Maos:
            AddSkills(text, p.skills);
            if (const int bow = Percent(p.bow); bow > 0) {
                Add(text, std::format("Bows draw {}% slower.", bow));
            }
            if (p.cast_seconds >= 0.05f) {
                Add(text, std::format("Spells take {:.1f} s longer to cast.", p.cast_seconds));
            }
            break;
        case BodyPart::Pes:
            if (const int speed = Percent(p.speed); speed > 0) {
                Add(text, std::format("You move {}% slower.", speed));
            }
            AddSkills(text, p.skills);
            break;
        }
        const float period = std::isfinite(params.ulceracao_cura_segundos) ? std::max(0.0f, params.ulceracao_cura_segundos) : 0.0f;
        if (period >= 60.0f) {
            Add(text, std::format("Warmth heals a grade every {} minutes;", static_cast<int>(std::lround(period / 60.0f))));
        } else {
            Add(text, std::format("Warmth heals a grade every {} seconds;", static_cast<int>(std::lround(period))));
        }
        Add(text, "a bed, a shrine or a cure disease potion heals it all.");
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
        if (const int loss = Percent(Engine::Thermal::WetInsulationLoss(body, thermal)); loss > 0) {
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

    CarryAction PlanCarry(bool resolved, bool has, bool want)
    {
        if (!resolved) {
            return CarryAction::Skip;
        }
        if (want == has) {
            return CarryAction::Keep;
        }
        return want ? CarryAction::Add : CarryAction::Remove;
    }

    std::string ColdDamageEffectText(Stage stage, const ConsequenceParams& params, Engine::Thermal::Difficulty difficulty)
    {
        std::string text;
        const float per_second = ColdDamagePerSecond(stage, params, difficulty);
        if (!(per_second > 0.0f)) {
            return text;
        }
        Add(text, std::format("The cold is wounding you: about {:.1f}% of your health each second.", per_second * 100.0f));
        if (stage != Stage::Morte) {
            const int floor = static_cast<int>(std::lround(std::clamp(params.dano_frio_piso_vida, 0.0f, 1.0f) * 100.0f));
            if (floor > 0) {
                Add(text, std::format("It stops at {}% of your health; colder, it knocks you out.", floor));
            }
        }
        Add(text, "A fire, a roof or warmer clothes stop it.");
        return text;
    }
}
