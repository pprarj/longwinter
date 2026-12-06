#include "Apply/Frostbite.h"

#include <algorithm>
#include <cmath>

namespace Longwinter::Apply
{
    namespace
    {
        float Finite(float value, float fallback)
        {
            return std::isfinite(value) ? value : fallback;
        }

        float Clamp01(float value)
        {
            return std::clamp(Finite(value, 0.0f), 0.0f, 1.0f);
        }

        float HealSeconds(const ConsequenceParams& params)
        {
            return std::max(0.0f, Finite(params.ulceracao_cura_segundos, 300.0f));
        }

        // Up a grade, under the ceiling. The heal clock starts over: the
        // part has to warm a whole period from the newest grade.
        bool Raise(FrostbiteState& state, std::size_t i, const ConsequenceParams& params)
        {
            if (state.grade[i] >= FrostbiteCap(params)) {
                return false;
            }
            ++state.grade[i];
            state.heal_left[i] = HealSeconds(params);
            return true;
        }
    }

    const char* ToString(BodyPart part)
    {
        switch (part) {
        case BodyPart::Cabeca:
            return "Cabeca";
        case BodyPart::Corpo:
            return "Corpo";
        case BodyPart::Maos:
            return "Maos";
        case BodyPart::Pes:
            return "Pes";
        default:
            return "?";
        }
    }

    const char* ToString(FrostEventKind kind)
    {
        switch (kind) {
        case FrostEventKind::Hit:
            return "hit";
        case FrostEventKind::Heal:
            return "heal";
        case FrostEventKind::Cure:
            return "cure";
        case FrostEventKind::Rescue:
            return "rescue";
        default:
            return "?";
        }
    }

    int FrostbiteCap(const ConsequenceParams& params)
    {
        return std::max(1, params.ulceracao_teto);
    }

    std::vector<FrostEvent> StepFrostbite(FrostbiteState& state, const FrostbiteInput& input, const ConsequenceParams& params)
    {
        std::vector<FrostEvent> events;
        if (input.frozen) {
            return events;
        }
        const float dt = std::max(0.0f, Finite(input.delta_seconds, 0.0f));
        const float depth = -Finite(input.body_temp, 0.0f);

        // The draw: only in the deep cold, never on a vampire.
        const bool deep = params.ulceracao_ligada && !input.immune && depth >= Finite(params.ulceracao_limiar, 70.0f);
        if (!deep) {
            state.roll_clock = 0.0f;
        } else {
            state.roll_clock += dt;
            const float interval = std::max(1.0f, Finite(params.ulceracao_intervalo_segundos, 60.0f));
            if (state.roll_clock >= interval) {
                state.roll_clock -= interval;
                const float chance = Clamp01(params.ulceracao_chance);
                for (std::size_t i = 0; i < kBodyPartCount; ++i) {
                    if (input.covered[i]) {
                        continue;
                    }
                    const float roll = Finite(input.rolls[i], 1.0f);
                    if (roll < chance) {
                        const int before = state.grade[i];
                        if (Raise(state, i, params)) {
                            events.push_back({ FrostEventKind::Hit, static_cast<BodyPart>(i), before, state.grade[i], roll, chance });
                        }
                    }
                }
            }
        }

        // The healing: warmth, a grade per period. In between, the clock
        // waits - it neither runs nor starts over.
        if (depth < Finite(params.ulceracao_cura_limiar, 25.0f)) {
            for (std::size_t i = 0; i < kBodyPartCount; ++i) {
                if (state.grade[i] <= 0) {
                    state.heal_left[i] = 0.0f;
                    continue;
                }
                state.heal_left[i] -= dt;
                if (state.heal_left[i] <= 0.0f) {
                    const int before = state.grade[i];
                    --state.grade[i];
                    state.heal_left[i] = state.grade[i] > 0 ? HealSeconds(params) : 0.0f;
                    events.push_back({ FrostEventKind::Heal, static_cast<BodyPart>(i), before, state.grade[i], 0.0f, 0.0f });
                }
            }
        }
        return events;
    }

    std::vector<FrostEvent> RescueFrostbite(FrostbiteState& state, const std::array<bool, kBodyPartCount>& covered, bool immune,
        float roll, float pick, const ConsequenceParams& params)
    {
        std::vector<FrostEvent> events;
        if (!params.ulceracao_ligada || immune) {
            return events;
        }
        const float chance = Clamp01(params.ulceracao_chance_resgate);
        const float r = Finite(roll, 1.0f);
        if (!(r < chance)) {
            return events;
        }
        const int cap = FrostbiteCap(params);
        std::array<std::size_t, kBodyPartCount> bare{};
        std::array<std::size_t, kBodyPartCount> any{};
        std::size_t bare_count = 0;
        std::size_t any_count = 0;
        for (std::size_t i = 0; i < kBodyPartCount; ++i) {
            if (state.grade[i] >= cap) {
                continue;
            }
            any[any_count++] = i;
            if (!covered[i]) {
                bare[bare_count++] = i;
            }
        }
        const auto& from = bare_count > 0 ? bare : any;
        const std::size_t count = bare_count > 0 ? bare_count : any_count;
        if (count == 0) {
            return events;
        }
        const float p = std::clamp(Finite(pick, 0.0f), 0.0f, 0.999999f);
        const std::size_t i = from[std::min(count - 1, static_cast<std::size_t>(p * static_cast<float>(count)))];
        const int before = state.grade[i];
        if (Raise(state, i, params)) {
            events.push_back({ FrostEventKind::Rescue, static_cast<BodyPart>(i), before, state.grade[i], r, chance });
        }
        return events;
    }

    std::vector<FrostEvent> CureFrostbite(FrostbiteState& state, FrostbiteCure cure)
    {
        std::vector<FrostEvent> events;
        if (cure == FrostbiteCure::Nenhuma) {
            return events;
        }
        for (std::size_t i = 0; i < kBodyPartCount; ++i) {
            if (state.grade[i] > 0) {
                events.push_back({ FrostEventKind::Cure, static_cast<BodyPart>(i), state.grade[i], 0, 0.0f, 0.0f });
            }
            state.grade[i] = 0;
            state.heal_left[i] = 0.0f;
        }
        return events;
    }

    FrostbiteState RestoreFrostbite(const std::array<float, kBodyPartCount>& grades,
        const std::array<float, kBodyPartCount>& heal_left, const ConsequenceParams& params)
    {
        FrostbiteState state;
        const int cap = FrostbiteCap(params);
        const float period = HealSeconds(params);
        for (std::size_t i = 0; i < kBodyPartCount; ++i) {
            const float g = Finite(grades[i], 0.0f);
            state.grade[i] = std::clamp(static_cast<int>(std::lround(g)), 0, cap);
            state.heal_left[i] = state.grade[i] > 0 ? std::clamp(Finite(heal_left[i], period), 0.0f, period) : 0.0f;
        }
        return state;
    }

    FrostbitePenalty FrostbitePenaltyOf(const std::array<int, kBodyPartCount>& grades, const ConsequenceParams& params, float dano)
    {
        FrostbitePenalty out;
        const float d = std::max(0.0f, Finite(dano, 1.0f));
        const auto g = [&grades](BodyPart part) {
            return static_cast<float>(std::max(0, grades[static_cast<std::size_t>(part)]));
        };
        const auto points = [d](float grade, float per_grade) {
            return std::max(0.0f, grade * Finite(per_grade, 0.0f) * d);
        };
        const auto fraction = [d](float grade, float per_grade) {
            return Clamp01(grade * Finite(per_grade, 0.0f) * d);
        };
        const float body = g(BodyPart::Corpo);
        const float head = g(BodyPart::Cabeca);
        const float hands = g(BodyPart::Maos);
        const float feet = g(BodyPart::Pes);

        out.regen = fraction(body, params.ulceracao_corpo_regen);
        out.skills.speech = points(head, params.ulceracao_cabeca_fala);
        out.skills.magic = points(head, params.ulceracao_cabeca_magia);
        out.skills.combat = points(hands, params.ulceracao_maos_armas);
        out.skills.thievery = points(hands, params.ulceracao_maos_ladino);
        out.bow = fraction(hands, params.ulceracao_maos_arco);
        out.cast_seconds = points(hands, params.ulceracao_maos_conjuracao);
        out.speed = fraction(feet, params.ulceracao_pes_velocidade);
        out.skills.sneak = points(feet, params.ulceracao_pes_furtividade);
        return out;
    }
}