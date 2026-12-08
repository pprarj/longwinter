#include "Mapper/CellClimate.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace Longwinter::Mapper
{
    namespace
    {
        float Finite(float value, float fallback)
        {
            return std::isfinite(value) ? value : fallback;
        }

        enum class InteriorKind
        {
            None,
            Habitado,
            Brando,
            Frio
        };

        struct LocRule
        {
            std::string_view keyword; // EditorID exato da keyword LocType*
            InteriorKind kind;
        };

        // As keywords de tipo de Location do jogo base - conferidas contra as
        // 46 LocType* dos cinco masters (houseCARL, 2026-09-24); ficaram de
        // fora so as de Hold* e LocTypeClearable, que nao dizem o que o lugar
        // e por dentro. O que decide e o que
        // o lugar E - morado, fortificado ou buraco na pedra -, e isso a
        // Location ja diz. Frio vence habitado dentro da mesma Location
        // (a Ratway e LocTypeDungeon com mae LocTypeCity).
        constexpr std::array kLocRules{
            LocRule{ "LocTypeDwelling", InteriorKind::Habitado },
            LocRule{ "LocTypeHouse", InteriorKind::Habitado },
            LocRule{ "LocTypePlayerHouse", InteriorKind::Habitado },
            LocRule{ "LocTypeInn", InteriorKind::Habitado },
            LocRule{ "LocTypeStore", InteriorKind::Habitado },
            LocRule{ "LocTypeCastle", InteriorKind::Habitado },
            LocRule{ "LocTypeTemple", InteriorKind::Habitado },
            LocRule{ "LocTypeJail", InteriorKind::Brando },
            LocRule{ "LocTypeBarracks", InteriorKind::Habitado },
            LocRule{ "LocTypeGuild", InteriorKind::Habitado },
            LocRule{ "LocTypeFarm", InteriorKind::Habitado },
            LocRule{ "LocTypeLumberMill", InteriorKind::Habitado },
            LocRule{ "LocTypeOrcStronghold", InteriorKind::Habitado },
            LocRule{ "LocTypeStewardsDwelling", InteriorKind::Habitado },
            // Nivel de mae: casa de cidade cuja Location propria nao tem tipo.
            LocRule{ "LocTypeCity", InteriorKind::Habitado },
            LocRule{ "LocTypeTown", InteriorKind::Habitado },
            LocRule{ "LocTypeSettlement", InteriorKind::Habitado },
            LocRule{ "LocTypeHabitation", InteriorKind::Habitado },
            LocRule{ "LocTypeHabitationHasInn", InteriorKind::Habitado },
            LocRule{ "LocTypeMilitaryCamp", InteriorKind::Brando },
            LocRule{ "LocTypeMilitaryFort", InteriorKind::Brando },
            LocRule{ "LocTypeDwarvenAutomatons", InteriorKind::Brando },
            LocRule{ "LocTypeShip", InteriorKind::Brando },
            LocRule{ "LocTypeDungeon", InteriorKind::Frio },
            LocRule{ "LocTypeMine", InteriorKind::Frio },
            LocRule{ "LocTypeDraugrCrypt", InteriorKind::Frio },
            LocRule{ "LocTypeFalmerHive", InteriorKind::Frio },
            LocRule{ "LocTypeAnimalDen", InteriorKind::Frio },
            LocRule{ "LocTypeBanditCamp", InteriorKind::Frio },
            LocRule{ "LocTypeWarlockLair", InteriorKind::Frio },
            LocRule{ "LocTypeVampireLair", InteriorKind::Frio },
            LocRule{ "LocTypeHagravenNest", InteriorKind::Frio },
            LocRule{ "LocTypeForswornCamp", InteriorKind::Frio },
            LocRule{ "LocTypeSprigganGrove", InteriorKind::Frio },
            LocRule{ "LocTypeDragonPriestLair", InteriorKind::Frio },
            LocRule{ "LocTypeShipwreck", InteriorKind::Frio },
            LocRule{ "LocTypeGiantCamp", InteriorKind::Frio },
            LocRule{ "LocTypeDragonLair", InteriorKind::Frio },
            LocRule{ "LocTypeWerewolfLair", InteriorKind::Frio },
            LocRule{ "LocTypeWerebearLair", InteriorKind::Frio },
            LocRule{ "LocTypeCemetery", InteriorKind::Frio },
        };

        InteriorKind ClassifyLocation(const std::vector<std::string>& keywords)
        {
            InteriorKind found = InteriorKind::None;
            for (const auto& keyword : keywords) {
                for (const auto& rule : kLocRules) {
                    if (rule.keyword != keyword) {
                        continue;
                    }
                    // Frio > Brando > Habitado: o buraco na pedra vence.
                    if (static_cast<int>(rule.kind) > static_cast<int>(found)) {
                        found = rule.kind;
                    }
                }
            }
            return found;
        }

        float InteriorValue(InteriorKind kind, const MapperParams& params)
        {
            switch (kind) {
            case InteriorKind::Habitado:
                return params.interior_habitado;
            case InteriorKind::Brando:
                return params.interior_brando;
            case InteriorKind::Frio:
                return params.interior_frio;
            case InteriorKind::None:
                break;
            }
            return params.interior_padrao;
        }

        bool IsNight(float hour, const MapperParams& params)
        {
            const float h = Finite(hour, 12.0f);
            if (params.hora_noite_inicio > params.hora_noite_fim) {
                return h >= params.hora_noite_inicio || h < params.hora_noite_fim;
            }
            return h >= params.hora_noite_inicio && h < params.hora_noite_fim;
        }
    }

    float RegionWeatherWeight(std::uint32_t fixed, std::optional<float> global)
    {
        if (!global) {
            return static_cast<float>(fixed);
        }
        // Skyrim truncates the float toward zero before using its integer
        // weight. Values outside the nonnegative 32-bit chance domain cannot
        // contribute to a normalized share.
        const float value = *global;
        return value >= 0.0f && value < 4294967296.0f ? std::trunc(value) : 0.0f;
    }

    RegionShare CombineRegionWeather(const std::vector<RegionWeatherList>& lists)
    {
        RegionShare out;
        bool any_override = false;
        int top = 0;
        for (const auto& list : lists) {
            out.volcanic = out.volcanic || list.volcanic;
            if (list.override_flag && Finite(list.total_chance, 0.0f) > 0.0f) {
                top = any_override ? (std::max)(top, list.priority) : list.priority;
                any_override = true;
            }
        }

        float total = 0.0f;
        float snow = 0.0f;
        for (const auto& list : lists) {
            const float chance = Finite(list.total_chance, 0.0f);
            if (chance <= 0.0f) {
                continue;
            }
            if (any_override && (!list.override_flag || list.priority != top)) {
                continue;
            }
            total += chance;
            snow += std::clamp(Finite(list.snow_chance, 0.0f), 0.0f, chance);
        }

        if (total > 0.0f) {
            out.has = true;
            out.snow = snow / total;
            out.from_override = any_override;
        }
        return out;
    }

    float RegionMildness(float snow_share, const MapperParams& params)
    {
        const float fraction = Finite(params.chuva_amena_fracao, 0.0f);
        if (!(fraction > 0.0f)) {
            return 0.0f;
        }
        const float share = std::clamp(Finite(snow_share, 0.0f), 0.0f, 1.0f);
        return std::clamp(1.0f - share / fraction, 0.0f, 1.0f);
    }

    CellClimate DeriveCellClimate(const CellSnapshot& cell, const MapperParams& params, float rain_progress)
    {
        CellClimate out;

        if (cell.interior) {
            if (cell.hot_mine) {
                out.ambient_temp = Finite(params.interior_mina_quente, 76.0f);
                out.air_temp = out.ambient_temp;
                out.source = CellSource::InteriorHotMine;
                return out;
            }
            // Interior: sem vento, sem tempo, sem noite. A primeira Location
            // da cadeia que casar alguma regra decide.
            for (const auto& keywords : cell.location_chain) {
                const InteriorKind kind = ClassifyLocation(keywords);
                if (kind != InteriorKind::None) {
                    out.ambient_temp = InteriorValue(kind, params);
                    out.source = CellSource::InteriorLocation;
                    out.air_temp = out.ambient_temp;
                    return out;
                }
            }
            if (cell.has_lighting_template) {
                // Luz quente (vermelha) = lugar aquecido; luz fria (azul) =
                // gelo e pedra. M8: 95.3% dos interiores tem template.
                const float warmth = (static_cast<float>(cell.ambient_r) - static_cast<float>(cell.ambient_b)) / 255.0f;
                out.ambient_temp = params.interior_padrao + warmth * params.luz_amplitude;
                out.source = CellSource::InteriorLighting;
                out.air_temp = out.ambient_temp;
                return out;
            }
            out.ambient_temp = params.interior_padrao;
            out.source = CellSource::InteriorDefault;
            out.air_temp = out.ambient_temp;
            return out;
        }

        // Exterior: a base sai da fracao de neve na lista de tempos - o que
        // a regiao/o clima ESPERA -, e o tempo corrente soma por cima.
        float snow_share = 0.0f;
        if (cell.has_region_weather) {
            snow_share = cell.region_snow_share;
            out.source = CellSource::ExteriorRegion;
        } else if (cell.has_climate_weather) {
            snow_share = cell.climate_snow_share;
            out.source = CellSource::ExteriorClimate;
        } else {
            // Sem lista nenhuma: o proprio tempo corrente estima a fracao.
            snow_share = cell.weather_snow ? 1.0f : 0.0f;
            out.source = CellSource::ExteriorWeatherOnly;
        }
        snow_share = std::clamp(Finite(snow_share, 0.0f), 0.0f, 1.0f);

        const float base = params.exterior_ameno - params.exterior_amplitude_neve * snow_share;
        if (cell.volcanic_region) {
            out.volcanic_region_heat = Finite(params.calor_regiao_vulcanica, 34.0f);
            if (cell.volcanic_water) {
                out.hot_spring_heat = Finite(params.calor_termas, 30.0f);
            }
        }
        const float scale = std::clamp(Finite(params.escala_calor_regional, 1.0f), 0.0f, 2.0f);
        const bool declared = cell.regional_warmth && scale > 0.0f;
        if (declared) {
            out.regional_heat = cell.regional_warmth->daylight * scale;
        }
        const float natural_heat = out.volcanic_region_heat + out.hot_spring_heat + out.regional_heat;
        const bool night = IsNight(cell.game_hour, params);
        // D160 (M5): a clear night is colder than a cloudy one. The same
        // branch that picks `tempo_agradavel` below: snow and rain beat the
        // pleasant flag, and count as cloud.
        const bool clear_sky = !cell.weather_snow && !cell.weather_rain && cell.weather_pleasant;
        const float night_term = night ? (declared ? -cell.regional_warmth->night_drop * scale :
            clear_sky ? params.noite_limpa : params.noite) : 0.0f;
        out.night_term = night_term;
        out.night = night;
        out.night_clear = night && clear_sky;
        out.air_temp = base + night_term + natural_heat;

        float ambient = base;
        if (cell.weather_snow) {
            ambient += params.tempo_neve;
        } else if (cell.weather_rain) {
            ambient += params.tempo_chuva;
        } else if (cell.weather_pleasant) {
            ambient += params.tempo_agradavel;
        }
        ambient += night_term;
        // Fronteira: snow mata, rain fria letal (Frostfall shipwreck: antes
        // de sair do barco ja congela). D160: the caps are parameters, with
        // the same shape. The region cap stands on its own (a share at or
        // over the fraction): it used to sit inside the plain cap, whose
        // condition never holds together with it at the defaults (D161).
        if (cell.weather_snow) {
            ambient = std::min(ambient, params.teto_neve);
            if (snow_share >= params.teto_neve_regiao_fracao) {
                ambient = std::min(ambient, params.teto_neve_regiao);
            }
        }
        // D166: in a mild region the rain cap starts at teto_chuva_ameno and
        // reaches teto_chuva with the steady rain's progress.
        out.mildness = RegionMildness(snow_share, params);
        if (cell.weather_rain) {
            const float progress = std::clamp(Finite(rain_progress, 1.0f), 0.0f, 1.0f);
            const float mild_cap = params.teto_chuva_ameno + (params.teto_chuva - params.teto_chuva_ameno) * progress;
            const float cap = params.teto_chuva + (mild_cap - params.teto_chuva) * out.mildness;
            if (ambient > cap) {
                ambient = cap;
            }
        }
        out.sunny_day = clear_sky && !night;

        const float wind = std::clamp(Finite(cell.weather_wind_speed, 0.0f), 0.0f, 1.0f);
        // D160 (M5): the sun of a clear day, shrinking with the wind.
        if (out.sunny_day) {
            const float sol = std::max(0.0f, Finite(params.sol_dia, 0.0f));
            const float anula = Finite(params.sol_vento_anula, 0.0f);
            const float keep = anula > 0.0f ? std::clamp(1.0f - wind / anula, 0.0f, 1.0f) : 1.0f;
            out.sun_term = sol * keep;
            ambient += out.sun_term;
        }
        out.ambient_temp = ambient + natural_heat;
        out.wind_raw = -wind * params.vento_max;
        return out;
    }

    float CellTemperatureState::Update(std::uint32_t cell_id, float derived, float delta_seconds, const MapperParams& params)
    {
        const float target = Finite(derived, 0.0f);
        const auto it = _current.find(cell_id);
        if (_in_tick && it != _current.end() && _advanced.contains(cell_id)) {
            return it->second; // already moved in this tick
        }
        if (_in_tick) {
            _advanced.insert(cell_id);
        }
        if (it == _current.end() || params.celula_relaxamento_por_segundo <= 0.0f) {
            _current[cell_id] = target;
            return target;
        }
        const float dt = std::max(0.0f, Finite(delta_seconds, 0.0f));
        // Mesma forma composta da D014: estavel para qualquer dt.
        const float keep = std::pow(std::clamp(1.0f - params.celula_relaxamento_por_segundo, 0.0f, 1.0f), dt);
        it->second = target + (it->second - target) * keep;
        return it->second;
    }

    float GroundSnowWeight(float ground_snow, const MapperParams& params)
    {
        const float g = std::clamp(Finite(ground_snow, 0.0f), 0.0f, 1.0f);
        const float lo = Finite(params.neve_chao_inicio, 0.10f);
        const float hi = Finite(params.neve_chao_cheio, 0.80f);
        if (hi <= lo) {
            return g >= hi && g > 0.0f ? 1.0f : 0.0f;
        }
        return std::clamp((g - lo) / (hi - lo), 0.0f, 1.0f);
    }

    float GroundSnowCold(float ambient, float ground_snow, const MapperParams& params)
    {
        const float weight = GroundSnowWeight(ground_snow, params);
        const float floor_temp = Finite(params.neve_chao_teto, -39.0f);
        if (weight <= 0.0f || !std::isfinite(ambient) || ambient <= floor_temp) {
            return ambient;
        }
        return ambient - weight * (ambient - floor_temp);
    }

    float ColdSeaWeight(float sea_share, int floating_ice, const MapperParams& params)
    {
        const float s = std::clamp(Finite(sea_share, 0.0f), 0.0f, 1.0f);
        const float lo = Finite(params.mar_aberto_inicio, 0.20f);
        const float hi = Finite(params.mar_aberto_cheio, 0.70f);
        float sea = 0.0f;
        if (hi <= lo) {
            sea = s >= hi && s > 0.0f ? 1.0f : 0.0f;
        } else {
            sea = std::clamp((s - lo) / (hi - lo), 0.0f, 1.0f);
        }
        const float full = Finite(params.gelo_flutuante_cheio, 24.0f);
        float ice = 0.0f;
        if (floating_ice > 0) {
            ice = full <= 0.0f ? 1.0f : std::clamp(static_cast<float>(floating_ice) / full, 0.0f, 1.0f);
        }
        return (std::max)(sea, ice);
    }

    float IcedGroundShare(float ground_snow, float sea_share, int floating_ice, const MapperParams& params)
    {
        const float g = std::clamp(Finite(ground_snow, 0.0f), 0.0f, 1.0f);
        const float s = std::clamp(Finite(sea_share, 0.0f), 0.0f, 1.0f);
        const float full = Finite(params.gelo_flutuante_cheio, 24.0f);
        if (floating_ice <= 0 || s <= 0.0f) {
            return g;
        }
        const float ice = full <= 0.0f ? 1.0f : std::clamp(static_cast<float>(floating_ice) / full, 0.0f, 1.0f);
        return (std::min)(1.0f, g + s * ice);
    }

    float ColdSeaCold(float ambient, float weight, const MapperParams& params)
    {
        const float w = std::clamp(Finite(weight, 0.0f), 0.0f, 1.0f);
        const float floor_temp = Finite(params.mar_gelado_teto, -30.0f);
        if (w <= 0.0f || !std::isfinite(ambient) || ambient <= floor_temp) {
            return ambient;
        }
        return ambient - w * (ambient - floor_temp);
    }

    float SeaColdFloor(float world_y)
    {
        // Mar do norte SEMPRE congela, sul nunca. Additive ao share: Dawnstar 40k ~-34, Winterhold 60k ~-52.
        if (!std::isfinite(world_y)) return 0.0f;
        if (world_y < 0.0f) return 0.0f;
        if (world_y > 60000.0f) return -52.0f;
        return -52.0f * (world_y / 60000.0f);
    }

    const char* ToString(CellSource source)
    {
        switch (source) {
        case CellSource::InteriorLocation:
            return "interior-location";
        case CellSource::InteriorLighting:
            return "interior-lighting";
        case CellSource::InteriorDefault:
            return "interior-default";
        case CellSource::InteriorHotMine:
            return "interior-hot-mine";
        case CellSource::ExteriorRegion:
            return "exterior-region";
        case CellSource::ExteriorClimate:
            return "exterior-climate";
        case CellSource::ExteriorWeatherOnly:
            return "exterior-weather";
        }
        return "?";
    }
}
