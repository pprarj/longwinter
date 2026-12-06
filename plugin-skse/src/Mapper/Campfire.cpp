#include "Mapper/Campfire.h"

#include "Mapper/MapperTypes.h"

#include <algorithm>
#include <cmath>

namespace Longwinter::Mapper
{
    namespace
    {
        int CeilNonNegative(float value)
        {
            if (!std::isfinite(value) || value <= 0.0f) {
                return 0;
            }
            return static_cast<int>(std::ceil(value));
        }

        // Hours of a parameter; junk or negative is 0, which means never.
        float Hours(float value)
        {
            return (std::isfinite(value) && value > 0.0f) ? value : 0.0f;
        }

        float BurnHours(const MapperParams& params)
        {
            return Hours(params.fogueira_queima_horas);
        }

        float GoneHours(const MapperParams& params)
        {
            return Hours(params.fogueira_some_dias) * 24.0f;
        }
    }

    int FirewoodCarried(const std::vector<FirewoodHolding>& held)
    {
        int total = 0;
        for (const auto& h : held) {
            total += (std::max)(0, h.count);
        }
        return total;
    }

    std::vector<FirewoodHolding> TakeFirewood(const std::vector<FirewoodHolding>& held, int need)
    {
        std::vector<FirewoodHolding> out;
        if (need <= 0 || FirewoodCarried(held) < need) {
            return out;
        }
        std::vector<FirewoodHolding> ordered = held;
        std::stable_sort(ordered.begin(), ordered.end(),
            [](const FirewoodHolding& a, const FirewoodHolding& b) { return a.holder < b.holder; });
        int left = need;
        for (const auto& h : ordered) {
            if (left <= 0) {
                break;
            }
            const int take = (std::min)(left, (std::max)(0, h.count));
            if (take > 0) {
                out.push_back({ h.holder, take });
                left -= take;
            }
        }
        return out;
    }

    int CampfireBuildFirewood(const MapperParams& params)
    {
        return CeilNonNegative(params.fogueira_lenha);
    }

    int CampfireLightFirewood(const MapperParams& params)
    {
        return CeilNonNegative(params.fogueira_lenha_acender);
    }

    const char* ToString(CampfireEvent event)
    {
        switch (event) {
        case CampfireEvent::None: return "none";
        case CampfireEvent::BurnedOut: return "burned_out";
        case CampfireEvent::Expired: return "expired";
        }
        return "?";
    }

    CampfireStep StepCampfire(const CampfireState& state, float now_hours, const MapperParams& params)
    {
        CampfireStep step;
        step.state = state;
        if (!std::isfinite(now_hours) || !std::isfinite(state.since_hours)) {
            return step;
        }
        if (step.state.lit) {
            const float burn = BurnHours(params);
            if (burn <= 0.0f || now_hours < step.state.since_hours + burn) {
                return step;
            }
            step.burned_out = true;
            step.state.lit = false;
            step.state.since_hours = state.since_hours + burn;
        }
        const float gone = GoneHours(params);
        if (gone > 0.0f && now_hours >= step.state.since_hours + gone) {
            step.expired = true;
        }
        return step;
    }

    float CampfireHoursLeft(const CampfireState& state, float now_hours, const MapperParams& params)
    {
        const float span = state.lit ? BurnHours(params) : GoneHours(params);
        if (span <= 0.0f || !std::isfinite(now_hours) || !std::isfinite(state.since_hours)) {
            return -1.0f;
        }
        return (std::max)(0.0f, state.since_hours + span - now_hours);
    }

    const char* ToString(CampfireChoice choice)
    {
        switch (choice) {
        case CampfireChoice::Light: return "light";
        case CampfireChoice::Douse: return "douse";
        case CampfireChoice::TakeApart: return "take_apart";
        case CampfireChoice::TakePot: return "take_pot";
        case CampfireChoice::Leave: return "leave";
        }
        return "?";
    }

    CampfireChoice CampfireChoiceFromButton(bool lit, int button)
    {
        switch (button) {
        case 0: return lit ? CampfireChoice::Douse : CampfireChoice::Light;
        case 1: return CampfireChoice::TakeApart;
        default: return CampfireChoice::Leave;
        }
    }

    CampfireChoice CampfireChoiceFromButton(bool lit, int button, bool has_pot)
    {
        if (has_pot && button == 2) {
            return CampfireChoice::TakePot;
        }
        return CampfireChoiceFromButton(lit, has_pot && button == 3 ? 2 : button);
    }

    CampfireSlotPick PickCampfireSlot(const std::vector<CampfireSlotView>& slots)
    {
        CampfireSlotPick pick;
        for (std::size_t i = 0; i < slots.size(); ++i) {
            if (!slots[i].used) {
                pick.index = static_cast<int>(i);
                return pick;
            }
        }
        // All in use: the oldest of the unlit ones, else the oldest lit one.
        for (const bool lit : { false, true }) {
            float oldest = 0.0f;
            for (std::size_t i = 0; i < slots.size(); ++i) {
                if (slots[i].lit != lit) {
                    continue;
                }
                const float since = std::isfinite(slots[i].since_hours) ? slots[i].since_hours : -1.0e30f;
                if (pick.index < 0 || since < oldest) {
                    pick.index = static_cast<int>(i);
                    oldest = since;
                }
            }
            if (pick.index >= 0) {
                pick.evicts = true;
                return pick;
            }
        }
        return pick;
    }

    std::optional<NearbyFire> FireForPot(const std::vector<NearbyFire>& fires, const MapperParams& params)
    {
        const float radius = params.fogueira_panela_raio_metros;
        if (!std::isfinite(radius) || radius < 0.0f) {
            return std::nullopt;
        }
        const float limit = radius * kUnitsPerMeter;
        std::optional<NearbyFire> best;
        for (const auto& fire : fires) {
            if (!std::isfinite(fire.distance_units) || std::abs(fire.distance_units) > limit) {
                continue;
            }
            if (!best || std::abs(fire.distance_units) < std::abs(best->distance_units)) {
                best = fire;
            }
        }
        return best;
    }
}
