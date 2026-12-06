// test_fase10_umidade.cpp
// D160 - the wetness rebuilt on one principle: water in the clothing comes in
// with precipitation and water, leaves by evaporation, and evaporating costs
// the body heat. M1 one drying rate, M2 drying costs heat (in the target),
// M3 wetting and drying as one balance, M4 snow by the air temperature.
// Bench scenarios S1-S6 (24 game hours each, bounded output) and the edges of
// every factor. The scenario table is also printed, for the MEDIDO.

#include "TestFramework.h"

#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/Body.h"
#include "Mapper/Camp.h"
#include "Mapper/CellClimate.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

using namespace Longwinter::Engine::Thermal;
using namespace Longwinter::Mapper;

namespace
{
    constexpr float kDt = 3.0f;
    constexpr float kDay = 24.0f * 3600.0f / 20.0f; // 24 game hours at timescale 20, in real seconds
    constexpr float kDawnstarClear = -22.8f;         // D156: out of the water on the Dawnstar coast
    constexpr float kVentoMax = 75.0f;               // MapperParams::vento_max

    // A dressed traveller: a hide-like set.
    ThermalInput Traveller(float ambient, float wind_speed)
    {
        ThermalInput in;
        in.ambient_temp = ambient;
        in.wind_raw = -wind_speed * kVentoMax;
        in.clothing_insulation = 40.0f;
        in.clothing_sealing = 0.40f;
        return in;
    }

    struct Scenario
    {
        const char* name = "";
        ThermalInput in;
        WetnessEnvironment env;
        float wet0 = 0.0f;
        float body0 = 0.0f;
    };

    struct Result
    {
        int ticks = 0;
        int held = 0;            // ticks the D156 hold kept the body from warming
        float t_line = -1.0f;    // seconds until the wetness fell under molhado_sem_recuperar
        float t_dry = -1.0f;     // seconds until the wetness reached 0
        float t_soaked = -1.0f;  // seconds until the wetness reached 0.9 (wetting scenarios)
        float body_5min = 0.0f;
        float body_15min = 0.0f;
        float body_end = 0.0f;
        float body_min = 1e9f;
        float body_max_wet = -1e9f; // highest body while still at or above the line
        float wet_10min = 0.0f;
        float wet_end = 0.0f;
        float first_wetting = 0.0f;
        float first_drying = 0.0f;
        float first_cost = 0.0f;
        bool bounded = true;
    };

    Result Run(Scenario s, const MapperParams& mp, const ThermalParams& tp, float seconds = kDay)
    {
        Result r;
        s.env.heat_received = SumHeatSources(s.in.heat_sources, tp);
        s.env.ambient_temp = s.in.ambient_temp;
        s.env.near_heat_line = tp.molhado_calor_limiar;
        float wet = s.wet0;
        s.in.prev_body_temp = s.body0;
        const int n = static_cast<int>(seconds / kDt);
        for (int i = 0; i < n; ++i) {
            const WetnessStep step = StepWetnessDetailed(wet, s.in.clothing_sealing, s.env, kDt, mp);
            s.in.wetness = step.wetness;
            s.in.evaporation = step.evaporation;
            s.in.delta_seconds = kDt;
            const ThermalOutput out = Tick(s.in, tp);
            if (i == 0) {
                r.first_wetting = step.wetting;
                r.first_drying = step.drying;
                r.first_cost = out.evaporative_cost;
            }
            r.held += out.wet_cold_held ? 1 : 0;
            const float t = (i + 1) * kDt;
            if (r.t_line < 0.0f && step.wetness < tp.molhado_sem_recuperar) {
                r.t_line = t;
            }
            if (r.t_dry < 0.0f && step.wetness <= 0.0f) {
                r.t_dry = t;
            }
            if (r.t_soaked < 0.0f && step.wetness >= 0.9f) {
                r.t_soaked = t;
            }
            if (step.wetness >= tp.molhado_sem_recuperar) {
                r.body_max_wet = std::max(r.body_max_wet, out.body_temp);
            }
            r.body_min = std::min(r.body_min, out.body_temp);
            if (std::abs(t - 300.0f) < kDt * 0.5f) {
                r.body_5min = out.body_temp;
            }
            if (std::abs(t - 900.0f) < kDt * 0.5f) {
                r.body_15min = out.body_temp;
            }
            if (std::abs(t - 600.0f) < kDt * 0.5f) {
                r.wet_10min = step.wetness;
            }
            if (!std::isfinite(out.body_temp) || out.body_temp < -100.0f || out.body_temp > 100.0f || !std::isfinite(step.wetness)
                || step.wetness < 0.0f || step.wetness > 1.0f || !std::isfinite(out.evaporative_cost)) {
                r.bounded = false;
            }
            s.in.prev_body_temp = out.body_temp;
            s.in.prev_exposure_debt = out.exposure_debt;
            s.in.prev_frostbite_marker = out.frostbite_marker;
            wet = step.wetness;
            ++r.ticks;
        }
        r.body_end = s.in.prev_body_temp;
        r.wet_end = wet;
        return r;
    }

    // S1: out of the water in the cold, firm weather, no heat.
    Scenario S1()
    {
        Scenario s;
        s.name = "S1 out of the water, cold, firm, no heat";
        s.in = Traveller(kDawnstarClear, 0.2f);
        s.env.wind_speed = 0.2f;
        s.wet0 = 1.0f;
        s.body0 = -60.0f;
        return s;
    }

    // S2 = S1 with a strong wind.
    Scenario S2()
    {
        Scenario s = S1();
        s.name = "S2 = S1 with strong wind";
        s.in.wind_raw = -0.7f * kVentoMax;
        s.env.wind_speed = 0.7f;
        return s;
    }

    // S3 = S1 with a large fire at 1 m.
    Scenario S3()
    {
        Scenario s = S1();
        s.name = "S3 = S1 with a large fire at 1 m";
        s.in.heat_sources = { { 60.0f, 1.0f } };
        return s;
    }

    // S4a: rain under a Forrada tent (the special grade's floor, wind 0 inside),
    // a large fire at 1 m. The Forrada lets the rain in (D031).
    Scenario S4a()
    {
        Scenario s;
        s.name = "S4a rain under Forrada, large fire at 1 m";
        s.in = Traveller(-37.0f, 0.0f);
        s.in.heat_sources = { { 60.0f, 1.0f } };
        s.env.exposed_rain = true;
        s.env.rain_block = 0.0f;
        s.env.snow_block = 1.0f;
        s.env.shelter_dry = 0.002f;
        s.wet0 = 1.0f;
        s.body0 = -40.0f;
        return s;
    }

    // S4b: rain in the open, a small fire at 1 m.
    Scenario S4b()
    {
        Scenario s;
        s.name = "S4b rain in the open, small fire at 1 m";
        s.in = Traveller(-28.0f, 0.3f);
        s.in.heat_sources = { { 25.0f, 1.0f } };
        s.env.exposed_rain = true;
        s.env.wind_speed = 0.3f;
        s.wet0 = 0.0f;
        s.body0 = 0.0f;
        return s;
    }

    // S5a: snow in extreme cold (Winterhold: air 10 - 59.74 * 0.99).
    Scenario S5a()
    {
        Scenario s;
        s.name = "S5a snow in extreme cold";
        s.in = Traveller(-75.0f, 0.5f);
        s.env.exposed_snow = true;
        s.env.air_temp = -49.0f;
        s.env.wind_speed = 0.5f;
        s.wet0 = 0.0f;
        s.body0 = 0.0f;
        return s;
    }

    // S5b: snow near freezing.
    Scenario S5b()
    {
        Scenario s = S5a();
        s.name = "S5b snow near freezing";
        s.in = Traveller(-55.0f, 0.3f);
        s.env.air_temp = -2.0f;
        s.env.wind_speed = 0.3f;
        return s;
    }

    // S6: a cold interior, no fire. The wind is set on purpose: indoors it
    // must not count.
    Scenario S6()
    {
        Scenario s;
        s.name = "S6 cold interior, no fire";
        s.in = Traveller(-15.0f, 0.0f);
        s.env.is_interior = true;
        s.env.wind_speed = 0.7f;
        s.wet0 = 1.0f;
        s.body0 = -30.0f;
        return s;
    }

    // The mild reference for S6: a calm, firm day in mild air, outside.
    Scenario MildCalm()
    {
        Scenario s;
        s.name = "mild calm exterior";
        s.in = Traveller(1.0f, 0.0f);
        s.wet0 = 1.0f;
        s.body0 = -30.0f;
        return s;
    }
}

// ---------------------------------------------------------------------------
// Scenarios
// ---------------------------------------------------------------------------

LW_TEST(Umidade_S1_ColdFirmNoHeat_DoesNotRecover)
{
    const MapperParams mp;
    const ThermalParams tp;
    const Result r = Run(S1(), mp, tp);
    LW_CHECK(r.bounded);
    // While wet at or above the line, the body never rises above where it left the water.
    LW_CHECK(r.body_max_wet <= -60.0f + 1e-3f);
    // It does dry, slowly, within the day.
    LW_CHECK(r.t_line > 300.0f);
    LW_CHECK(r.t_dry > 0.0f);
    LW_CHECK(r.first_cost > 0.0f);
}

LW_TEST(Umidade_S2_Wind_CoolsFasterAndDriesFaster)
{
    const MapperParams mp;
    const ThermalParams tp;
    const Result calm = Run(S1(), mp, tp);
    const Result windy = Run(S2(), mp, tp);
    LW_CHECK(windy.bounded);
    LW_CHECK(windy.body_5min < calm.body_5min);
    LW_CHECK(windy.t_line > 0.0f && windy.t_line < calm.t_line);
    LW_CHECK(windy.first_cost > calm.first_cost);
}

LW_TEST(Umidade_S3_LargeFire_DriesFastAndRecovers)
{
    const MapperParams mp;
    const ThermalParams tp;
    const Result cold = Run(S1(), mp, tp);
    const Result fire = Run(S3(), mp, tp);
    LW_CHECK(fire.bounded);
    LW_CHECK(fire.t_dry > 0.0f && fire.t_dry <= 180.0f);
    LW_CHECK(fire.t_dry < cold.t_dry / 4.0f);
    LW_CHECK(fire.body_15min > -25.0f);
    LW_CHECK(fire.held < cold.held);
}

LW_TEST(Umidade_S4a_RainUnderForrada_LargeFire_BalanceDries)
{
    // D264: while the rain reaches the clothing the fire warms and does not
    // dry. The D160 balance (the fire wins) is kept behind the switch.
    MapperParams mp;
    const ThermalParams tp;
    const Result r = Run(S4a(), mp, tp);
    LW_CHECK(r.bounded);
    LW_CHECK(r.first_wetting > 0.0f); // the rain does reach the clothing
    LW_CHECK_NEAR(r.first_drying, 0.0f, 1e-9f);
    LW_CHECK(r.t_dry < 0.0f); // never dry in the rain
    mp.molhando_nao_seca = false;
    const Result old = Run(S4a(), mp, tp);
    LW_CHECK(old.first_drying > old.first_wetting); // off: the fire wins
    LW_CHECK(old.t_dry > 0.0f);
}

LW_TEST(Umidade_S4b_RainInTheOpen_SmallFire_BalanceWets)
{
    const MapperParams mp;
    const ThermalParams tp;
    const Result r = Run(S4b(), mp, tp);
    LW_CHECK(r.bounded);
    // D264: the small fire dries nothing while the rain wets; the rain wins.
    LW_CHECK_NEAR(r.first_drying, 0.0f, 1e-9f);
    LW_CHECK(r.first_wetting > r.first_drying);
    LW_CHECK(r.t_soaked > 0.0f && r.t_soaked <= 600.0f);
}

LW_TEST(Umidade_S5a_SnowExtremeCold_BarelyWets)
{
    const MapperParams mp;
    const ThermalParams tp;
    const Result snow = Run(S5a(), mp, tp);
    Scenario rain = S5a();
    rain.env.exposed_snow = false;
    rain.env.exposed_rain = true;
    const Result wet = Run(rain, mp, tp, kDt);
    LW_CHECK(snow.bounded);
    LW_CHECK(snow.first_wetting <= 0.05f * wet.first_wetting);
    // D264: the snow still barely wets, but while it falls nothing dries it,
    // so a whole day in it adds up (0.83 measured, 2026-11-25) - still short
    // of soaked. Off, the D160 snow air dries it as before.
    LW_CHECK(snow.wet_end < 0.9f);
    MapperParams balance = mp;
    balance.molhando_nao_seca = false;
    LW_CHECK(Run(S5a(), balance, tp).wet_end < 0.25f);
}

LW_TEST(Umidade_S5b_SnowNearFreezing_WetsNearTheRainRate)
{
    const MapperParams mp;
    const ThermalParams tp;
    const Result snow = Run(S5b(), mp, tp);
    Scenario rain = S5b();
    rain.env.exposed_snow = false;
    rain.env.exposed_rain = true;
    const Result wet = Run(rain, mp, tp, kDt);
    LW_CHECK(snow.bounded);
    LW_CHECK(snow.first_wetting >= 0.7f * wet.first_wetting);
    LW_CHECK(snow.first_wetting <= wet.first_wetting);
    // D342: the snow stops at its ceiling, under soaked.
    LW_CHECK(snow.t_soaked < 0.0f);
    LW_CHECK(snow.wet_end <= mp.teto_neve_molhado + 1e-4f);
}

LW_TEST(Umidade_S6_ColdInterior_DriesSlowlyWithoutWind)
{
    const MapperParams mp;
    const ThermalParams tp;
    Scenario s = S6();
    s.env.ambient_temp = s.in.ambient_temp;
    const WetnessStep step = StepWetnessDetailed(1.0f, s.in.clothing_sealing, s.env, kDt, mp);
    LW_CHECK_NEAR(step.wind_factor, 1.0, 1e-6);
    LW_CHECK_NEAR(step.sun_factor, 1.0, 1e-6);
    const Result in = Run(S6(), mp, tp);
    const Result mild = Run(MildCalm(), mp, tp);
    LW_CHECK(in.bounded);
    LW_CHECK(in.t_line > 2.0f * mild.t_line);
    LW_CHECK(in.t_dry > 0.0f);
}

// Every scenario: 24 game hours, nothing leaves its bounds.
LW_TEST(Umidade_AllScenarios_24h_Bounded)
{
    const MapperParams mp;
    const ThermalParams tp;
    for (const Scenario& s : { S1(), S2(), S3(), S4a(), S4b(), S5a(), S5b(), S6() }) {
        const Result r = Run(s, mp, tp);
        LW_CHECK(r.bounded);
        LW_CHECK_EQ(r.ticks, static_cast<int>(kDay / kDt));
    }
}

// The measurement table for the MEDIDO: per scenario, the D156 hold count,
// the drying times and the body; and, on the cold scenarios, what each
// older wet term adds on top of the drying cost (each switched off alone).
LW_TEST(Umidade_Medicao_Table)
{
    const MapperParams mp;
    const ThermalParams tp;
    std::printf("  [umidade] scenario | ticks held | t_line s | t_dry s | t_soaked s | body 5m | 15m | end | max_wet | wet 10m | end | wetting | drying | cost\n");
    for (const Scenario& s : { S1(), S2(), S3(), S4a(), S4b(), S5a(), S5b(), S6(), MildCalm() }) {
        const Result r = Run(s, mp, tp);
        std::printf("  [umidade] %s | %d %d | %.0f | %.0f | %.0f | %.1f | %.1f | %.1f | %.1f | %.3f | %.3f | %.5f | %.5f | %.2f\n", s.name,
            r.ticks, r.held, r.t_line, r.t_dry, r.t_soaked, r.body_5min, r.body_15min, r.body_end,
            r.body_max_wet < -1e8f ? 0.0f : r.body_max_wet, r.wet_10min, r.wet_end, r.first_wetting, r.first_drying, r.first_cost);
    }

    struct Variant
    {
        const char* name;
        ThermalParams tp;
    };
    ThermalParams no_cost = tp;
    no_cost.custo_secar_maximo = 0.0f;
    ThermalParams no_agravo = tp;
    no_agravo.agravo_molhado = 0.0f;
    ThermalParams no_bands = tp;
    no_bands.esfriar_agua_gelida = 1.0f;
    no_bands.esfriar_agua_gelida_plena = 1.0f;
    ThermalParams no_shock = tp;
    no_shock.choque_nado = 0.0f;
    ThermalParams no_hold = tp;
    no_hold.molhado_sem_recuperar = 2.0f;
    ThermalParams cost_only = no_hold;
    cost_only.agravo_molhado = 0.0f;
    const Variant variants[] = {
        { "default", tp },
        { "no drying cost", no_cost },
        { "no wet aggravation", no_agravo },
        { "no x3/x6 bands", no_bands },
        { "no swim shock", no_shock },
        { "no D156 hold", no_hold },
        { "no hold, no aggravation", cost_only },
    };
    std::printf("  [umidade-var] scenario | variant | held | body 5m | 15m | end | max_wet\n");
    for (const Scenario& s : { S1(), S2(), S6() }) {
        for (const Variant& v : variants) {
            const Result r = Run(s, mp, v.tp);
            std::printf("  [umidade-var] %s | %s | %d | %.1f | %.1f | %.1f | %.1f\n", s.name, v.name, r.held, r.body_5min,
                r.body_15min, r.body_end, r.body_max_wet < -1e8f ? 0.0f : r.body_max_wet);
        }
    }
    LW_CHECK(true);
}

// ---------------------------------------------------------------------------
// Edges, one factor at a time
// ---------------------------------------------------------------------------

LW_TEST(Umidade_WindFactor_Edges)
{
    const MapperParams mp;
    WetnessEnvironment env;
    env.ambient_temp = 10.0f;
    env.wind_speed = 0.0f;
    LW_CHECK_NEAR(StepWetnessDetailed(0.5f, 0.0f, env, kDt, mp).wind_factor, 1.0, 1e-6);
    env.wind_speed = 1.0f;
    LW_CHECK_NEAR(StepWetnessDetailed(0.5f, 0.0f, env, kDt, mp).wind_factor, 1.0 + mp.secar_vento, 1e-5);
    env.wind_speed = 5.0f; // clamped to 1
    LW_CHECK_NEAR(StepWetnessDetailed(0.5f, 0.0f, env, kDt, mp).wind_factor, 1.0 + mp.secar_vento, 1e-5);
    env.wind_speed = std::numeric_limits<float>::quiet_NaN();
    LW_CHECK_NEAR(StepWetnessDetailed(0.5f, 0.0f, env, kDt, mp).wind_factor, 1.0, 1e-6);
    env.wind_speed = 0.7f;
    env.is_interior = true;
    LW_CHECK_NEAR(StepWetnessDetailed(0.5f, 0.0f, env, kDt, mp).wind_factor, 1.0, 1e-6);
    // More wind dries faster.
    WetnessEnvironment calm;
    calm.ambient_temp = 10.0f;
    WetnessEnvironment windy = calm;
    windy.wind_speed = 0.5f;
    LW_CHECK(StepWetness(0.5f, 0.0f, windy, kDt, mp) < StepWetness(0.5f, 0.0f, calm, kDt, mp));
}

LW_TEST(Umidade_SunFactor_Edges)
{
    const MapperParams mp;
    WetnessEnvironment env;
    env.ambient_temp = 10.0f;
    LW_CHECK_NEAR(StepWetnessDetailed(0.5f, 0.0f, env, kDt, mp).sun_factor, 1.0, 1e-6);
    env.sunny_day = true;
    const WetnessStep sunny = StepWetnessDetailed(0.5f, 0.0f, env, kDt, mp);
    LW_CHECK_NEAR(sunny.sun_factor, 1.0 + mp.secar_sol, 1e-5);
    LW_CHECK(sunny.dry_sun > 0.0f);
    // The sun pays its own: the body's bill is the same with and without it.
    WetnessEnvironment cloudy = env;
    cloudy.sunny_day = false;
    LW_CHECK_NEAR(sunny.evaporation, StepWetnessDetailed(0.5f, 0.0f, cloudy, kDt, mp).evaporation, 1e-9);
    env.is_interior = true;
    LW_CHECK_NEAR(StepWetnessDetailed(0.5f, 0.0f, env, kDt, mp).sun_factor, 1.0, 1e-6);
}

LW_TEST(Umidade_SnowWetFactor_Edges)
{
    const MapperParams mp;
    LW_CHECK_NEAR(SnowWetFactor(10.0f, mp), 1.0, 1e-6);
    LW_CHECK_NEAR(SnowWetFactor(-5.0f, mp), 1.0, 1e-6);
    LW_CHECK_NEAR(SnowWetFactor(-15.0f, mp), 1.0 - 0.5 * (1.0 - 0.02), 1e-5);
    LW_CHECK_NEAR(SnowWetFactor(-25.0f, mp), 0.02, 1e-6);
    LW_CHECK_NEAR(SnowWetFactor(-80.0f, mp), 0.02, 1e-6);
    LW_CHECK_NEAR(SnowWetFactor(std::numeric_limits<float>::quiet_NaN(), mp), 1.0, 1e-6);
    MapperParams bad = mp;
    bad.neve_seca_abaixo = 10.0f; // above the wet line: everything below it is dry
    LW_CHECK_NEAR(SnowWetFactor(-6.0f, bad), 0.02, 1e-6);
    LW_CHECK_NEAR(SnowWetFactor(-4.0f, bad), 1.0, 1e-6);
    bad.neve_seca_fator = std::numeric_limits<float>::quiet_NaN();
    const float f = SnowWetFactor(-1.0f, bad);
    LW_CHECK(std::isfinite(f) && f >= 0.0f && f <= 1.0f);
    // Rain does not read it.
    WetnessEnvironment rain;
    rain.exposed_rain = true;
    rain.air_temp = -80.0f;
    LW_CHECK_NEAR(StepWetnessDetailed(0.0f, 0.0f, rain, kDt, mp).wetting, mp.molhar_chuva, 1e-6);
}

LW_TEST(Umidade_AirFactor_NearHeat_LiftsDryingButNotTheBill)
{
    const MapperParams mp;
    WetnessEnvironment cold;
    cold.ambient_temp = -40.0f;
    WetnessEnvironment fire = cold;
    fire.heat_received = 20.0f;
    const WetnessStep a = StepWetnessDetailed(0.5f, 0.0f, cold, kDt, mp);
    const WetnessStep b = StepWetnessDetailed(0.5f, 0.0f, fire, kDt, mp);
    LW_CHECK_NEAR(a.air_factor, mp.secar_frio_minimo, 1e-6);
    LW_CHECK_NEAR(b.air_factor, 1.0, 1e-6);
    LW_CHECK(b.drying > a.drying);
    // The body's bill does not depend on the heat received.
    LW_CHECK_NEAR(a.evaporation, b.evaporation, 1e-9);
    // The "near heat" line is the one parameter.
    WetnessEnvironment high_line = fire;
    high_line.near_heat_line = 50.0f;
    LW_CHECK_NEAR(StepWetnessDetailed(0.5f, 0.0f, high_line, kDt, mp).air_factor, mp.secar_frio_minimo, 1e-6);
}

LW_TEST(Umidade_HeatTerm_AddsAndMagicCountsAsHeat)
{
    const MapperParams mp;
    WetnessEnvironment env;
    env.ambient_temp = 10.0f;
    const WetnessStep none = StepWetnessDetailed(0.5f, 0.0f, env, kDt, mp);
    env.heat_received = 20.0f;
    const WetnessStep fire = StepWetnessDetailed(0.5f, 0.0f, env, kDt, mp);
    LW_CHECK_NEAR(fire.dry_heat, mp.secar * mp.secar_por_calor * 20.0f, 1e-7);
    LW_CHECK_NEAR(fire.dry_air, none.dry_air, 1e-9);
    env.heat_received = 0.0f;
    env.magic_heat = 20.0f;
    const WetnessStep magic = StepWetnessDetailed(0.5f, 0.0f, env, kDt, mp);
    LW_CHECK_NEAR(magic.dry_heat, fire.dry_heat, 1e-9);
    // Magic is not "near heat": the air is not lifted by it.
    WetnessEnvironment cold = env;
    cold.ambient_temp = -40.0f;
    LW_CHECK_NEAR(StepWetnessDetailed(0.5f, 0.0f, cold, kDt, mp).air_factor, mp.secar_frio_minimo, 1e-6);
}

LW_TEST(Umidade_Balance_WettingAndDryingTogether)
{
    const MapperParams mp;
    WetnessEnvironment env;
    env.exposed_rain = true;
    env.ambient_temp = 10.0f;
    env.heat_received = 30.0f;
    const WetnessStep s = StepWetnessDetailed(0.5f, 0.2f, env, kDt, mp);
    LW_CHECK(s.wetting > 0.0f);
    // D264: getting wet, the fire dries nothing; the balance is the wetting.
    LW_CHECK(s.drying_held);
    LW_CHECK_NEAR(s.drying, 0.0, 1e-9);
    LW_CHECK_NEAR(s.wetness, 0.5f + s.wetting * kDt, 1e-6);
    MapperParams balance = mp;
    balance.molhando_nao_seca = false;
    const WetnessStep b = StepWetnessDetailed(0.5f, 0.2f, env, kDt, balance);
    LW_CHECK(b.drying > 0.0f);
    LW_CHECK_NEAR(b.wetness, 0.5f + (b.wetting - b.drying) * kDt, 1e-6);
    // The rain air dries nothing by itself (fSecarChuvaAr 0) - only the fire.
    LW_CHECK_NEAR(s.dry_air, 0.0, 1e-9);
}

LW_TEST(Umidade_Evaporation_OnlyWithWater_SwimmingSoaks)
{
    const MapperParams mp;
    WetnessEnvironment env;
    env.ambient_temp = 10.0f;
    LW_CHECK_NEAR(StepWetnessDetailed(0.0f, 0.0f, env, kDt, mp).evaporation, 0.0, 1e-9);
    LW_CHECK(StepWetnessDetailed(0.1f, 0.0f, env, kDt, mp).evaporation > 0.0f);
    env.swimming = true;
    const WetnessStep swim = StepWetnessDetailed(0.3f, 0.0f, env, kDt, mp);
    LW_CHECK_NEAR(swim.wetness, 1.0, 1e-6);
    LW_CHECK_NEAR(swim.evaporation, 0.0, 1e-9);
    // Sealing slows the bill as it slows the drying.
    env.swimming = false;
    LW_CHECK(StepWetnessDetailed(0.5f, 1.0f, env, kDt, mp).evaporation < StepWetnessDetailed(0.5f, 0.0f, env, kDt, mp).evaporation);
}

LW_TEST(Umidade_EvaporativeCost_Shape)
{
    const ThermalParams tp;
    LW_CHECK_NEAR(EvaporativeCost(0.0f, tp), 0.0, 1e-9);
    LW_CHECK_NEAR(EvaporativeCost(-1.0f, tp), 0.0, 1e-9);
    LW_CHECK_NEAR(EvaporativeCost(tp.custo_secar_meia / 60.0f, tp), tp.custo_secar_maximo * 0.5, 1e-4);
    LW_CHECK(EvaporativeCost(1.0f, tp) < tp.custo_secar_maximo);
    LW_CHECK(EvaporativeCost(1.0f, tp) > tp.custo_secar_maximo * 0.99f);
    LW_CHECK_NEAR(EvaporativeCost(std::numeric_limits<float>::quiet_NaN(), tp), 0.0, 1e-9);
    ThermalParams zero_half = tp;
    zero_half.custo_secar_meia = 0.0f;
    LW_CHECK_NEAR(EvaporativeCost(0.0001f, zero_half), tp.custo_secar_maximo, 1e-6);
    ThermalParams nan = tp;
    nan.custo_secar_maximo = std::numeric_limits<float>::quiet_NaN();
    LW_CHECK_NEAR(EvaporativeCost(0.001f, nan), 0.0, 1e-9);
}

// Q25: the cost enters the target, like the wind - the body converges to it,
// it never accumulates past it. A huge delta lands on the target, bounded.
LW_TEST(Umidade_Cost_InTheTarget_NotTheAccumulator)
{
    const ThermalParams tp;
    ThermalInput in = Traveller(-60.0f, 0.7f);
    in.wetness = 1.0f;
    in.evaporation = 1.0f; // saturated cost
    in.prev_body_temp = 0.0f;
    in.delta_seconds = tp.tique_segundos * 100000.0f;
    const ThermalOutput settled = Tick(in, tp);
    LW_CHECK(std::isfinite(settled.body_temp));
    LW_CHECK(settled.body_temp >= -100.0f);
    LW_CHECK(settled.evaporative_cost > 0.0f);
    // The same settled body from a second huge step: no drift.
    in.prev_body_temp = settled.body_temp;
    LW_CHECK_NEAR(Tick(in, tp).body_temp, settled.body_temp, 1e-3);
    // And the cost pulls the target down: without it the settled body is warmer.
    ThermalInput dry = in;
    dry.evaporation = 0.0f;
    dry.prev_body_temp = 0.0f;
    dry.wind_raw = 0.0f;
    in.wind_raw = 0.0f;
    in.ambient_temp = 10.0f;
    dry.ambient_temp = 10.0f;
    in.prev_body_temp = 0.0f;
    LW_CHECK(Tick(in, tp).body_temp < Tick(dry, tp).body_temp);
}

LW_TEST(Umidade_Seams_OutputCarriesCostAndSkinWind)
{
    const ThermalParams tp;
    ThermalInput in = Traveller(-20.0f, 0.4f);
    in.wetness = 0.5f;
    in.evaporation = 0.001f;
    const ThermalOutput out = Tick(in, tp);
    LW_CHECK_NEAR(out.evaporative_cost, EvaporativeCost(0.001f, tp), 1e-6);
    LW_CHECK_NEAR(out.skin_wind, in.wind_raw, 1e-6);
}

LW_TEST(Umidade_ColdWaterTerms_AreParameters)
{
    ThermalParams tp;
    ThermalInput in = Traveller(-40.0f, 0.0f);
    in.clothing_insulation = 0.0f;
    in.is_swimming = true;
    in.wetness = 1.0f;
    in.prev_body_temp = 0.0f;
    const float with_shock = Tick(in, tp).body_temp;
    tp.choque_nado = 0.0f;
    tp.esfriar_agua_gelida = 1.0f;
    tp.esfriar_agua_gelida_plena = 1.0f;
    const float without = Tick(in, tp).body_temp;
    LW_CHECK(with_shock < without);
}

// ---------------------------------------------------------------------------
// Etapa B: the place's sun and night (M5), the caps and the coast as
// parameters, the shelter's shade, the adapter's three fields, the levels
// ---------------------------------------------------------------------------

namespace
{
    CellSnapshot ClearDay(float share, float wind)
    {
        CellSnapshot c;
        c.cell_id = 0xB0;
        c.has_region_weather = true;
        c.region_snow_share = share;
        c.weather_pleasant = true;
        c.weather_wind_speed = wind;
        c.game_hour = 12.0f;
        return c;
    }
}

LW_TEST(Umidade_M5_Sun_ClearDay_ShrinksWithTheWind)
{
    const MapperParams mp;
    const float base = mp.exterior_ameno - mp.exterior_amplitude_neve * 0.25f;
    const CellClimate calm = DeriveCellClimate(ClearDay(0.25f, 0.0f), mp);
    LW_CHECK(calm.sunny_day);
    LW_CHECK_NEAR(calm.sun_term, mp.sol_dia, 1e-5);
    LW_CHECK_NEAR(calm.ambient_temp, base + mp.tempo_agradavel + mp.sol_dia, 1e-4);
    LW_CHECK_NEAR(calm.air_temp, base, 1e-4);
    LW_CHECK_NEAR(DeriveCellClimate(ClearDay(0.25f, 0.3f), mp).sun_term, mp.sol_dia * 0.5f, 1e-4);
    LW_CHECK_NEAR(DeriveCellClimate(ClearDay(0.25f, 0.6f), mp).sun_term, 0.0, 1e-6);
    LW_CHECK_NEAR(DeriveCellClimate(ClearDay(0.25f, 0.9f), mp).sun_term, 0.0, 1e-6);
    CellSnapshot cloudy = ClearDay(0.25f, 0.0f);
    cloudy.weather_pleasant = false;
    LW_CHECK_NEAR(DeriveCellClimate(cloudy, mp).sun_term, 0.0, 1e-6);
    CellSnapshot inside = ClearDay(0.25f, 0.0f);
    inside.interior = true;
    const CellClimate in = DeriveCellClimate(inside, mp);
    LW_CHECK_NEAR(in.sun_term, 0.0, 1e-6);
    LW_CHECK_NEAR(in.air_temp, in.ambient_temp, 1e-6);
}

LW_TEST(Umidade_M5_Night_ClearIsColderThanCloudy)
{
    const MapperParams mp;
    const float base = mp.exterior_ameno - mp.exterior_amplitude_neve * 0.25f;
    CellSnapshot clear = ClearDay(0.25f, 0.0f);
    clear.game_hour = 23.0f;
    const CellClimate c = DeriveCellClimate(clear, mp);
    LW_CHECK(c.night && c.night_clear && !c.sunny_day);
    LW_CHECK_NEAR(c.sun_term, 0.0, 1e-6);
    LW_CHECK_NEAR(c.ambient_temp, base + mp.tempo_agradavel + mp.noite_limpa, 1e-4);
    LW_CHECK_NEAR(c.air_temp, base + mp.noite_limpa, 1e-4);
    CellSnapshot cloudy = clear;
    cloudy.weather_pleasant = false;
    const CellClimate n = DeriveCellClimate(cloudy, mp);
    LW_CHECK(n.night && !n.night_clear);
    LW_CHECK_NEAR(n.ambient_temp, base + mp.noite, 1e-4);
    LW_CHECK(c.air_temp < n.air_temp);
}

LW_TEST(Umidade_Caps_AreParameters_WithTheSameShape)
{
    MapperParams mp;
    CellSnapshot rain = ClearDay(0.0f, 0.0f);
    rain.weather_pleasant = false;
    rain.weather_rain = true;
    LW_CHECK_NEAR(DeriveCellClimate(rain, mp).ambient_temp, mp.teto_chuva, 1e-5);
    CellSnapshot snow = rain;
    snow.weather_rain = false;
    snow.weather_snow = true;
    snow.region_snow_share = 0.2f;
    LW_CHECK_NEAR(DeriveCellClimate(snow, mp).ambient_temp, mp.teto_neve, 1e-5);
    mp = MapperParams{};
    mp.teto_chuva = 100.0f;
    mp.teto_neve = 100.0f;
    LW_CHECK_NEAR(DeriveCellClimate(rain, mp).ambient_temp, mp.exterior_ameno + mp.tempo_chuva, 1e-4);
    LW_CHECK_NEAR(DeriveCellClimate(snow, mp).ambient_temp,
        mp.exterior_ameno - mp.exterior_amplitude_neve * 0.2f + mp.tempo_neve, 1e-4);
}

LW_TEST(Umidade_RegionCap_StandsOnItsOwn_AtTheDefaults)
{
    // D161: the region cap no longer waits for the plain one. Defaults only.
    const MapperParams mp;
    auto snowing = [](float share) {
        CellSnapshot c = ClearDay(share, 0.0f);
        c.weather_pleasant = false;
        c.weather_snow = true;
        return c;
    };
    // Share 0.45, by day: the place is about -60 before the caps (above -75).
    const float mid = DeriveCellClimate(snowing(0.45f), mp).ambient_temp;
    LW_CHECK_NEAR(mid, mp.teto_neve_regiao, 1e-5);
    // Share 0.30: the plain cap, as before.
    LW_CHECK_NEAR(DeriveCellClimate(snowing(0.30f), mp).ambient_temp, mp.teto_neve, 1e-5);
    // Share 0.90: colder than the region cap on its own, never raised.
    LW_CHECK(DeriveCellClimate(snowing(0.90f), mp).ambient_temp < mp.teto_neve_regiao - 1.0f);
    // Share 0.45 without snow: no cap at all.
    CellSnapshot dry = ClearDay(0.45f, 0.0f);
    LW_CHECK(DeriveCellClimate(dry, mp).ambient_temp > mp.teto_neve);
}

LW_TEST(Umidade_Shelter_ShadesTheGeneralSun)
{
    const MapperParams mp;
    const CellClimate open = DeriveCellClimate(ClearDay(0.0f, 0.0f), mp);
    LW_CHECK(open.sun_term > 0.0f);
    Shelter tent;
    tent.grade = ShelterGrade::Basica;
    const CellClimate inside = ApplyShelter(open, tent, Difficulty::Intermediario, mp);
    LW_CHECK_NEAR(inside.sun_term, 0.0, 1e-6);
    LW_CHECK(inside.ambient_temp <= open.ambient_temp - open.sun_term + 1e-4f);
}

LW_TEST(Umidade_Assemble_FillsWindSunAndInterior)
{
    const MapperParams mp;
    const ThermalParams tp;
    Harvest h;
    h.cell = ClearDay(0.25f, 0.4f);
    h.race_editor_id = "NordRace";
    ActorThermalState state;
    state.wetness = 0.5f;
    CellTemperatureState cells;
    const Assembled out = Assemble(h, state, cells, 3.0f, mp, tp);
    LW_CHECK_NEAR(out.wet.wind_factor, 1.0 + mp.secar_vento * 0.4, 1e-5);
    LW_CHECK_NEAR(out.wet.sun_factor, 1.0 + mp.secar_sol, 1e-5);
    LW_CHECK(out.input.evaporation > 0.0f);
    LW_CHECK_NEAR(out.input.evaporation, out.wet.evaporation, 1e-9);
    LW_CHECK(out.wet_level == WetnessLevel::Molhado);
    h.cell.interior = true;
    CellTemperatureState cells2;
    const Assembled in = Assemble(h, state, cells2, 3.0f, mp, tp);
    LW_CHECK_NEAR(in.wet.wind_factor, 1.0, 1e-6);
    LW_CHECK_NEAR(in.wet.sun_factor, 1.0, 1e-6);
}

LW_TEST(Umidade_Assemble_WaterMarginOnlyOutside_CoastIsAParameter)
{
    const MapperParams mp;
    const ThermalParams tp;
    Harvest h;
    h.cell.interior = true;
    h.cell.cell_id = 0xB1;
    h.near_water = true;
    h.race_editor_id = "NordRace";
    ActorThermalState state;
    state.wetness = 0.6f;
    CellTemperatureState cells;
    const Assembled in = Assemble(h, state, cells, 3.0f, mp, tp);
    LW_CHECK_NEAR(in.input.ambient_temp, in.cell.ambient_temp, 1e-5);
    // Outside after a swim, the margin still holds the water's cold.
    state.water_share = 1.0f;
    h.cell = ClearDay(0.0f, 0.0f);
    CellTemperatureState cells2;
    const Assembled out = Assemble(h, state, cells2, 3.0f, mp, tp);
    LW_CHECK(out.input.ambient_temp < out.cell.ambient_temp);
    // D192 (was the latitude coast): a mild place on all-snow ground is
    // pulled to the snowy-ground floor; latitude alone does nothing.
    h.near_water = false;
    h.cell.world_y = 40000.0f;
    CellTemperatureState cells3;
    const float mild = Assemble(h, state, cells3, 3.0f, mp, tp).input.ambient_temp;
    LW_CHECK(mild > mp.neve_chao_teto);
    h.cell.has_ground_snow = true;
    h.cell.ground_snow = 1.0f;
    CellTemperatureState cells4;
    LW_CHECK_NEAR(Assemble(h, state, cells4, 3.0f, mp, tp).input.ambient_temp, mp.neve_chao_teto, 1e-3);
}

LW_TEST(Umidade_Levels_AndWhatThePlayerIsTold)
{
    const MapperParams mp;
    LW_CHECK(WetnessLevelOf(0.0f, mp) == WetnessLevel::Seco);
    LW_CHECK(WetnessLevelOf(0.04f, mp) == WetnessLevel::Seco);
    LW_CHECK(WetnessLevelOf(0.05f, mp) == WetnessLevel::Umido);
    LW_CHECK(WetnessLevelOf(0.27f, mp) == WetnessLevel::Molhado);
    LW_CHECK(WetnessLevelOf(0.73f, mp) == WetnessLevel::Encharcado);
    LW_CHECK(WetnessLevelOf(std::numeric_limits<float>::quiet_NaN(), mp) == WetnessLevel::Seco);

    WetnessNotice n = StepWetnessNotice(WetnessLevel::Seco, 0.1f, mp);
    LW_CHECK(n.announced == WetnessLevel::Umido && n.message != nullptr);
    n = StepWetnessNotice(WetnessLevel::Molhado, 0.26f, mp); // inside the hysteresis
    LW_CHECK(n.announced == WetnessLevel::Molhado && n.message == nullptr);
    n = StepWetnessNotice(WetnessLevel::Molhado, 0.23f, mp); // down: silent
    LW_CHECK(n.announced == WetnessLevel::Umido && n.message == nullptr);
    n = StepWetnessNotice(WetnessLevel::Umido, 0.01f, mp);   // still water: stays damp
    LW_CHECK(n.announced == WetnessLevel::Umido && n.message == nullptr);
    n = StepWetnessNotice(WetnessLevel::Umido, 0.0f, mp);    // dry: told
    LW_CHECK(n.announced == WetnessLevel::Seco && n.message != nullptr);
    n = StepWetnessNotice(WetnessLevel::Seco, 0.01f, mp);    // a few flakes: nothing
    LW_CHECK(n.announced == WetnessLevel::Seco && n.message == nullptr);
    n = StepWetnessNotice(WetnessLevel::Seco, 1.0f, mp);     // into the water: soaked at once
    LW_CHECK(n.announced == WetnessLevel::Encharcado && n.message != nullptr);

    // Rain on the open road, then a large fire: four messages, no more -
    // damp, wet, soaked, dry - however the balance wobbles near a line.
    WetnessEnvironment rain;
    rain.exposed_rain = true;
    rain.ambient_temp = 5.0f;
    WetnessEnvironment fire;
    fire.ambient_temp = 5.0f;
    fire.heat_received = 53.0f;
    WetnessLevel announced = WetnessLevel::Seco;
    float wet = 0.0f;
    int messages = 0;
    for (int i = 0; i < 4000; ++i) {
        const WetnessEnvironment& env = i < 200 ? rain : fire;
        wet = StepWetness(wet, 0.2f, env, kDt, mp);
        const WetnessNotice step = StepWetnessNotice(announced, wet, mp);
        messages += step.message ? 1 : 0;
        announced = step.announced;
    }
    LW_CHECK_EQ(messages, 4);
    LW_CHECK(announced == WetnessLevel::Seco);
}
