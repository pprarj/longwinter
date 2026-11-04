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

        // "Near a fire" for drying: the line the weather factors below
        // already used, and the default of [Modelo] fMolhadoCalorLimiar.
        constexpr float kDryingNearHeat = 5.0f;
    }

    float ColdDryingFactor(float ambient_temp, float heat_received, const MapperParams& params)
    {
        const float heat = std::max(0.0f, Finite(heat_received, 0.0f));
        if (heat > kDryingNearHeat) {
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

    float StepWetness(float previous, float sealing, const WetnessEnvironment& env, float delta_seconds, const MapperParams& params)
    {
        const float prev = std::clamp(Finite(previous, 0.0f), 0.0f, 1.0f);
        const float seal = std::clamp(Finite(sealing, 0.0f), 0.0f, 1.0f);
        const float dt = std::max(0.0f, Finite(delta_seconds, 0.0f));

        if (env.swimming) {
            return 1.0f;
        }

        const float rain_pass = 1.0f - std::clamp(Finite(env.rain_block, 0.0f), 0.0f, 1.0f);
        const float snow_pass = 1.0f - std::clamp(Finite(env.snow_block, 0.0f), 0.0f, 1.0f);

        float rate = 0.0f;
        if (env.exposed_rain) {
            rate = params.molhar_chuva * (1.0f - seal) * rain_pass;
        } else if (env.exposed_snow) {
            rate = params.molhar_neve * (1.0f - seal) * snow_pass;
        }

        if (rate > 0.0f) {
            return std::clamp(prev + rate * dt, 0.0f, 1.0f);
        }

        const float heat = std::max(0.0f, Finite(env.heat_received, 0.0f));
        const float brake = std::clamp(1.0f - params.secar_vedacao_freio * seal, 0.0f, 1.0f);
        // A-F: fatores compostos para nao deixar secagem igual em todo lugar.
        // - A interior sem fogo: *0.55 (troca de ar baixa)
        // - B interior com fogo:     (1+heat*secar_por_calor) domina -> rapida
        // - C ceu aberto bom/sol/vento: *1.35 sol, *1.15 vento
        // - D ceu aberto bom + fogo:  os dois -> mais rapida
        // - E ceu aberto chuva/neve sem fogo: 0 ou 0.15 (nao seca / seca lenta)
        // - F ceu aberto ruim + fogo: fogo compensa parcial (0.35 chuva, 0.55 neve)
        // Usa exposicao EFETIVA (apos block do abrigo) - tenda Encerada bloqueia chuva.
        const bool effective_rain = env.exposed_rain && rain_pass > 0.01f;
        const bool effective_snow = env.exposed_snow && snow_pass > 0.01f;
        float weather_mul = 1.0f;
        if (env.is_interior) {
            weather_mul = (heat > kDryingNearHeat) ? 1.0f : 0.55f; // A vs B
        } else {
            if (effective_rain) {
                weather_mul = (heat > kDryingNearHeat) ? 0.35f : 0.0f; // E chuva vs F chuva+fogo
            } else if (effective_snow) {
                weather_mul = (heat > kDryingNearHeat) ? 0.55f : 0.15f; // E neve vs F neve+fogo
            } else {
                // ceu aberto bom: sol e vento aceleram
                weather_mul = 1.0f;
                if (env.sunny_day) weather_mul *= 1.35f; // C/D sol
                if (env.wind_speed > 0.30f) weather_mul *= 1.15f;
            }
        }
        // D157: the cold slows all of it, the shelter's own drying too -
        // near heat the factor is 1 and the heat term speeds it as before.
        const float cold = ColdDryingFactor(env.ambient_temp, heat, params);
        const float dry = ((params.secar * brake * (1.0f + heat * params.secar_por_calor) * weather_mul)
            + std::max(0.0f, Finite(env.shelter_dry, 0.0f))) * cold;
        return std::clamp(prev - dry * dt, 0.0f, 1.0f);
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
