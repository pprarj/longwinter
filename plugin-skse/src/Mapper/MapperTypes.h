#pragma once

#include "Mapper/NaturalHeat.h"

#include "Mapper/Weather.h"

// MapperTypes.h
// Longwinter - Mapper (camada pura de traducao, Fase 2)
//
// O que o LEITOR colhe do jogo, ja achatado em dado simples. O leitor e a
// unica camada que ve CommonLib; o mapeador recebe estes structs e devolve
// os campos de ThermalInput. Nada aqui aponta para objeto do jogo, e por
// isso o mapeador roda na suite de banco, junto do nucleo.

#include "Mapper/ClothingOverrides.h"

#include <cstdint>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace Longwinter::Mapper
{
    // O tipo de armadura que o proprio registro declara (light/heavy/
    // clothing). Camada 2 do fallback de roupa.
    enum class ArmorClass
    {
        Unknown,
        Clothing,
        Light,
        Heavy
    };

    // Os slots que a roupa cobre, reduzidos aos quatro que pesam no frio.
    // Os bits sao os mesmos do BipedObjectSlot do jogo (kHead=1, kHair=2,
    // kBody=4, kHands=8, kFeet=128, kCirclet=4096), para o leitor so copiar
    // a mascara.
    namespace Slot
    {
        constexpr std::uint32_t kHead = 1u << 0;
        constexpr std::uint32_t kHair = 1u << 1;
        constexpr std::uint32_t kBody = 1u << 2;
        constexpr std::uint32_t kHands = 1u << 3;
        constexpr std::uint32_t kForearms = 1u << 4;
        constexpr std::uint32_t kFeet = 1u << 7;
        constexpr std::uint32_t kCalves = 1u << 8;
        constexpr std::uint32_t kCirclet = 1u << 12;
        constexpr std::uint32_t kCloakSlot = 1u << (46 - 30);
    }

    // Uma peca vestida.
    struct ClothingPiece
    {
        std::vector<std::string> keyword_editor_ids;
        ArmorClass armor_class = ArmorClass::Unknown;
        std::uint32_t slot_mask = 0;
        // Fase 13 (D255): the piece's name, for the Status page only; the
        // model never reads it.
        std::string name;
        bool outer_cloak = false;
        std::optional<ClothingKey> key;
        std::optional<ClothingOverride> personal;
    };

    // O que a celula e o ceu dizem, sem nenhuma curadoria por celula.
    struct CellSnapshot
    {
        std::uint32_t cell_id = 0; // chave do estado por celula
        bool interior = false;
        bool hot_mine = false;

        // Interior: keywords da Location da celula, e depois de cada
        // Location-mae, em ordem - [0] e a propria, [1] a mae, e assim por
        // diante. A primeira que casar alguma regra decide.
        std::vector<std::vector<std::string>> location_chain;

        // Interior sem Location casada: cor ambiente do lighting template.
        bool has_lighting_template = false;
        std::uint8_t ambient_r = 0;
        std::uint8_t ambient_g = 0;
        std::uint8_t ambient_b = 0;

        // Exterior: fracao de neve e de chuva nas listas de tempo, ponderada
        // pela chance de cada tempo. has_* = a fonte existia e tinha peso.
        bool has_region_weather = false;
        float region_snow_share = 0.0f;
        // A fracao saiu de uma Region com flag Override (D042), e nao da
        // soma. Para o log e para o T012.
        bool region_override = false;
        std::optional<RegionalWarmth> regional_warmth;
        bool volcanic_region = false;
        bool volcanic_water = false;
        std::uint32_t water_type_id = 0; // tipo explicito da celula, se presente
        bool has_climate_weather = false;
        float climate_snow_share = 0.0f;

        // O tempo corrente (so exterior).
        bool weather_snow = false;
        bool weather_rain = false;
        bool weather_pleasant = false;
        float weather_wind_speed = 0.0f; // 0..1 (windSpeed / 255)
        // D179: what the decision read, for the TICK line.
        WeatherSample weather_now;
        WeatherSample weather_last;
        float weather_pct = -1.0f; // Sky::currentWeatherPct; -1 = not read
        FallSource weather_fall = FallSource::None;

        float game_hour = 12.0f; // 0..24
        float world_y = 0.0f;    // EXTERIOR_DATA.worldY - norte positivo

        // D192: snow and ice on the ground around the actor - the share of
        // the land samples whose texture material is snow or ice. has_ = at
        // least one sample read land (open water, or a worldspace with no
        // land, reads none, and then nothing is applied).
        bool has_ground_snow = false;
        float ground_snow = 0.0f;
        int ground_samples = 0;

        // D194: the cold sea around the actor. sea_share = the share of the
        // same samples whose land lies under the worldspace's own water at
        // its own height (the open sea, not a river, a marsh or a lake);
        // has_sea = at least one sample read land height. floating_ice = the
        // ice placed in the world near the actor (statics whose model sits
        // under Landscape\Ice\: floes, icebergs, frozen marsh); has_ = the
        // count was read.
        bool has_sea = false;
        float sea_share = 0.0f;
        int sea_samples = 0;
        bool has_floating_ice = false;
        int floating_ice = 0;
    };

    // De onde saiu a temperatura da celula - vai para o log, e e o que o
    // T002 conta em jogo.
    enum class CellSource
    {
        InteriorLocation,
        InteriorLighting,
        InteriorDefault,
        ExteriorRegion,
        ExteriorClimate,
        ExteriorWeatherOnly,
        InteriorHotMine
    };

    const char* ToString(CellSource source);

    struct CellClimate
    {
        float ambient_temp = 0.0f;
        float wind_raw = 0.0f;
        CellSource source = CellSource::InteriorDefault;
        // O piso de abrigo aplicado (Fase 3a, D030, Camp.h), na escala do
        // ALVO - antes da divisao pela severidade. 0 = sem abrigo. Fica aqui
        // para o log e para o teste, e NAO chega ao ThermalInput - o nucleo
        // so ve o ambiente e o vento ja abrigados.
        float shelter_floor = 0.0f;
        // Dia de sol: tempo agradavel, fora da noite, no exterior (D041). Sai
        // da derivacao; quem o usa e o abrigo, que esquenta ao sol.
        bool sunny_day = false;
        // O que o sol somou ao piso do abrigo, na escala do lugar (antes da
        // severidade). 0 fora de abrigo, de noite, ou em material sem `sol`.
        float shelter_sun = 0.0f;
        // Inside a shelter of any grade. The heat received is not scaled by
        // the level there (ShelterHeatOffset), so the Mapper needs to know.
        bool sheltered = false;
        // D160 (M5): the air of the place - the climate's base with the
        // night, before the weather terms and the caps (interior: the
        // place). Snow wets by it (M4).
        float air_temp = 0.0f;
        float volcanic_region_heat = 0.0f;
        float hot_spring_heat = 0.0f;
        float regional_heat = 0.0f;
        float night_term = 0.0f;
        // D166: how mild the region is, [0, 1] (RegionMildness) - 0 in an
        // interior and in a region at or over chuva_amena_fracao.
        float mildness = 0.0f;
        // What the sun added to the place on a clear day out in the open;
        // 0 otherwise. A shelter shades it and puts its own in its place.
        float sun_term = 0.0f;
        bool night = false;       // the night hours, exterior
        bool night_clear = false; // and a clear sky: the colder night
    };

    struct CloakContribution
    {
        std::size_t piece_index;
        float insulation;
        float sealing;
    };

    struct ClothingTotals
    {
        float insulation = 0.0f;
        float sealing = 0.0f;
        float volume = 0.0f;
        int pieces_by_material = 0; // camada 1
        int pieces_by_class = 0;    // camada 2
        int pieces_neutral = 0;     // camada 3
        std::optional<CloakContribution> outer_cloak;
    };
}
