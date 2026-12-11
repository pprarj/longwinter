#pragma once

// Body.h
// Longwinter - Mapper (Fase 2)
//
// O que vem do proprio ator: umidade (estado que a Fase 2 mantem entre
// tiques), atividade, raca e forma.

#include "Engine/Thermal/ThermalParams.h"
#include "Engine/Thermal/ThermalTypes.h"
#include "Mapper/MapperParams.h"

#include <string_view>

namespace Longwinter::Mapper
{
    // O que molha ou seca o ator neste tique.
    struct WetnessEnvironment
    {
        bool swimming = false;
        bool exposed_rain = false; // exterior E chovendo
        bool exposed_snow = false; // exterior E nevando
        float heat_received = 0.0f; // soma das fontes proximas, ja com queda
        // O abrigo (Fase 3a, D031): quanto da chuva e da neve ele barra
        // [0,1], e quanto seca por si, por segundo - somado ao da roupa.
        float rain_block = 0.0f;
        float snow_block = 0.0f;
        float shelter_dry = 0.0f;
        bool is_interior = false;
        // D160 (M1): a clear day on the clothing - exterior, out of any
        // shelter. The Assemble fills it false inside a shelter.
        bool sunny_day = false;
        // D160 (M1): windSpeed 0..1 on the clothing's surface; 0 indoors and
        // inside a shelter (the Assemble fills it so).
        float wind_speed = 0.0f;
        // D157: the place temperature the actor is in (after the shelter and
        // the water). Colder than secar_frio_inicio, drying slows down,
        // unless the actor is near heat. 0 = no slow-down.
        float ambient_temp = 0.0f;
        // D160 (M4): the air temperature of the place - the climate's base
        // with the night, before the weather terms - for the snow.
        float air_temp = 0.0f;
        // D114/D160: the skin spell's spare heat, which dries as heat does
        // but is not a heat source for "near heat".
        float magic_heat = 0.0f;
        // D160: the one "near heat" line, [Modelo] fMolhadoCalorLimiar
        // (ThermalParams::molhado_calor_limiar). The Assemble copies it.
        float near_heat_line = Engine::Thermal::ThermalParams{}.molhado_calor_limiar;
        // D184: how deep the standing water is at the actor, in meters (the
        // water's surface over the feet; 0 = none). Swimming is the flag above.
        float water_depth_m = 0.0f;
        // D286: the share of the wetting Rainward stops [0,1] - rain, snow
        // and standing water; a swim still soaks at once.
        float ward = 0.0f;
        float rainwise = 0.0f; // fraction of rain reaching covered clothing
        float own_fire_heat = 0.0f;
        float dry_gear = 0.0f; // extra drying fraction on the own fire's heat
    };

    // D184: the bands of standing water on the body.
    enum class WaterBand
    {
        Nenhuma,
        Pes,
        Pernas,
        Tronco,
        Cabeca
    };

    const char* ToString(WaterBand band);
    WaterBand WaterBandOf(float depth_m, const MapperParams& params);

    // D157: the drying multiplier from the cold, in [secar_frio_minimo, 1].
    // 1 from secar_frio_inicio up and near heat (heat above
    // `near_heat_line`); secar_frio_minimo from secar_frio_pleno down;
    // linear between.
    float ColdDryingFactor(float ambient_temp, float heat_received, const MapperParams& params,
        float near_heat_line = Engine::Thermal::ThermalParams{}.molhado_calor_limiar);

    // D160 (M4): how much of molhar_neve falling snow wets, in
    // [neve_seca_fator, 1], by the air temperature.
    float SnowWetFactor(float air_temp, const MapperParams& params);

    // D160: one tick of the clothing's water, every term apart (the dump and
    // the scenarios read them). Rates are wetness per second.
    struct WetnessStep
    {
        float wetness = 0.0f;   // after the tick, [0,1]
        float wetting = 0.0f;   // rain or snow reaching the clothing
        float drying = 0.0f;    // every drying term together
        float dry_air = 0.0f;   // base x air x wind x sun x brake x the air's own
        float dry_heat = 0.0f;  // from the heat received and the skin's spare
        float dry_shelter = 0.0f; // the shelter's own
        float dry_sun = 0.0f;   // the part of dry_air the sun added
        float dry_base = 0.0f;  // the base rate: secar x brake x the air's own
        float dry_still = 0.0f; // dry_base x f_ar: the air with no wind and no sun
        float dry_wind = 0.0f;  // the part of dry_air the wind added
        float air_factor = 1.0f;  // f_ar used for the air's drying (1 near heat)
        float wind_factor = 1.0f; // f_vento
        float sun_factor = 1.0f;  // f_sol
        float snow_factor = 1.0f; // SnowWetFactor, 1 without snow
        // M2: the drying the body pays for - the air's, at the air's own
        // temperature (no near-heat lift), without the sun; and the shelter's
        // own the same way. 0 when there was no water to dry.
        float evaporation = 0.0f;
        // D184: the standing water's band, and the rate it wet at this tick
        // (0 out of the water, or once at the band's ceiling).
        WaterBand water_band = WaterBand::Nenhuma;
        float water_wetting = 0.0f;
        // D264: drying there was, held to zero because the clothing was being
        // wet this tick.
        bool drying_held = false;
        // D286: wetness per second Rainward kept off (rain or snow).
        float ward_stopped = 0.0f;
        float rainwise_stopped = 0.0f;
        float dry_gear_added = 0.0f;
    };

    // D160 (M1, M3, M4): one step of the wetness [0,1]. Swimming soaks at
    // once. Otherwise wetting and drying run together as one balance per
    // tick: wetting = the rain (or the snow, by the air temperature) that
    // neither the sealing nor the shelter stops; drying = secar x f_ar x
    // f_vento x f_sol x brake x the air's own, plus the heat received's own
    // drying, plus the shelter's. The sealing brakes the drying (N-3).
    // D184: in standing water the clothing rises at the band's rate up to the
    // band's ceiling, and the balance does not take it below the ceiling.
    WetnessStep StepWetnessDetailed(float previous, float sealing, const WetnessEnvironment& env, float delta_seconds, const MapperParams& params);

    // StepWetnessDetailed(...).wetness.
    float StepWetness(float previous, float sealing, const WetnessEnvironment& env, float delta_seconds, const MapperParams& params);

    // D337: the share of the wetness that came from the water, [0,1], after
    // `step`. Swimming makes it all water; water wetting (standing water)
    // adds its part of the rise; rain or snow adds the rest; drying takes
    // from both alike, so the share holds while the clothing dries.
    float StepWaterShare(float previous_share, float previous_wetness, const WetnessStep& step, bool swimming);

    // D337: the weight on the wetness: the water's share reaches the body
    // whole, the rest by `air_weight` (the mild region's weight, D166).
    float WaterWetWeight(float water_share, float air_weight);

    // D337: how much of the water's share counts whole at `place_ambient`,
    // [0,1]: 0 at agua_inteira_inicio and warmer, 1 at agua_inteira_plena.
    float ColdWaterFactor(float place_ambient, const MapperParams& params);

    // D160: the named levels of the clothing's water. Dry is 0; damp, wet
    // and soaked from nivel_umido, nivel_molhado, nivel_encharcado.
    enum class WetnessLevel
    {
        Seco,
        Umido,
        Molhado,
        Encharcado
    };

    const char* ToString(WetnessLevel level);
    WetnessLevel WetnessLevelOf(float wetness, const MapperParams& params);

    // What the player is told, and the level now announced. A message when
    // the level worsens, and when the clothing is dry (0) after a level was
    // announced. Going down is silent and waits nivel_histerese under the
    // line; while there is water it stops at damp. nullptr = say nothing.
    struct WetnessNotice
    {
        WetnessLevel announced = WetnessLevel::Seco;
        const char* message = nullptr;
    };

    WetnessNotice StepWetnessNotice(WetnessLevel announced, float wetness, const MapperParams& params);

    struct ActivityState
    {
        bool sprinting = false;
        bool running = false;
        bool swimming = false;
        bool in_combat = false;
    };

    // Um termo so (o nucleo le "atividade" como aquecimento no frio e
    // atrapalho no calor). O maior dos que valem, nao a soma.
    float MapActivity(const ActivityState& state, const MapperParams& params);

    // A raca jogavel pelo EditorID da raca (TESRace mantem EDID em runtime).
    // Variantes de vampiro contam como a raca base: "NordRaceVampire" = Nord.
    Engine::Thermal::PlayableRace MapRace(std::string_view race_editor_id);

    // A forma (Q40). Lobisomem e lorde vampiro pela raca de besta; vampiro
    // comum pela keyword Vampire (M7) - quem le a keyword e o leitor.
    Engine::Thermal::ActorForm MapForm(std::string_view race_editor_id, bool has_vampire_keyword);
}
