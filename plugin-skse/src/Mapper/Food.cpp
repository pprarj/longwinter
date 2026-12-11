#include "Mapper/Food.h"
#include "Mapper/FoodCardPolicy.h"

#include "Engine/Thermal/DifficultyTable.h"
#include "Engine/Thermal/StageTable.h"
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

        float ImpulseMagnitude(HotKind kind, const MapperParams& params, float trail_cook)
        {
            switch (kind) {
            case HotKind::Food: return Positive(params.comida_impulso_quente * (1.0f + std::clamp(Finite(trail_cook), 0.0f, 1.0f)));
            case HotKind::Drink: return Positive(params.comida_impulso_bebida);
            case HotKind::Alcohol: return Positive(params.comida_impulso_alcool);
            default: return 0.0f;
            }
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
        case HotKind::Alcohol: return "alcohol";
        case HotKind::Refreshing: return "refreshing";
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
        const float span = Positive(hours);
        if (!std::isfinite(now_hours) || span <= 0.0f) {
            return Finite(until);
        }
        const float cap = std::max(span, Positive(cap_hours));
        const float left = HotHoursLeft(until, now_hours);
        return now_hours + std::min(cap, left + span);
    }

    float HotHoursLeft(float until, float now_hours)
    {
        return std::isfinite(until) && until > 0.0f && std::isfinite(now_hours)
            ? std::max(0.0f, until - now_hours) : 0.0f;
    }

    bool HotCounts(Difficulty level, const MapperParams& params)
    {
        return params.comida_ligado && (level != Difficulty::Basico || params.comida_no_basico);
    }

    HotProfile ProfileFor(HotKind kind, const MapperParams& params, float warm_sip)
    {
        switch (kind) {
        case HotKind::Food: return {Positive(params.comida_calor), params.comida_horas, params.comida_teto_horas};
        case HotKind::Drink: return {Positive(params.bebida_calor) + Positive(warm_sip), params.bebida_horas, params.bebida_teto_horas};
        case HotKind::Alcohol: return {kAlcoholWarmth, kAlcoholHours, kAlcoholHours};
        default: return {};
        }
    }

    float AfterFoodImpulse(float body, HotKind kind, bool hot_environment, Difficulty level,
        const MapperParams& params, float trail_cook)
    {
        if (!std::isfinite(body) || !params.comida_impulso_ligado || !HotCounts(level, params)) {
            return body;
        }
        if (kind == HotKind::Refreshing) {
            const float floor = Positive(params.comida_impulso_piso);
            return hot_environment && body > floor
                ? std::max(floor, body - Positive(params.comida_impulso_resfriar)) : body;
        }
        const float amount = ImpulseMagnitude(kind, params, trail_cook);
        const float before_exhaustion = std::nextafter(kStageBorders[6], 0.0f);
        const float cap = std::min(Positive(params.comida_impulso_teto), before_exhaustion);
        // Clamp the gain rather than the current body. Someone already above
        // the cap should not cool as a side effect of consuming a hot item.
        return body < cap ? std::min(cap, body + amount) : body;
    }

    HotTaken CapHotHeat(float food, float drink, ThermalInput probe, const CellClimate& place, const ThermalParams& thermal)
    {
        probe.hot_food_bonus = 0.0f;
        probe.hot_drink_bonus = 0.0f;
        probe.magic_bonus = Finite(probe.magic_bonus) + ShelterHeatOffset(NonFireHeat(probe), place, probe.difficulty);
        const float env = EffectiveEnvironment(probe, thermal);
        // One degree of the bonus moves the environment by the severity
        // outside, by one inside a shelter (the offset undoes the severity).
        float per_degree = 1.0f;
        if (!place.sheltered) {
            const float severity = GetDifficultyMultipliers(probe.difficulty).severidade_ambiente;
            per_degree = (std::isfinite(severity) && severity > 0.0f) ? severity : 1.0f;
        }
        return LimitHotHeat(food, drink, -env / per_degree);
    }

    HotTaken LimitHotHeat(float food, float drink, float room)
    {
        HotTaken out;
        out.room = Positive(room);
        out.food = std::min(Positive(food), out.room);
        out.drink = std::min(Positive(drink), out.room - out.food);
        return out;
    }

    std::string FoodCardLine(HotKind kind, const FoodCardContext& context, const MapperParams& params)
    {
        if (!params.comida_cartao || !HotCounts(context.difficulty, params) || !std::isfinite(context.body) ||
            kind == HotKind::None || kind == HotKind::Refreshing) {
            return {};
        }
        const bool food = kind == HotKind::Food;
        const bool drink = kind == HotKind::Drink;
        const auto& clocks = context.clocks;
        const auto& until = food ? clocks.food : drink ? clocks.drink : clocks.alcohol;
        const auto profile = ProfileFor(kind, params, context.warm_sip);
        const float hours = until ? HotHoursLeft(RenewHotUntil(*until, clocks.now, profile.hours, profile.cap), clocks.now) : 0.0f;
        const bool lasting = hours > 0.0f && profile.warmth > 0.0f;
        const bool immediate = params.comida_impulso_ligado && ImpulseMagnitude(kind, params, context.trail_cook) > 0.0f;
        if (!lasting && !immediate) {
            return {};
        }
        std::string line(FoodCard::kPrefix);
        if (immediate) {
            const float after = AfterFoodImpulse(context.body, kind, false, context.difficulty, params, context.trail_cook);
            line += std::format("{:+.3g} body warmth now", after - context.body);
            if (food && Positive(context.trail_cook) > 0.0f) {
                line += " (Trail Cook)";
            }
        }
        if (lasting) {
            const float existing_food = HotHoursLeft(clocks.food.value_or(0.0f), clocks.now) > 0.0f
                ? ProfileFor(HotKind::Food, params).warmth : 0.0f;
            const bool drink_running = HotHoursLeft(clocks.drink.value_or(0.0f), clocks.now) > 0.0f;
            const auto capped = LimitHotHeat(food ? profile.warmth : existing_food, food ? 0.0f : profile.warmth, context.cold_room);
            const float here = food ? capped.food : !drink && drink_running ? 0.0f : capped.drink;
            if (immediate) {
                line += "; ";
            }
            line += kind == HotKind::Alcohol ? "alcohol cold relief " : "cold relief ";
            if (here < profile.warmth) {
                line += std::format("{:+.3g} here, up to ", here);
            }
            line += std::format("{:+.3g} for {:.3g} game h", profile.warmth, hours);
            if (drink && Positive(context.warm_sip) > 0.0f) {
                line += " (Warm Sip)";
            }
        }
        line += '.';
        return line;
    }

    std::string WarmInsideText(float food_hours_left, float drink_hours_left, std::optional<float> warming_now, bool counts,
        float alcohol_hours_left)
    {
        const bool food = Positive(food_hours_left) > 0.0f;
        const bool drink = Positive(drink_hours_left) > 0.0f;
        const bool alcohol = !drink && Positive(alcohol_hours_left) > 0.0f;
        if (!food && !drink && !alcohol) {
            return {};
        }
        // The native Active Effect exposes the duration in player time.
        // Only name the sources here so the tooltip has a single countdown.
        std::string text = food ? "Hot food" : "";
        if (drink) {
            text += food ? " and hot drink" : "Hot drink";
        } else if (alcohol) {
            text += food ? " and alcohol warmth" : "Alcohol warmth";
        }
        text += '.';
        if (!counts) {
            text += " It does nothing at this difficulty.";
        } else if (warming_now) {
            if (Positive(*warming_now) >= 0.5f) {
                text += std::format(" Warming you from the inside by {}.", std::lround(Positive(*warming_now)));
            } else {
                text += " It only eases the cold, and you are not cold now.";
            }
        }
        return text;
    }

    float WarmInsideDisplaySeconds(float hours_left, float timescale)
    {
        const float hours = Positive(hours_left);
        const float scale = Positive(timescale);
        const double seconds = static_cast<double>(hours) * 3600.0 / (scale > 0.0f ? scale : 20.0f);
        return static_cast<float>(std::min(seconds, 2147483647.0));
    }
}
