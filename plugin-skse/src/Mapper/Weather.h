#pragma once

// Weather.h
// Longwinter - Mapper (D179)
//
// Is rain or snow falling on the player? Pure: the runtime copies what the
// current and the previous weather records carry and the sky's transition
// progress; this decides.
//
// Why not just the classification flag: weather mods do not always mark a
// raining weather as Rainy. Measured on the DEV load order (241 WTHR
// winners, NAT, Cathedral and Helios active): RainCloudy_DLC2 wins as Cloudy
// with the vanilla rain particles, and 13 weathers in all carry
// precipitation particles without the Rainy or Snow flag. The particle
// record (SPGD) says Rain or Snow, but its "Snow" type is also dust, fog, ash
// and stardust, so snow stays on the flag; rain takes the flag or a rain
// particle that is not the near-empty atmosphere placeholder (density 1 in
// NAT's NAT_RainParticlesDummy, against 2 to 15 in every real rain).

#include <cstdint>

namespace Longwinter::Mapper
{
    // TESWeather DATA flags, as the record stores them.
    inline constexpr std::uint8_t kWeatherPleasant = 1u << 0;
    inline constexpr std::uint8_t kWeatherCloudy = 1u << 1;
    inline constexpr std::uint8_t kWeatherRainy = 1u << 2;
    inline constexpr std::uint8_t kWeatherSnow = 1u << 3;

    // Rain particles at or above this density are rain; below, a placeholder.
    inline constexpr float kRainParticleMinDensity = 2.0f;

    // One weather record as the reader sees it.
    struct WeatherSample
    {
        bool present = false;
        std::uint32_t form_id = 0;
        std::uint8_t flags = 0;
        bool has_particles = false;   // MNAM points at a particle record
        bool particle_rain = false;   // that record's type is Rain
        float particle_density = 0.0f;
        float begin_fade_in = 0.0f;   // 0..1 of the transition (DATA, /255)
        float end_fade_out = 0.0f;    // 0..1 of the transition (DATA, /255)
    };

    // What one weather drops, by itself.
    struct WeatherFall
    {
        bool rain = false;
        bool snow = false;
    };

    WeatherFall FallOf(const WeatherSample& weather);

    enum class FallSource
    {
        None,
        Current,
        Last,
        Both
    };

    const char* ToString(FallSource source);

    struct Precipitation
    {
        bool rain = false;
        bool snow = false;
        bool pleasant = false; // the current weather's flag, as before
        FallSource source = FallSource::None;
    };

    // During a transition (current_pct < 1) the incoming weather drops once
    // the progress reaches its begin_fade_in, and the outgoing one keeps
    // dropping until the progress reaches its end_fade_out. Outside a
    // transition only the current weather counts.
    Precipitation ReadPrecipitation(const WeatherSample& current, const WeatherSample& last, float current_pct);
}
