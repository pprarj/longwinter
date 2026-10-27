#pragma once

// Body.h
// Longwinter - Mapper (Fase 2)
//
// O que vem do proprio ator: umidade (estado que a Fase 2 mantem entre
// tiques), atividade, raca e forma.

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
        bool sunny_day = false;
        float wind_speed = 0.0f; // 0..1 weather wind
    };

    // Um passo da umidade [0,1]. Nadar encharca na hora; chuva e neve molham
    // na proporcao do que a vedacao NAO barra; fora disso seca, mais devagar
    // quanto mais vedada a roupa (N-3: a velocidade de secagem sai da
    // vedacao) e mais depressa perto do fogo. Dentro de um abrigo a chuva e
    // a neve chegam na proporcao que ele nao barra, e a secagem dele soma a
    // da roupa sem freio de vedacao - seca pelado tambem (D030).
    float StepWetness(float previous, float sealing, const WetnessEnvironment& env, float delta_seconds, const MapperParams& params);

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
