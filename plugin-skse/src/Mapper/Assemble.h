#pragma once

// Assemble.h
// Longwinter - Mapper (Fase 2)
//
// Colheita + estado anterior -> ThermalInput, e ThermalOutput -> estado
// seguinte. E o encanamento inteiro, puro: o runtime so colhe, chama isto,
// chama Tick() e guarda o estado. Por estar aqui, a suite de banco prova
// que todo campo de ThermalInput chega preenchido.

#include "Apply/Reading.h"
#include "Engine/Thermal/ThermalInput.h"
#include "Engine/Thermal/ThermalOutput.h"
#include "Engine/Thermal/ThermalParams.h"
#include "Mapper/Body.h"
#include "Mapper/Camp.h"
#include "Mapper/CellClimate.h"
#include "Mapper/Clothing.h"
#include "Mapper/HeatSeed.h"
#include "Mapper/Magic.h"

#include <optional>
#include <string>
#include <vector>

namespace Longwinter::Mapper
{
    // Raw geometry and the selected source before/after the canvas rule.
    struct GreaterCanvasHeat
    {
        float across, along, height, cover;
        float fire_units = -1.0f;
        float effective_units = -1.0f;
    };

    // Tudo que o leitor colhe num tique, ja como dado simples.
    struct Harvest
    {
        CellSnapshot cell;
        bool is_player = false;
        std::vector<ClothingPiece> clothing;
        std::vector<NearbyHeat> heat;
        std::optional<LavaSource> lava;
        bool over_lava_water = false;
        std::vector<NearbyHeat> external_fires;
        std::vector<NearbyShelter> shelters; // Fase 3a: abrigos no alcance
        Shelter external_cold_tent;
        // Fase 3b: o que e nosso e esta montado no alcance, e a fogueira
        // vanilla mais perto (-1: nenhuma) - o descanso decide o raio.
        std::vector<PlacedPiece> camp_pieces;
        float campfire_distance_units = -1.0f;
        // Fase 5: the conjured tents in range, by their own bases - never in
        // camp_pieces (D099). The greater one rests like a camp (D101).
        std::vector<ConjuredPiece> conjured;
        bool lesser_canvas = false; // measured directly under the lesser veil
        std::optional<GreaterCanvasHeat> greater_canvas;
        ActivityState activity;
        std::string race_editor_id;
        bool has_vampire_keyword = false;
        // Fase 5: our lasting spells active on the actor.
        ActiveMagic magic;
        RecastXp native_magic_recast;
        // Fase 8: the perks the actor HAS, one value each, read by Reader
        // (D136). Assemble decides whether each one applies this tick - a
        // perk only works in the context its name promises (D153).
        struct PerkBonus
        {
            float tenacity = 0.0f; // Survival Tenacidade: +insulation, cold side only
            float sealing = 0.0f;  // Survival Costura Vedada: +sealing, cold side only
            float warm_sip = 0.0f; // Survival Gole Aquecido: +hot_drink_bonus, with a hot drink active
            float hearth = 0.0f;   // Camping Fogueira Duradoura: +insulation, campfire in camp radius, cold side
            float rest = 0.0f;     // Camping Descanso Revigorante: +sealing, in camp, cold side
            float conjure = 0.0f;  // Camping Abrigo Conjurado: +magic_bonus, inside a conjured shelter
            float rainwise = 0.0f;
            float trail_cook = 0.0f;
            float dry_gear = 0.0f;
            float seasoned_rest = 0.0f;
        } perk;
        // Fase 15 (D280-D284): a hot food or a hot drink is running on the
        // actor (Runtime::HotMeal reads the clocks, for the player only). The
        // Assemble decides how much of it the core receives; Gole Aquecido
        // adds to the drink.
        bool hot_food_active = false;
        bool hot_drink_active = false;
        bool alcohol_active = false;
        // Fase 10 Etapa C (D134) - rescue geography, MINIMO: only water.
        // Estrada/sombra adiadas (veredito B). Agua = pontual GetWaterHeight +
        // IsSwimming fallback. The exit-door search left in D153: nothing
        // consumed it before 1.0.
        bool near_water = false;              // water under feet (pontual)
        float water_height = 0.0f;            // last GetWaterHeight result (0 if none)
        // D184: the player's feet (position z) and the water over them, in
        // game units (water_height - pos_z; 0 without water, never negative).
        float pos_z = 0.0f;
        float water_depth = 0.0f;
        bool has_water_flag = false;          // cellFlags & kHasWater
        bool is_swimming = false;             // ActorState::IsSwimming fallback
    };

    // O estado por ator que atravessa tiques (so o jogador nesta fase).
    // Vive em memoria; o formato no co-save e decisao cara e fica para
    // quando houver o que guardar (decisao D017).
    struct ActorThermalState
    {
        float body_temp = 0.0f;
        float exposure_debt = 0.0f;
        bool frostbite_marker = false;
        float wetness = 0.0f;
        // D166: seconds of steady rain on the actor, [0, chuva_amena_minutos
        // * 60] - up in the rain, down as fast out of it. D183: in the save.
        float rain_seconds = 0.0f;
        // D337: the share of the wetness that came from the water [0,1]. In
        // the save (LW_StateWaterShare).
        float water_share = 0.0f;
    };

    // D183: the thermal state read back from the save's globals, sanitized:
    // the body in [-100, 100], the wetness in [0, 1], the rain clock in
    // [0, rain_span_seconds]; anything not finite is zero.
    struct RestoredThermal
    {
        float body_temp = 0.0f;
        float wetness = 0.0f;
        float rain_seconds = 0.0f;
        float water_share = 0.0f; // D337, [0,1]
    };
    RestoredThermal RestoreThermal(float saved_body, float saved_wetness, float saved_rain, float rain_span_seconds,
        float saved_water_share = 0.0f);

    struct Assembled
    {
        Engine::Thermal::ThermalInput input;
        CellClimate cell;          // a derivada, antes do estado por celula e do abrigo
        Shelter shelter;           // o abrigo aplicado neste tique
        bool external_cold_cover = false; // eligible for cold relief on this tick
        CellClimate sheltered;     // o lugar que o nucleo recebeu: estado + abrigo
        // Inside a shelter: what was added to magic_bonus so the heat
        // received reaches the target unscaled (ShelterHeatOffset). 0 outside.
        float shelter_heat_offset = 0.0f;
        // D156/D157, for the tick dump: whether the wet-cold rule held the
        // warming this tick, and the cold factor on the drying.
        bool wet_cold_hold = false;
        float ground_iced = -1.0f;   // D206: snowy-ground share with the iced sea counted in; -1 = not outside
        float lava_heat = 0.0f;
        float place_ambient = 0.0f;  // D206: the place after the ground and sea pulls, before the shelter
        std::optional<float> water_temperature_limit; // swimming or wet at the exterior margin
        // D217: what the thermometer widget shows - the place above plus the
        // fires, capped as the core caps them (FireWarmth), unscaled by the
        // difficulty. The cold sign keeps reading place_ambient.
        float thermometer_outdoor = 0.0f; // same fire and air, before optional canvas
        float thermometer_ambient = 0.0f;
        float cold_drying = 1.0f;
        float food_cold_room = 0.0f; // warmth the current environment can use
        // D160: the water's balance this tick, every term, and its level.
        WetnessStep wet;
        WetnessLevel wet_level = WetnessLevel::Seco;
        // What the lasting spells put into magic_bonus, before the offset.
        MagicHeat magic;
        ClothingTotals clothing;
        // D166: the steady-rain clock after this tick, its progress used in
        // this tick (from the clock before), and the weight on the wetness.
        float rain_seconds = 0.0f;
        float rain_progress = 0.0f;
        // D337: the water's share of the wetness after this tick.
        float water_share = 0.0f;
    };

    Assembled Assemble(const Harvest& harvest,
        const ActorThermalState& state,
        CellTemperatureState& cells,
        float delta_seconds,
        const MapperParams& mapper,
        const Engine::Thermal::ThermalParams& thermal,
        bool preview_food = false);

    Apply::ShelterKind ReadingShelterOf(const Assembled& assembled, bool interior, bool in_field);

    // O estado seguinte. A umidade ja foi andada no Assemble e vem do input.
    ActorThermalState Advance(const Engine::Thermal::ThermalInput& input, const Engine::Thermal::ThermalOutput& output);
    // D166: the same, carrying the steady-rain clock of the tick.
    ActorThermalState Advance(const Assembled& assembled, const Engine::Thermal::ThermalOutput& output);

    // Onde o corpo assentaria se as entradas deste tique ficassem paradas: o
    // mesmo tique com um delta enorme, partindo de onde o corpo esta agora.
    // E a forma que a suite ja usa para ler o alvo sem esperar
    // (Mapper_Ladder_*), exposta para o despejo - a escada de T011 se le no
    // primeiro tique de cada caso, e nao depois de 15 min de inercia em jogo
    // (decisao D021). Nao muda estado nenhum.
    Engine::Thermal::ThermalOutput ProjectSettled(const Engine::Thermal::ThermalInput& input,
        const Engine::Thermal::ThermalOutput& output,
        const Engine::Thermal::ThermalParams& thermal);
}
