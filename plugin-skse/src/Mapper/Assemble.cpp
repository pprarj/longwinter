#include "Mapper/Assemble.h"

#include "Engine/Thermal/DifficultyTable.h"
#include "Engine/Thermal/ThermalModel.h"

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
        out.cell = DeriveCellClimate(harvest.cell, mapper);
        CellClimate place = out.cell;
        place.ambient_temp = cells.Update(harvest.cell.cell_id, out.cell.ambient_temp, dt, mapper);
        out.shelter = ResolveShelter(harvest.shelters, mapper);
        out.sheltered = ApplyShelter(place, out.shelter, in.difficulty, mapper);
        in.ambient_temp = out.sheltered.ambient_temp;
        in.wind_raw = out.sheltered.wind_raw;

        // --- Roupa + perks de sobrevivencia (Fase 8, D136) ---
        out.clothing = MapClothing(harvest.clothing, mapper);
        // O custo nao toca volume (G4/Q33) - repassado pela rua errada seria o
        // modo silencioso desta fase quebrar.
        in.clothing_insulation = out.clothing.insulation + std::max(0.0f, harvest.perk.insulation);
        in.clothing_sealing = std::clamp(out.clothing.sealing + harvest.perk.sealing, 0.0f, 1.0f);
        in.clothing_volume = out.clothing.volume;

        // --- Calor ---
        in.heat_sources = BuildHeatSources(harvest.heat, mapper);

        // --- Umidade: estado andado neste tique ---
        WetnessEnvironment env;
        env.swimming = harvest.activity.swimming;
        env.exposed_rain = !harvest.cell.interior && harvest.cell.weather_rain;
        env.exposed_snow = !harvest.cell.interior && harvest.cell.weather_snow;
        env.heat_received = SumHeatSources(in.heat_sources, thermal);
        const ShelterWetness shelter_wet = ShelterWetnessOf(out.shelter, mapper);
        env.rain_block = shelter_wet.rain_block;
        env.snow_block = shelter_wet.snow_block;
        env.shelter_dry = shelter_wet.dry;
        in.wetness = StepWetness(state.wetness, in.clothing_sealing, env, dt, mapper);

        // --- Ator ---
        in.activity = MapActivity(harvest.activity, mapper);
        in.race = MapRace(harvest.race_editor_id);
        in.actor_form = MapForm(harvest.race_editor_id, harvest.has_vampire_keyword);

        // --- Comida e bebida: hot_drink cresce com perk (Fase 8) ---
        in.hot_food_bonus = 0.0f;
        in.hot_drink_bonus = std::max(0.0f, harvest.perk.hot_drink);

        // --- The lasting spells + perk de magia (Fase 8). ABOVE the shelter
        // offset: the offset reads every heat term, and magic filled below it
        // would scale with the level inside a tent ---
        out.magic = ComputeMagicHeat(harvest.magic, in, out.sheltered, mapper, thermal);
        in.magic_bonus = out.magic.bonus + std::max(0.0f, harvest.perk.magic);

        // --- Inside a shelter the heat received does not scale with the
        // level. Last, because it reads every heat term filled above ---
        out.shelter_heat_offset = ShelterHeatOffset(HeatReceived(in, thermal), out.sheltered, in.difficulty);
        in.magic_bonus += out.shelter_heat_offset;

        // --- Estado anterior e o tique ---
        in.prev_body_temp = state.body_temp;
        in.prev_exposure_debt = state.exposure_debt;
        in.prev_frostbite_marker = state.frostbite_marker;
        in.delta_seconds = dt;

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
}
