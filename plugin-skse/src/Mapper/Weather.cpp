#include "Mapper/Weather.h"

#include <cmath>

namespace Longwinter::Mapper
{
    WeatherFall FallOf(const WeatherSample& weather)
    {
        WeatherFall fall;
        if (!weather.present) {
            return fall;
        }
        fall.snow = (weather.flags & kWeatherSnow) != 0;
        const bool rain_particles = weather.has_particles && weather.particle_rain &&
                                    std::isfinite(weather.particle_density) &&
                                    weather.particle_density >= kRainParticleMinDensity;
        fall.rain = !fall.snow && ((weather.flags & kWeatherRainy) != 0 || rain_particles);
        return fall;
    }

    const char* ToString(FallSource source)
    {
        switch (source) {
        case FallSource::None:
            return "none";
        case FallSource::Current:
            return "current";
        case FallSource::Last:
            return "last";
        case FallSource::Both:
            return "both";
        }
        return "none";
    }

    Precipitation ReadPrecipitation(const WeatherSample& current, const WeatherSample& last, float current_pct)
    {
        Precipitation out;
        out.pleasant = current.present && (current.flags & kWeatherPleasant) != 0;

        float pct = std::isfinite(current_pct) ? current_pct : 1.0f;
        pct = pct < 0.0f ? 0.0f : (pct > 1.0f ? 1.0f : pct);
        const bool transition = pct < 1.0f && last.present && last.form_id != current.form_id;

        bool from_current = false;
        bool from_last = false;
        const WeatherFall now = FallOf(current);
        if (now.rain || now.snow) {
            from_current = !transition || pct >= current.begin_fade_in;
        }
        if (transition) {
            const WeatherFall before = FallOf(last);
            if ((before.rain || before.snow) && pct < last.end_fade_out) {
                from_last = true;
                out.rain = out.rain || before.rain;
                out.snow = out.snow || before.snow;
            }
        }
        if (from_current) {
            out.rain = out.rain || now.rain;
            out.snow = out.snow || now.snow;
        }
        out.source = from_current && from_last ? FallSource::Both
                     : from_current            ? FallSource::Current
                     : from_last               ? FallSource::Last
                                               : FallSource::None;
        return out;
    }
}
