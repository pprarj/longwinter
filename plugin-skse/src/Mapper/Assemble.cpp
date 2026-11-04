#include "Mapper/Assemble.h"

#include "Engine/Thermal/DifficultyTable.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Rest.h"

#include <algorithm>
#include <cmath>

namespace Longwinter::Mapper
{
    using namespace Engine::Thermal;

    Assembled Assemble(const Harvest& harvest,
        const ActorThermalState& state,
        CellTemperatureState& cells,
        float delta_seconds,
        const MapperParams& mapper,
        const ThermalParams& thermal)
    {
        Assembled out;
        ThermalInput& in = out.input;

        const float dt = std::clamp(std::isfinite(delta_seconds) ? delta_seconds : 0.0f, 0.0f, mapper.tique_delta_maximo);

        // --- Nivel: o padrao (o harness o troca por [Debug] iNivel, D021).
        // Vem primeiro porque o piso do abrigo e dividido pela severidade ---
        in.difficulty = mapper.nivel <= 0 ? Difficulty::Basico
            : mapper.nivel >= 2          ? Difficulty::Realista
                                         : Difficulty::Intermediario;

        // --- Ambiente: derivado, depois pelo estado da celula, e por fim o
        // abrigo em que o ator esta (Fase 3a). O abrigo e do ator, nao da
        // celula: entra DEPOIS do estado por celula, para uma tenda montada
        // nao esquentar a celula inteira para quem esta fora dela ---
        // D166: the steady-rain clock, read before this tick (its progress
        // shapes this tick) and moved after it.
        const float rain_span = std::max(0.0f, std::isfinite(mapper.chuva_amena_minutos) ? mapper.chuva_amena_minutos : 0.0f) * 60.0f;
        const float rain_before = std::isfinite(state.rain_seconds) ? std::clamp(state.rain_seconds, 0.0f, rain_span) : 0.0f;
        out.rain_progress = rain_span > 0.0f ? rain_before / rain_span : 1.0f;
        out.cell = DeriveCellClimate(harvest.cell, mapper, out.rain_progress);
        CellClimate place = out.cell;
        place.ambient_temp = cells.Update(harvest.cell.cell_id, out.cell.ambient_temp, dt, mapper);
        out.shelter = ResolveShelter(harvest.shelters, mapper);
        const bool under_shelter = out.shelter.grade != ShelterGrade::None;
        // D160 (M5): a shelter shades the general sun (ApplyShelter does it
        // too, for every caller); shaded here, before the coast, so the
        // coast never caps a sun that is then taken off a second time.
        if (under_shelter) {
            place.ambient_temp -= place.sun_term;
            place.sun_term = 0.0f;
        }
        // D160: the cold coast, BEFORE the shelter - the tent's floor and
        // sun hold on the northern coast (it used to run after, and undo
        // them).
        if (!harvest.cell.interior) {
            const float coast_spread = SeaColdFloor(harvest.cell.world_y) * mapper.costa_fator;
            if (coast_spread < mapper.costa_limiar && place.ambient_temp > coast_spread) {
                place.ambient_temp = coast_spread;
            }
        }
        out.sheltered = ApplyShelter(place, out.shelter, in.difficulty, mapper);
        in.ambient_temp = out.sheltered.ambient_temp;
        in.wind_raw = out.sheltered.wind_raw;

        // Agua: margem molhada NAO cura (afterglow). D160: a margem so no
        // exterior; a costa fria foi para antes do abrigo.
        {
            const float region_share_geo = harvest.cell.has_region_weather ? harvest.cell.region_snow_share
                : harvest.cell.has_climate_weather                           ? harvest.cell.climate_snow_share
                                                                              : 0.0f;
            const float agua_floor = mapper.agua_base + region_share_geo * mapper.agua_amplitude_neve + SeaColdFloor(harvest.cell.world_y);
            if (harvest.activity.swimming) {
                in.ambient_temp = std::min(in.ambient_temp, agua_floor);
                in.wind_raw = 0.0f;
            } else if (!harvest.cell.interior && state.wetness >= 0.50f && harvest.near_water) {
                in.ambient_temp = std::min(in.ambient_temp, agua_floor);
            }
        }

        // --- Roupa + perks de sobrevivencia (Fase 8, D136) ---
        out.clothing = MapClothing(harvest.clothing, mapper);
        // O custo nao toca volume (G4/Q33) - repassado pela rua errada seria o
        // modo silencioso desta fase quebrar.
        // Os perks entram abaixo, cada um no seu contexto (D153).
        in.clothing_insulation = out.clothing.insulation;
        in.clothing_sealing = std::clamp(out.clothing.sealing, 0.0f, 1.0f);
        in.clothing_volume = out.clothing.volume;

        // --- Calor ---
        in.heat_sources = BuildHeatSources(harvest.heat, mapper);

        // --- Contexto dos perks (D153). Um perk so vale onde o nome dele
        // promete: o que guarda o frio so do lado frio (do lado quente a
        // mesma roupa RETEM calor), o da fogueira so com a fogueira, o do
        // acampamento so no acampamento, o do abrigo conjurado so dentro
        // dele, o da bebida quente so com bebida quente ativa ---
        const float camp_radius = std::max(0.0f, mapper.acampamento_raio_metros) * kUnitsPerMeter;
        const bool campfire_near = std::isfinite(harvest.campfire_distance_units) && harvest.campfire_distance_units >= 0.0f
                                && harvest.campfire_distance_units <= camp_radius;
        const bool in_camp = ResolveCampComfort(harvest.camp_pieces, harvest.conjured, campfire_near, mapper).in_camp;
        bool inside_conjured = false;
        if (out.shelter.grade != ShelterGrade::None) {
            const float shelter_radius = std::max(0.0f, GradeValuesOf(out.shelter.grade, mapper).raio_metros) * kUnitsPerMeter;
            for (const auto& piece : harvest.conjured) {
                if (std::isfinite(piece.distance_units) && std::abs(piece.distance_units) <= shelter_radius) {
                    inside_conjured = true;
                }
            }
        }
        const auto perk = [](float value) { return std::isfinite(value) ? std::max(0.0f, value) : 0.0f; };
        // O lado da vedacao: o ambiente antes de qualquer perk (sem bebida,
        // sem magia). A magia nunca o cruza, entao o sinal e o lado.
        const bool cold_before_perks = EnvironmentWithoutMagic(in, out.sheltered, thermal) < 0.0f;
        if (cold_before_perks) {
            const float sealing = perk(harvest.perk.sealing) + (in_camp ? perk(harvest.perk.rest) : 0.0f);
            in.clothing_sealing = std::clamp(in.clothing_sealing + sealing, 0.0f, 1.0f);
        }

        // --- Umidade (D160): the balance of this tick. A first pass gives
        // what the body pays for the drying (the cost reads neither the heat
        // received nor the magic, so the skin's spare, computed below with
        // the cost in it, cannot change it); the final pass adds the skin's
        // spare as heat. The sealing perk above was judged without the cost:
        // it reads the side, and the cost only deepens the cold side ---
        WetnessEnvironment env;
        env.swimming = harvest.activity.swimming;
        env.exposed_rain = !harvest.cell.interior && harvest.cell.weather_rain;
        env.exposed_snow = !harvest.cell.interior && harvest.cell.weather_snow;
        env.heat_received = SumHeatSources(in.heat_sources, thermal);
        env.ambient_temp = in.ambient_temp; // D157: the place after shelter and water
        env.air_temp = out.cell.air_temp;
        env.is_interior = harvest.cell.interior;
        env.wind_speed = (harvest.cell.interior || under_shelter) ? 0.0f : harvest.cell.weather_wind_speed;
        env.sunny_day = out.cell.sunny_day && !under_shelter;
        env.near_heat_line = thermal.molhado_calor_limiar;
        const ShelterWetness shelter_wet = ShelterWetnessOf(out.shelter, mapper);
        env.rain_block = shelter_wet.rain_block;
        env.snow_block = shelter_wet.snow_block;
        env.shelter_dry = shelter_wet.dry;
        out.wet = StepWetnessDetailed(state.wetness, in.clothing_sealing, env, dt, mapper);
        in.evaporation = out.wet.evaporation;

        // D166: in a mild region the wetness reaches the body by
        // umidade_amena_peso, growing to all of it with the steady rain.
        {
            const float rest = std::clamp(std::isfinite(mapper.umidade_amena_peso) ? mapper.umidade_amena_peso : 1.0f, 0.0f, 1.0f);
            const float mild_weight = rest + (1.0f - rest) * out.rain_progress;
            // D169: the mild weight is for wet clothing on a body in the air.
            // In the water the water itself is on the body - all of it
            // reaches it, whatever region the sea belongs to.
            in.wet_weight = harvest.activity.swimming ? 1.0f : 1.0f + (mild_weight - 1.0f) * out.cell.mildness;
            const float rain_in = env.exposed_rain ? std::clamp(1.0f - env.rain_block, 0.0f, 1.0f) : 0.0f;
            const float moved = rain_in > 0.0f ? rain_in * dt : -dt;
            out.rain_seconds = std::clamp(rain_before + moved, 0.0f, rain_span);
        }

        // --- Ator ---
        in.activity = MapActivity(harvest.activity, mapper);
        in.race = MapRace(harvest.race_editor_id);
        in.actor_form = MapForm(harvest.race_editor_id, harvest.has_vampire_keyword);

        // --- Comida e bebida: hot_drink cresce com perk (Fase 8) ---
        in.hot_food_bonus = 0.0f;
        in.hot_drink_bonus = harvest.hot_drink_active ? perk(harvest.perk.warm_sip) : 0.0f;

        // --- The lasting spells + perk de magia (Fase 8). ABOVE the shelter
        // offset: the offset reads every heat term, and magic filled below it
        // would scale with the level inside a tent ---
        out.magic = ComputeMagicHeat(harvest.magic, in, out.sheltered, mapper, thermal);
        in.magic_bonus = out.magic.bonus + (inside_conjured ? perk(harvest.perk.conjure) : 0.0f);

        // D114/D160: what the skin could not spend on warming dries the
        // clothing as heat - the final pass of the balance.
        if (out.magic.skin_spare > 0.0f) {
            env.magic_heat = out.magic.skin_spare;
            out.wet = StepWetnessDetailed(state.wetness, in.clothing_sealing, env, dt, mapper);
        }
        in.wetness = out.wet.wetness;
        out.cold_drying = out.wet.air_factor;
        out.wet_level = WetnessLevelOf(in.wetness, mapper);

        // --- Inside a shelter the heat received does not scale with the
        // level. Last, because it reads every heat term filled above ---
        out.shelter_heat_offset = ShelterHeatOffset(HeatReceived(in, thermal), out.sheltered, in.difficulty);
        in.magic_bonus += out.shelter_heat_offset;

        // --- Isolamento dos perks: so do lado frio, julgado no ambiente
        // FINAL do nucleo (o isolamento nao muda o ambiente, entao nao ha
        // volta). Do lado quente o isolamento retem calor, e um perk de frio
        // nao pode esquentar quem ja esta quente ---
        {
            const float sealing = std::clamp(in.clothing_sealing, 0.0f, 1.0f);
            const float severity = GetDifficultyMultipliers(in.difficulty).severidade_ambiente;
            const float env_final = (in.ambient_temp + in.wind_raw * (1.0f - sealing) + HeatReceived(in, thermal)
                                        - EvaporativeCost(in.evaporation, thermal) * in.wet_weight) * severity;
            if (std::isfinite(env_final) && env_final < 0.0f) {
                in.clothing_insulation += perk(harvest.perk.tenacity) + (campfire_near ? perk(harvest.perk.hearth) : 0.0f);
            }
        }

        // --- Estado anterior e o tique ---
        in.prev_body_temp = state.body_temp;
        in.prev_exposure_debt = state.exposure_debt;
        in.prev_frostbite_marker = state.frostbite_marker;
        in.is_swimming = harvest.activity.swimming;
        in.delta_seconds = dt;
        out.wet_cold_hold = WetColdHoldsWarming(in, thermal);

        return out;
    }

    ThermalOutput ProjectSettled(const ThermalInput& input, const ThermalOutput& output, const ThermalParams& thermal)
    {
        ThermalInput probe = input;
        probe.prev_body_temp = output.body_temp;
        probe.prev_exposure_debt = output.exposure_debt;
        probe.prev_frostbite_marker = output.frostbite_marker;
        probe.delta_seconds = thermal.tique_segundos * 100000.0f;
        return Tick(probe, thermal);
    }

    ActorThermalState Advance(const ThermalInput& input, const ThermalOutput& output)
    {
        ActorThermalState next;
        next.body_temp = output.body_temp;
        next.exposure_debt = output.exposure_debt;
        next.frostbite_marker = output.frostbite_marker;
        next.wetness = input.wetness;
        return next;
    }

    ActorThermalState Advance(const Assembled& assembled, const ThermalOutput& output)
    {
        ActorThermalState next = Advance(assembled.input, output);
        next.rain_seconds = assembled.rain_seconds;
        return next;
    }
}
