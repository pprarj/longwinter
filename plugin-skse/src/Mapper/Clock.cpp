#include "Mapper/Clock.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Longwinter::Mapper
{
    ClockReading GateByClock(float real_seconds, float hours_before, float hours_now, float timescale)
    {
        ClockReading out;
        const float real = (std::isfinite(real_seconds) && real_seconds > 0.0f) ? real_seconds : 0.0f;
        out.model_seconds = real;
        if (!std::isfinite(hours_before) || !std::isfinite(hours_now) || !std::isfinite(timescale) || timescale <= 0.0f) {
            return out;
        }
        // The hours passed are a float: far into a game a small advance
        // rounds to nothing. Only judge when the advance expected over this
        // tick is several steps of the float at this magnitude.
        const float magnitude = std::fabs(hours_now);
        const float step = std::nextafter(magnitude, std::numeric_limits<float>::infinity()) - magnitude;
        const float expected_hours = real * timescale / 3600.0f;
        if (!(expected_hours >= 4.0f * step)) {
            return out;
        }
        out.measurable = true;
        if (hours_now - hours_before <= 0.0f) {
            out.held = true;
            out.model_seconds = 0.0f;
        }
        return out;
    }

    float ThermalRecoveryTime(float elapsed, float eligible, float hours_before, float hours_now, float timescale)
    {
        if (!(std::isfinite(elapsed) && elapsed > 0.0f && std::isfinite(eligible) && eligible > 0.0f &&
                std::isfinite(hours_before) && std::isfinite(hours_now) && std::isfinite(timescale) && timescale > 0.0f)) {
            return 0.0f;
        }
        const float expected = elapsed * timescale / 3600.0f;
        const float actual = hours_now - hours_before;
        const float magnitude = std::max(std::fabs(hours_before), std::fabs(hours_now));
        const float step = std::nextafter(magnitude, std::numeric_limits<float>::infinity()) - magnitude;
        if (!std::isfinite(expected) || !std::isfinite(step) || actual < 0.0f ||
            (actual == 0.0f && expected >= 4.0f * step) || actual > 2.0f * expected + 2.0f * step) {
            return 0.0f;
        }
        return std::min(elapsed, eligible);
    }
}
