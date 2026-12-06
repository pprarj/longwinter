#pragma once

// Frostbite.h
// Longwinter - Apply (camada de aplicacao, pura)
//
// D257: frostbite by body part - head, body, hands, feet - drawn while the
// body is deep in the cold, on the parts the clothing leaves bare, and
// cumulative: the same part climbs a grade at a time up to a ceiling. Warmth
// heals it one grade at a time; the three cures of D083 heal it all. It is
// not the terminal freeze of D064, which stays as it was (D258).
//
// The draw is an INPUT (the rolls), so the bench runs it with fixed numbers
// and the runtime draws them.

#include "Apply/ConsequenceParams.h"
#include "Apply/Consequences.h"

#include <array>
#include <cstddef>
#include <vector>

namespace Longwinter::Apply
{
    const char* ToString(BodyPart part);

    struct FrostbiteState
    {
        std::array<int, kBodyPartCount> grade{};
        // Seconds of warmth until the part heals one grade.
        std::array<float, kBodyPartCount> heal_left{};
        // Seconds of deep cold since the last draw. Not saved: a load waits
        // a whole interval before the next draw.
        float roll_clock = 0.0f;
    };

    struct FrostbiteInput
    {
        float body_temp = 0.0f;
        float delta_seconds = 3.0f;
        // The parts the clothing covers (any piece in the part's slots).
        std::array<bool, kBodyPartCount> covered{};
        // A vampire never takes frostbite (D257).
        bool immune = false;
        // Transformed (werewolf, Vampire Lord): no draw and no healing - the
        // events freeze, the penalties stay (D063).
        bool frozen = false;
        // One roll in [0, 1) per part, read only on a draw.
        std::array<float, kBodyPartCount> rolls{};
    };

    enum class FrostEventKind
    {
        Hit,    // a draw took the part up a grade
        Heal,   // warmth took it down a grade
        Cure,   // a cure of D083 cleared it
        Rescue  // the faint took it up a grade
    };

    const char* ToString(FrostEventKind kind);

    struct FrostEvent
    {
        FrostEventKind kind = FrostEventKind::Hit;
        BodyPart part = BodyPart::Corpo;
        int before = 0;
        int after = 0;
        float roll = 0.0f;
        float chance = 0.0f;
    };

    // The ceiling of a part's grade, at least 1.
    int FrostbiteCap(const ConsequenceParams& params);

    // One tick: the draw (every ulceracao_intervalo_segundos while the body
    // is at least ulceracao_limiar cold, one roll per bare part) and the
    // healing (while the body is warmer than ulceracao_cura_limiar).
    std::vector<FrostEvent> StepFrostbite(FrostbiteState& state, const FrostbiteInput& input, const ConsequenceParams& params);

    // A cold faint: one roll at ulceracao_chance_resgate; on a hit, `pick`
    // chooses the part among the bare ones (all four when none is bare -
    // hours lying in the snow). A part at the ceiling is not drawn.
    std::vector<FrostEvent> RescueFrostbite(FrostbiteState& state, const std::array<bool, kBodyPartCount>& covered, bool immune,
        float roll, float pick, const ConsequenceParams& params);

    // The three cures of D083 clear every part.
    std::vector<FrostEvent> CureFrostbite(FrostbiteState& state, FrostbiteCure cure);

    // What the save carried (the globals) back into a state: grades rounded
    // and held in [0, ceiling], heal clocks in [0, ulceracao_cura_segundos].
    FrostbiteState RestoreFrostbite(const std::array<float, kBodyPartCount>& grades,
        const std::array<float, kBodyPartCount>& heal_left, const ConsequenceParams& params);

    // The penalties of the grades, scaled by the level's multiplier.
    FrostbitePenalty FrostbitePenaltyOf(const std::array<int, kBodyPartCount>& grades, const ConsequenceParams& params, float dano);
}