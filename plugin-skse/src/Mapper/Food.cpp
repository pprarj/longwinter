#include "Mapper/Food.h"

#include "Engine/Thermal/DifficultyTable.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Camp.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace Longwinter::Mapper
{
    using namespace Engine::Thermal;

    namespace
    {
        float Finite(float value, float fallback = 0.0f)
        {
            return std::isfinite(value) ? value : fallback;
        }

        float Positive(float value)
        {
            return std::max(0.0f, Finite(value));
        }

        std::string_view Trim(std::string_view text)
        {
            while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) {
                text.remove_prefix(1);
            }
            while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r')) {
                text.remove_suffix(1);
            }
            return text;
        }
    }

    const char* ToString(HotKind kind)
    {
        switch (kind) {
        case HotKind::None: return "none";
        case HotKind::Food: return "food";
        case HotKind::Drink: return "drink";
        }
        return "?";
    }

    HotList ParseHotList(std::string_view text)
    {
        HotList out;
        while (true) {
            const auto comma = text.find(',');
            const std::string_view entry = Trim(text.substr(0, comma));
            if (!entry.empty()) {
                if (const auto ref = Apply::ParseFormRef(entry)) {
                    out.forms.push_back(*ref);
                } else {
                    ++out.rejected;
                }
            }
            if (comma == std::string_view::npos) {
                break;
            }
            text.remove_prefix(comma + 1);
        }
        return out;
    }

    float RenewHotUntil(float until, float now_hours, float hours, float cap_hours)
    {
        const float now = Finite(now_hours);
        const float span = Positive(hours);
        if (span <= 0.0f) {
            return Finite(until);
        }
        const float cap = std::max(span, Positive(cap_hours));
        const float left = HotHoursLeft(until, now);
        return now + std::min(cap, left + span);
    }

    float HotHoursLeft(float until, float now_hours)
    {
        return std::max(0.0f, Finite(until) - Finite(now_hours));
    }

    bool HotCounts(Difficulty level, const MapperParams& params)
    {
        return params.comida_ligado && (level != Difficulty::Basico || params.comida_no_basico);
    }

    HotTaken CapHotHeat(float food, float drink, const ThermalInput& input, const CellClimate& place, const ThermalParams& thermal)
    {
        ThermalInput probe = input;
        probe.hot_food_bonus = 0.0f;
        probe.hot_drink_bonus = 0.0f;
        probe.magic_bonus = Finite(input.magic_bonus) + ShelterHeatOffset(NonFireHeat(probe), place, probe.difficulty);
        const float env = EffectiveEnvironment(probe, thermal);
        // One degree of the bonus moves the environment by the severity
        // outside, by one inside a shelter (the offset undoes the severity).
        float per_degree = 1.0f;
        if (!place.sheltered) {
            const float severity = GetDifficultyMultipliers(input.difficulty).severidade_ambiente;
            per_degree = (std::isfinite(severity) && severity > 0.0f) ? severity : 1.0f;
        }
        HotTaken out;
        out.room = std::isfinite(env) ? std::max(0.0f, -env) / per_degree : 0.0f;
        out.food = std::min(Positive(food), out.room);
        out.drink = std::min(Positive(drink), out.room - out.food);
        return out;
    }

    std::string HotHoursText(float hours)
    {
        const float h = Positive(hours);
        if (h >= 1.0f) {
            return std::format("{:.1f} h", h);
        }
        return std::format("{} min", std::max(1L, std::lround(h * 60.0f)));
    }

    std::string WarmInsideText(float food_hours_left, float drink_hours_left, float warming_now, bool counts)
    {
        const bool food = Positive(food_hours_left) > 0.0f;
        const bool drink = Positive(drink_hours_left) > 0.0f;
        if (!food && !drink) {
            return {};
        }
        std::string text;
        if (food) {
            text += std::format("Hot food: {} left.", HotHoursText(food_hours_left));
        }
        if (drink) {
            text += std::format("{}Hot drink: {} left.", text.empty() ? "" : " ", HotHoursText(drink_hours_left));
        }
        if (!counts) {
            text += " It does nothing at this difficulty.";
        } else if (Positive(warming_now) >= 0.5f) {
            text += std::format(" Warming you from the inside by {}.", std::lround(Positive(warming_now)));
        } else {
            text += " It only eases the cold, and you are not cold now.";
        }
        return text;
    }
}