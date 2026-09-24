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
        const float dry = params.secar * brake * (1.0f + heat * params.secar_por_calor)
            + std::max(0.0f, Finite(env.shelter_dry, 0.0f));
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
