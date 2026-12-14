#pragma once

#include <optional>

// ThermalInput.h
// Longwinter - Engine/Thermal (nucleo puro)
//
// A estrutura de entrada inteira. Todo campo e dado simples - numero,
// enumeracao, booleano, ou uma lista de um struct simples (heat_sources).
// Nenhum campo aponta para nada do jogo. Quem preenche isto lendo clima,
// celula e armadura e a Fase 2 (nao-escopo desta fase).

#include "Engine/Thermal/ThermalTypes.h"

namespace Longwinter::Engine::Thermal
{
    struct ThermalInput
    {
        // --- O ambiente (N-6, N-1) ---
        float ambient_temp = 0.0f; // T_lugar, escala abstrata, derivado por celula (Fase 2)
        float wind_raw = 0.0f;     // Vento_bruto; tipicamente <= 0 (esfria), eixo proprio (N-1)
        std::optional<float> cold_shelter_floor;
        float external_cold_ambient_gain = 0.0f;
        float external_cold_wind_gain = 0.0f;

        // --- A roupa (Q18, N-2, N-3) ---
        float clothing_insulation = 0.0f; // Isolamento_roupa, >= 0
        float clothing_sealing = 0.0f;    // Vedacao, [0,1] - barra vento e agua
        float clothing_volume = 0.0f;     // Volume, unidade que a Fase 2 define (ver ThermalParams::volume_limiar)

        // --- A umidade (Q25, N-3) ---
        // Um numero so, lido em DUAS formulas com propositos diferentes -
        // comer o isolamento (aqui) e agravar o frio (na saida do passo 3).
        // Nao unifique os dois usos num so campo de saida; o campo de
        // entrada e um so de proposito.
        float wetness = 0.0f; // Molhado, [0,1]

        // D160 (M2): the drying the body pays for this tick, in wetness per
        // second - the ambient part (air, wind, the shelter's own); the sun
        // and the heat received pay their own. 0 when nothing is drying.
        // The core turns it into a loss in the environment (EvaporativeCost).
        float evaporation = 0.0f;
        // D166: how much of the wetness reaches the body, [0, 1]. The wet
        // clothing's insulation loss, its aggravation of a cold target, the
        // drying cost, the cold-margin rates and the wet hold all read
        // wetness * wet_weight. 1 = all of it (every caller before D166);
        // the Mapper lowers it in a mild region (Assemble).
        float wet_weight = 1.0f;
        // D335: the shelter around the body lets wet clothing warm (a lined
        // tent): the wet-cold hold (D156) does not apply. The Mapper sets it.
        bool wet_hold_released = false;

        // --- Calor recebido (Q24, Q38, Q36) ---
        ThermalHeatSources heat_sources; // fontes proximas, com raio
        // Other mods' fires join the environmental heat calculation. Keep the
        // ordinary sources separate for drying, camp perks and other systems.
        ThermalHeatSources external_fire_sources;
        bool exposed_to_land_rain = false;
        float hot_food_bonus = 0.0f;
        float hot_drink_bonus = 0.0f;
        float magic_bonus = 0.0f;
        PlayableRace race = PlayableRace::None; // Q36 - tabela propria, ResistFrost fica fora dela

        // --- Atividade (Q24, lado reverso) ---
        float activity = 0.0f; // >= 0; aquece no frio, atrapalha no calor - um termo so

        // --- Forma e dificuldade (Q40, Q34) ---
        ActorForm actor_form = ActorForm::None;
        Difficulty difficulty = Difficulty::Intermediario;

        // --- Estado anterior (Q28, Q20, Q29) ---
        float prev_body_temp = 0.0f;
        float prev_exposure_debt = 0.0f;
        bool prev_frostbite_marker = false; // Q29 - terminal; so se apaga por acao externa

        // --- Agua gelida (Frostfall paridade) ---
        // D262: in the open - an exterior cell, out of any shelter. Only here
        // the extreme-cold rule reads; a shelter's floor and an interior are
        // left as they were. The Assemble fills it.
        bool open_sky = false;
        // Set only for exposure on land, outside cover. A value of 1 keeps
        // the same cooling rate for wet clothing straight out of the water.
        std::optional<float> land_cooling_water_share;
        bool is_swimming = false; // frigid water shock - Frostfall ColdWaterEffect 40/60/80 + 30s frigid timer

        // --- O tique (Q28 precisa de tempo para ter inercia) ---
        float delta_seconds = 3.0f; // duracao do tique; ver ThermalParams::tique_segundos
    };
}
