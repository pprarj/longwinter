#include "Mapper/Body.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace Longwinter::Mapper
{
    using Engine::Thermal::ActorForm;
    using Engine::Thermal::PlayableRace;

    namespace
    {
        float Finite(float value, float fallback)
        {
            return std::isfinite(value) ? value : fallback;
        }

        float Line(float near_heat_line)
        {
            return Finite(near_heat_line, Engine::Thermal::ThermalParams{}.molhado_calor_limiar);
        }
    }

    float ColdDryingFactor(float ambient_temp, float heat_received, const MapperParams& params, float near_heat_line)
    {
        const float heat = std::max(0.0f, Finite(heat_received, 0.0f));
        if (heat > Line(near_heat_line)) {
            return 1.0f;
        }
        const float minimo = std::clamp(Finite(params.secar_frio_minimo, 1.0f), 0.0f, 1.0f);
        const float inicio = Finite(params.secar_frio_inicio, 0.0f);
        const float pleno = Finite(params.secar_frio_pleno, inicio);
        const float ambient = Finite(ambient_temp, inicio);
        if (ambient >= inicio) {
            return 1.0f;
        }
        if (pleno >= inicio || ambient <= pleno) {
            return minimo;
        }
        const float t = (inicio - ambient) / (inicio - pleno);
        return 1.0f - t * (1.0f - minimo);
    }

    float SnowWetFactor(float air_temp, const MapperParams& params)
    {
        const float seca = std::clamp(Finite(params.neve_seca_fator, 1.0f), 0.0f, 1.0f);
        const float umida = Finite(params.neve_umida_acima, 0.0f);
        const float fria = Finite(params.neve_seca_abaixo, umida);
        const float air = Finite(air_temp, umida);
        if (air >= umida) {
            return 1.0f;
        }
        if (fria >= umida || air <= fria) {
            return seca;
        }
        const float t = (umida - air) / (umida - fria);
        return 1.0f - t * (1.0f - seca);
    }

    WetnessStep StepWetnessDetailed(float previous, float sealing, const WetnessEnvironment& env, float delta_seconds, const MapperParams& params)
    {
        WetnessStep out;
        const float prev = std::clamp(Finite(previous, 0.0f), 0.0f, 1.0f);
        const float seal = std::clamp(Finite(sealing, 0.0f), 0.0f, 1.0f);
        const float dt = std::max(0.0f, Finite(delta_seconds, 0.0f));

        if (env.swimming) {
            out.wetness = 1.0f;
            return out;
        }

        const float rain_pass = 1.0f - std::clamp(Finite(env.rain_block, 0.0f), 0.0f, 1.0f);
        const float snow_pass = 1.0f - std::clamp(Finite(env.snow_block, 0.0f), 0.0f, 1.0f);

        // D342: the snow wets up to its ceiling, under soaked.
        const float snow_cap = std::clamp(Finite(params.teto_neve_molhado, 1.0f), 0.0f, 1.0f);
        const bool snow_only = env.exposed_snow && !env.exposed_rain;

        // --- Wetting (M4: the snow by the air temperature) ---
        if (env.exposed_rain) {
            out.wetting = std::max(0.0f, Finite(params.molhar_chuva, 0.0f)) * (1.0f - seal) * rain_pass;
        } else if (env.exposed_snow) {
            out.snow_factor = SnowWetFactor(env.air_temp, params);
            out.wetting = std::max(0.0f, Finite(params.molhar_neve, 0.0f)) * out.snow_factor * (1.0f - seal) * snow_pass;
            if (prev >= snow_cap) {
                out.wetting = 0.0f; // at or over the ceiling (out of a swim): it dries down to it
            }
        }
        // D286: Rainward stops its share of what got through.
        const float ward_pass = 1.0f - std::clamp(Finite(env.ward, 0.0f), 0.0f, 1.0f);
        out.ward_stopped = out.wetting * (1.0f - ward_pass);
        out.wetting *= ward_pass;
        if (env.exposed_rain) {
            out.rainwise_stopped = out.wetting * std::clamp(Finite(env.rainwise, 0.0f), 0.0f, 1.0f);
            out.wetting -= out.rainwise_stopped;
        }

        // --- Drying (M1): one rate, every factor apart ---
        const float base = std::max(0.0f, Finite(params.secar, 0.0f));
        const float brake = std::clamp(1.0f - Finite(params.secar_vedacao_freio, 0.0f) * seal, 0.0f, 1.0f);
        const float fires = std::max(0.0f, Finite(env.heat_received, 0.0f));
        const float magic = std::max(0.0f, Finite(env.magic_heat, 0.0f));

        // The air: its temperature (D157) - lifted to 1 near heat, where the
        // fire warms the air around the clothing; the body pays only the air's
        // own, unlifted.
        const float air_own = ColdDryingFactor(env.ambient_temp, 0.0f, params, env.near_heat_line);
        out.air_factor = ColdDryingFactor(env.ambient_temp, fires, params, env.near_heat_line);

        // The air's own allowance: indoors it barely moves; precipitation that
        // actually reaches the actor saturates it (a shelter that stops the
        // rain leaves the air as it is, as before).
        float air_allows = 1.0f;
        if (env.is_interior) {
            air_allows = std::max(0.0f, Finite(params.secar_interior, 1.0f));
        } else if (env.exposed_rain && rain_pass > 0.01f) {
            air_allows = std::max(0.0f, Finite(params.secar_chuva_ar, 1.0f));
        } else if (env.exposed_snow && snow_pass > 0.01f) {
            air_allows = std::max(0.0f, Finite(params.secar_neve_ar, 1.0f));
        }

        const float wind = env.is_interior ? 0.0f : std::clamp(Finite(env.wind_speed, 0.0f), 0.0f, 1.0f);
        out.wind_factor = 1.0f + std::max(0.0f, Finite(params.secar_vento, 0.0f)) * wind;
        const bool sun = env.sunny_day && !env.is_interior;
        out.sun_factor = sun ? 1.0f + std::max(0.0f, Finite(params.secar_sol, 0.0f)) : 1.0f;

        out.dry_base = base * brake * air_allows;
        out.dry_still = out.dry_base * out.air_factor;
        const float air_no_sun = out.dry_still * out.wind_factor;
        out.dry_wind = air_no_sun - out.dry_still;
        out.dry_air = air_no_sun * out.sun_factor;
        out.dry_sun = out.dry_air - air_no_sun;
        const float heat_drying = base * std::max(0.0f, Finite(params.secar_por_calor, 0.0f));
        const float own_heat = std::clamp(Finite(env.own_fire_heat, 0.0f), 0.0f, fires);
        out.dry_gear_added = heat_drying * own_heat * brake * std::clamp(Finite(env.dry_gear, 0.0f), 0.0f, 1.0f);
        out.dry_heat = heat_drying * (fires + magic) * brake + out.dry_gear_added;
        // The shelter's own drying (D030), slowed by the cold as the air's
        // is (D157); it dries the naked too, so no brake.
        const float shelter = std::max(0.0f, Finite(env.shelter_dry, 0.0f));
        out.dry_shelter = shelter * out.air_factor;
        out.drying = out.dry_air + out.dry_heat + out.dry_shelter;

        // D264: while the clothing is being wet - precipitation that gets
        // through, or standing water under its band's ceiling - nothing dries
        // it. Wetter than the band (out of a swim), the water wets nothing
        // and the clothing dries down to it as before. The body's own
        // evaporation (M2, below) is left as it was.
        const auto water_wets = [&]() {
            float ceiling = -1.0f;
            float rate = 0.0f;
            switch (WaterBandOf(env.water_depth_m, params)) {
            case WaterBand::Pes: ceiling = params.agua_pes_teto; rate = params.agua_pes_taxa; break;
            case WaterBand::Pernas: ceiling = params.agua_pernas_teto; rate = params.agua_pernas_taxa; break;
            case WaterBand::Tronco: ceiling = params.agua_tronco_teto; rate = params.agua_tronco_taxa; break;
            case WaterBand::Cabeca: ceiling = params.agua_cabeca_teto; rate = params.agua_cabeca_taxa; break;
            case WaterBand::Nenhuma: break;
            }
            return Finite(rate, 0.0f) > 0.0f && prev < std::clamp(Finite(ceiling, -1.0f), -1.0f, 1.0f);
        };
        if (params.molhando_nao_seca && (out.wetting > 0.0f || water_wets())) {
            out.drying_held = out.drying > 0.0f;
            out.dry_air = 0.0f;
            out.dry_heat = 0.0f;
            out.dry_gear_added = 0.0f;
            out.dry_shelter = 0.0f;
            out.dry_sun = 0.0f;
            out.dry_wind = 0.0f;
            out.drying = 0.0f;
        }

        // --- M3: one balance per tick ---
        out.wetness = std::clamp(prev + (out.wetting - out.drying) * dt, 0.0f, 1.0f);
        if (snow_only && out.wetting > 0.0f) {
            out.wetness = std::min(out.wetness, std::max(prev, snow_cap));
        }

        // --- D184: standing water, by the band its depth reaches ---
        out.water_band = WaterBandOf(env.water_depth_m, params);
        if (out.water_band != WaterBand::Nenhuma) {
            float ceiling = 0.0f;
            float rate = 0.0f;
            switch (out.water_band) {
            case WaterBand::Pes: ceiling = params.agua_pes_teto; rate = params.agua_pes_taxa; break;
            case WaterBand::Pernas: ceiling = params.agua_pernas_teto; rate = params.agua_pernas_taxa; break;
            case WaterBand::Tronco: ceiling = params.agua_tronco_teto; rate = params.agua_tronco_taxa; break;
            case WaterBand::Cabeca: ceiling = params.agua_cabeca_teto; rate = params.agua_cabeca_taxa; break;
            case WaterBand::Nenhuma: break;
            }
            ceiling = std::clamp(Finite(ceiling, 0.0f), 0.0f, 1.0f);
            rate = std::max(0.0f, Finite(rate, 0.0f)) * ward_pass; // D286
            const float risen = std::min(ceiling, prev + rate * dt);
            if (risen > out.wetness) {
                out.water_wetting = prev < ceiling ? rate : 0.0f;
                out.wetness = risen;
            }
        }

        // --- M2: what the body pays - only while there is water to dry ---
        if (prev > 0.0f || out.wetting > 0.0f || out.water_wetting > 0.0f) {
            out.evaporation = (base * air_own * out.wind_factor * brake * air_allows) + shelter * air_own;
        }
        return out;
    }

    float StepWetness(float previous, float sealing, const WetnessEnvironment& env, float delta_seconds, const MapperParams& params)
    {
        return StepWetnessDetailed(previous, sealing, env, delta_seconds, params).wetness;
    }

    float StepWaterShare(float previous_share, float previous_wetness, const WetnessStep& step, bool swimming)
    {
        const float after = std::clamp(Finite(step.wetness, 0.0f), 0.0f, 1.0f);
        if (swimming) {
            return after > 0.0f ? 1.0f : 0.0f;
        }
        if (after <= 1.0e-4f) {
            return 0.0f;
        }
        const float before = std::clamp(Finite(previous_wetness, 0.0f), 0.0f, 1.0f);
        float water = std::clamp(Finite(previous_share, 0.0f), 0.0f, 1.0f) * before;
        if (after > before) {
            const float from_water = std::max(0.0f, Finite(step.water_wetting, 0.0f));
            const float from_sky = std::max(0.0f, Finite(step.wetting, 0.0f));
            const float rise = after - before;
            if (from_water > 0.0f) {
                water += rise * from_water / (from_water + from_sky);
            }
        } else if (before > 0.0f) {
            water *= after / before;
        }
        return std::clamp(water / after, 0.0f, 1.0f);
    }

    float ColdWaterFactor(float place_ambient, const MapperParams& params)
    {
        const float place = Finite(place_ambient, 0.0f);
        const float start = Finite(params.agua_inteira_inicio, -15.0f);
        const float full = Finite(params.agua_inteira_plena, -25.0f);
        if (!(start > full)) {
            return place <= full ? 1.0f : 0.0f;
        }
        return std::clamp((start - place) / (start - full), 0.0f, 1.0f);
    }

    float WaterWetWeight(float water_share, float air_weight)
    {
        const float share = std::clamp(Finite(water_share, 0.0f), 0.0f, 1.0f);
        const float air = std::clamp(Finite(air_weight, 1.0f), 0.0f, 1.0f);
        return share + (1.0f - share) * air;
    }

    WaterBand WaterBandOf(float depth_m, const MapperParams& params)
    {
        const float d = Finite(depth_m, 0.0f);
        const auto from = [](float v) { return std::isfinite(v) ? v : 1.0e9f; };
        if (d <= 0.0f) {
            return WaterBand::Nenhuma;
        }
        if (d >= from(params.agua_cabeca_fundo)) {
            return WaterBand::Cabeca;
        }
        if (d >= from(params.agua_tronco_fundo)) {
            return WaterBand::Tronco;
        }
        if (d >= from(params.agua_pernas_fundo)) {
            return WaterBand::Pernas;
        }
        if (d >= from(params.agua_pes_fundo)) {
            return WaterBand::Pes;
        }
        return WaterBand::Nenhuma;
    }

    const char* ToString(WaterBand band)
    {
        switch (band) {
        case WaterBand::Nenhuma: return "Nenhuma";
        case WaterBand::Pes: return "Pes";
        case WaterBand::Pernas: return "Pernas";
        case WaterBand::Tronco: return "Tronco";
        case WaterBand::Cabeca: return "Cabeca";
        }
        return "?";
    }

    const char* ToString(WetnessLevel level)
    {
        switch (level) {
        case WetnessLevel::Seco: return "Seco";
        case WetnessLevel::Umido: return "Umido";
        case WetnessLevel::Molhado: return "Molhado";
        case WetnessLevel::Encharcado: return "Encharcado";
        }
        return "?";
    }

    WetnessLevel WetnessLevelOf(float wetness, const MapperParams& params)
    {
        const float w = std::clamp(Finite(wetness, 0.0f), 0.0f, 1.0f);
        if (w <= 0.0f) {
            return WetnessLevel::Seco;
        }
        if (w >= Finite(params.nivel_encharcado, 2.0f)) {
            return WetnessLevel::Encharcado;
        }
        if (w >= Finite(params.nivel_molhado, 2.0f)) {
            return WetnessLevel::Molhado;
        }
        if (w >= Finite(params.nivel_umido, 2.0f)) {
            return WetnessLevel::Umido;
        }
        return WetnessLevel::Seco;
    }

    namespace
    {
        const char* NoticeText(WetnessLevel level)
        {
            switch (level) {
            case WetnessLevel::Seco: return "Your clothes are dry.";
            case WetnessLevel::Umido: return "Your clothes are damp.";
            case WetnessLevel::Molhado: return "Your clothes are wet.";
            case WetnessLevel::Encharcado: return "You are soaked to the skin.";
            }
            return nullptr;
        }
    }

    WetnessNotice StepWetnessNotice(WetnessLevel announced, float wetness, const MapperParams& params)
    {
        WetnessNotice out;
        out.announced = announced;
        const float w = std::clamp(Finite(wetness, 0.0f), 0.0f, 1.0f);
        const WetnessLevel now = WetnessLevelOf(w, params);
        if (static_cast<int>(now) > static_cast<int>(announced)) {
            out.announced = now;
            out.message = NoticeText(now);
            return out;
        }
        if (announced == WetnessLevel::Seco) {
            return out;
        }
        if (w <= 0.0f) {
            out.announced = WetnessLevel::Seco;
            out.message = NoticeText(WetnessLevel::Seco);
            return out;
        }
        const float h = std::max(0.0f, Finite(params.nivel_histerese, 0.0f));
        WetnessLevel lowered = WetnessLevelOf(std::min(1.0f, w + h), params);
        if (lowered == WetnessLevel::Seco) {
            lowered = WetnessLevel::Umido;
        }
        if (static_cast<int>(lowered) < static_cast<int>(announced)) {
            out.announced = lowered;
        }
        return out;
    }

    float MapActivity(const ActivityState& state, const MapperParams& params)
    {
        float value = params.atividade_andar;
        if (state.swimming) {
            value = std::max(value, params.atividade_nadar);
        }
        if (state.running) {
            value = std::max(value, params.atividade_correr);
        }
        if (state.in_combat) {
            value = std::max(value, params.atividade_combate);
        }
        if (state.sprinting) {
            value = std::max(value, params.atividade_disparar);
        }
        return value;
    }

    PlayableRace MapRace(std::string_view race_editor_id)
    {
        struct Row
        {
            std::string_view prefix;
            PlayableRace race;
        };
        // Prefixo do EditorID vanilla. "Race" logo depois do nome e o que
        // separa NordRace de um NordicAlgumaCoisa de mod.
        constexpr std::array kRows{
            Row{ "NordRace", PlayableRace::Nord },
            Row{ "ImperialRace", PlayableRace::Imperial },
            Row{ "BretonRace", PlayableRace::Breton },
            Row{ "RedguardRace", PlayableRace::Redguard },
            Row{ "HighElfRace", PlayableRace::Altmer },
            Row{ "WoodElfRace", PlayableRace::Bosmer },
            Row{ "DarkElfRace", PlayableRace::Dunmer },
            Row{ "OrcRace", PlayableRace::Orc },
            Row{ "KhajiitRace", PlayableRace::Khajiit },
            Row{ "ArgonianRace", PlayableRace::Argonian },
        };
        for (const auto& row : kRows) {
            if (race_editor_id.starts_with(row.prefix)) {
                return row.race;
            }
        }
        return PlayableRace::None;
    }

    ActorForm MapForm(std::string_view race_editor_id, bool has_vampire_keyword)
    {
        if (race_editor_id == "WerewolfBeastRace" || race_editor_id == "DLC2WerebearBeastRace") {
            return ActorForm::Lobisomem;
        }
        if (race_editor_id == "DLC1VampireBeastRace") {
            return ActorForm::VampireLord;
        }
        if (has_vampire_keyword) {
            return ActorForm::VampiroComum;
        }
        return ActorForm::None;
    }
}
