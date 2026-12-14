#include "Mapper/Assemble.h"

#include "Engine/Thermal/DifficultyTable.h"
#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Food.h"
#include "Mapper/Rest.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Longwinter::Mapper
{
    using namespace Engine::Thermal;

    Assembled Assemble(const Harvest& harvest,
        const ActorThermalState& state,
        CellTemperatureState& cells,
        float delta_seconds,
        const MapperParams& mapper,
        const ThermalParams& thermal,
        bool preview_food)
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
        float open_ambient = place.ambient_temp;
        out.shelter = ResolveShelter(harvest.shelters, mapper);
        const bool under_shelter = out.shelter.grade != ShelterGrade::None;
        // D160 (M5): a shelter shades the general sun (ApplyShelter does it
        // too, for every caller); shaded here, before the coast, so the
        // coast never caps a sun that is then taken off a second time.
        if (under_shelter) {
            place.ambient_temp -= place.sun_term;
            place.sun_term = 0.0f;
        }
        // D192: the snow on the ground around the actor, BEFORE the shelter
        // (D160: the tent's floor and sun hold). It replaces the latitude
        // coast of D160/D186 - the cold comes from the place, not from where
        // it sits on the map.
        // D194: the cold sea, from the same place; the colder of the two wins
        // (two pulls of one place, never one on top of the other).
        if (!harvest.cell.interior) {
            // D206: the sea under floating ice counts as snowy ground.
            const float ground_share = IcedGroundShare(harvest.cell.has_ground_snow ? harvest.cell.ground_snow : 0.0f,
                harvest.cell.has_sea ? harvest.cell.sea_share : 0.0f, harvest.cell.has_floating_ice ? harvest.cell.floating_ice : 0, mapper);
            const bool ground_read = harvest.cell.has_ground_snow || ground_share > 0.0f;
            const float sea_weight = ColdSeaWeight(harvest.cell.has_sea ? harvest.cell.sea_share : 0.0f,
                harvest.cell.has_floating_ice ? harvest.cell.floating_ice : 0, mapper);
            const auto terrain_air = [&](float air) {
                const float ground = ground_read ? GroundSnowCold(air, ground_share, mapper) : air;
                return (std::min)(ground, ColdSeaCold(air, sea_weight, mapper));
            };
            place.ambient_temp = terrain_air(place.ambient_temp);
            open_ambient = under_shelter ? terrain_air(open_ambient) : place.ambient_temp;
            out.ground_iced = ground_share;
        }
        // Local lava uses the heat-source falloff but heats the ambient air.
        // Keep this outside the per-cell cache and capped fire contribution.
        if (harvest.lava && std::isfinite(harvest.lava->distance_units) && harvest.lava->distance_units >= 0.0f) {
            const float meters = harvest.lava->distance_units / kUnitsPerMeter;
            if (meters <= mapper.raio_busca_metros) {
                const float strength = std::isfinite(mapper.calor_lava) ? std::clamp(mapper.calor_lava, 0.0f, 150.0f) : 0.0f;
                out.lava_heat = HeatAtDistance({ strength, meters }, thermal);
                place.ambient_temp += out.lava_heat;
                open_ambient += out.lava_heat;
            }
        }
        out.place_ambient = place.ambient_temp;
        out.sheltered = ApplyShelter(place, out.shelter, in.difficulty, mapper);
        if (!harvest.cell.interior && open_ambient < 0.0f &&
            out.shelter.model == TentModel::Conjurado && out.shelter.grade == ShelterGrade::Avancada) {
            // The field and the veil reduce the cold of the local air once.
            // Existing wind protection is independent of this air correction.
            const float relief = harvest.lesser_canvas ? 23.0f : 13.0f;
            out.sheltered.ambient_temp = std::max(out.sheltered.ambient_temp,
                ApplyColdRelief(place.ambient_temp, relief));
        }
        in.ambient_temp = out.sheltered.ambient_temp;
        in.wind_raw = out.sheltered.wind_raw;
        in.open_sky = !harvest.cell.interior && !under_shelter; // D262
        if (out.shelter.model == TentModel::Proprio && out.shelter.grade == ShelterGrade::Especial &&
            out.shelter.material == ShelterMaterial::Forrada) {
            in.cold_shelter_floor = state.body_temp <= kStageBorders[1] ? state.body_temp : kStageBorders[1] + 0.01f;
        }
        in.wet_hold_released = under_shelter && MaterialValuesOf(out.shelter.material, mapper).solta_molhado; // D335

        if (out.shelter.model == TentModel::Conjurado) {
            in.cold_shelter_floor = kStageBorders[3] + 0.01f;
        }

        // Agua: margem molhada NAO cura (afterglow). D160: a margem so no
        // exterior; a costa fria foi para antes do abrigo.
        const bool volcanic_water = !harvest.cell.interior && harvest.cell.volcanic_region && harvest.cell.volcanic_water;
        const bool in_water = harvest.activity.swimming || harvest.water_depth > 0.0f;
        const bool water_contact = harvest.activity.swimming ||
            (!harvest.cell.interior && harvest.near_water && state.wetness >= 0.50f &&
                (in_water || state.water_share > 0.0f));
        const bool lava_water = harvest.over_lava_water && out.lava_heat > 0.0f;
        if (water_contact && !lava_water) {
            const float region_share_geo = harvest.cell.has_region_weather ? harvest.cell.region_snow_share
                : harvest.cell.has_climate_weather                           ? harvest.cell.climate_snow_share
                                                                              : 0.0f;
            const float agua_floor = volcanic_water
                ? (std::isfinite(mapper.agua_vulcanica) ? mapper.agua_vulcanica : 35.0f)
                : mapper.agua_base + region_share_geo * mapper.agua_amplitude_neve + SeaColdFloor(harvest.cell.world_y);
            out.water_temperature_limit = agua_floor;
            in.ambient_temp = std::min(in.ambient_temp, agua_floor);
        }
        if (harvest.activity.swimming) {
            in.wind_raw = 0.0f;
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
        const bool inside_conjured = out.shelter.model == TentModel::Conjurado;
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
        env.air_temp = out.cell.air_temp + out.lava_heat;
        env.is_interior = harvest.cell.interior;
        env.wind_speed = (harvest.cell.interior || under_shelter) ? 0.0f : harvest.cell.weather_wind_speed;
        env.sunny_day = out.cell.sunny_day && !under_shelter;
        env.near_heat_line = thermal.molhado_calor_limiar;
        env.water_depth_m = std::max(0.0f, std::isfinite(harvest.water_depth) ? harvest.water_depth : 0.0f) / kUnitsPerMeter;
        const ShelterWetness shelter_wet = ShelterWetnessOf(out.shelter, mapper);
        env.rain_block = out.shelter.model == TentModel::Conjurado ? 1.0f : shelter_wet.rain_block;
        env.snow_block = shelter_wet.snow_block;
        env.shelter_dry = shelter_wet.dry;
        env.ward = WardShare(harvest.magic, mapper); // D286
        if (env.exposed_rain && perk(harvest.perk.rainwise) > 0.0f &&
            (CoveredZones(harvest.clothing)[1] || out.clothing.outer_cloak)) {
            env.rainwise = harvest.perk.rainwise;
        }
        if (perk(harvest.perk.dry_gear) > 0.0f) {
            env.own_fire_heat = SumHeatSources(BuildHeatSources(harvest.heat, mapper, true), thermal);
            env.dry_gear = harvest.perk.dry_gear;
        }
        out.wet = StepWetnessDetailed(state.wetness, in.clothing_sealing, env, dt, mapper);
        in.evaporation = out.wet.evaporation;
        out.water_share = StepWaterShare(state.water_share, state.wetness, out.wet, harvest.activity.swimming); // D337

        // D166: in a mild region the wetness reaches the body by
        // umidade_amena_peso, growing to all of it with the steady rain.
        {
            const float rest = std::clamp(std::isfinite(mapper.umidade_amena_peso) ? mapper.umidade_amena_peso : 1.0f, 0.0f, 1.0f);
            const float mild_weight = rest + (1.0f - rest) * out.rain_progress;
            // D169: the mild weight is for wet clothing on a body in the air.
            // In the water the water itself is on the body - all of it
            // reaches it, whatever region the sea belongs to.
            // D337: and the water that came from a swim or a wade reaches it
            // whole out of the water too - only the sky's share is mild.
            const float water_cold = volcanic_water && water_contact ? *out.water_temperature_limit : out.place_ambient;
            in.wet_weight = WaterWetWeight(out.water_share * ColdWaterFactor(water_cold, mapper),
                harvest.activity.swimming ? 1.0f : 1.0f + (mild_weight - 1.0f) * out.cell.mildness);
            const float rain_in = env.exposed_rain ? std::clamp(1.0f - env.rain_block, 0.0f, 1.0f) : 0.0f;
            const float moved = rain_in > 0.0f ? rain_in * dt : -dt;
            out.rain_seconds = std::clamp(rain_before + moved, 0.0f, rain_span);
        }

        // --- Ator ---
        in.activity = MapActivity(harvest.activity, mapper);
        in.race = MapRace(harvest.race_editor_id);
        in.actor_form = MapForm(harvest.race_editor_id, harvest.has_vampire_keyword);

        // --- Comida e bebida quente: filled below, after the magic (D280) ---
        in.hot_food_bonus = 0.0f;
        in.hot_drink_bonus = 0.0f;

        // --- The lasting spells + perk de magia (Fase 8). ABOVE the shelter
        // offset: the offset reads every heat term, and magic filled below it
        // would scale with the level inside a tent ---
        out.magic = ComputeMagicHeat(harvest.magic, in, out.sheltered, mapper, thermal);
        in.magic_bonus = out.magic.bonus + (inside_conjured ? perk(harvest.perk.conjure) : 0.0f);

        // --- Fase 15 (D280-D282): hot food and drink only fill the cold the
        // body still misses once the magic is counted - never past neutral,
        // so never towards Exhaustion. Gole Aquecido adds to the drink (D153:
        // only with a hot drink running). Nothing at the Basic level, where
        // heat has no influence, unless [Comida] bNoBasico. ABOVE the shelter
        // offset, which reads every heat term ---
        auto external_fires = BuildHeatSources(harvest.external_fires, mapper);
        if ((preview_food || harvest.hot_food_active || harvest.hot_drink_active || harvest.alcohol_active) &&
            HotCounts(in.difficulty, mapper)) {
            const auto food = harvest.hot_food_active ? HotKind::Food : HotKind::None;
            const auto drink = harvest.hot_drink_active ? HotKind::Drink : harvest.alcohol_active ? HotKind::Alcohol : HotKind::None;
            ThermalInput probe = in;
            probe.external_fire_sources = external_fires;
            const HotTaken taken = CapHotHeat(ProfileFor(food, mapper).warmth,
                ProfileFor(drink, mapper, harvest.perk.warm_sip).warmth, std::move(probe), out.sheltered, thermal);
            in.hot_food_bonus = taken.food;
            in.hot_drink_bonus = taken.drink;
            out.food_cold_room = taken.room;
        }

        // D114/D160: what the skin could not spend on warming dries the
        // clothing as heat - the final pass of the balance.
        if (out.magic.skin_spare > 0.0f) {
            env.magic_heat = out.magic.skin_spare;
            out.wet = StepWetnessDetailed(state.wetness, in.clothing_sealing, env, dt, mapper);
        }
        in.wetness = out.wet.wetness;
        in.exposed_to_land_rain = harvest.is_player && in.open_sky && env.exposed_rain && out.wet.wetting > 0.0f &&
            !in_water && !water_contact && harvest.external_cold_tent.grade == ShelterGrade::None;
        out.water_share = StepWaterShare(state.water_share, state.wetness, out.wet, harvest.activity.swimming); // D337: the final pass
        if (in.open_sky && !in_water) {
            in.land_cooling_water_share = out.water_share;
        }
        out.cold_drying = out.wet.air_factor;
        out.wet_level = WetnessLevelOf(in.wetness, mapper);

        // --- Inside a shelter the non-fire heat does not scale with the
        // level (D212: the fire never does). Last, because it reads every
        // heat term filled above ---
        out.shelter_heat_offset = ShelterHeatOffset(NonFireHeat(in), out.sheltered, in.difficulty);
        in.magic_bonus += out.shelter_heat_offset;

        // --- Isolamento dos perks: so do lado frio, julgado no ambiente
        // FINAL do nucleo (o isolamento nao muda o ambiente, entao nao ha
        // volta). Do lado quente o isolamento retem calor, e um perk de frio
        // nao pode esquentar quem ja esta quente ---
        {
            const float env_final = EffectiveEnvironment(in, thermal);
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

        // D289: the cooling wind holds the body - last, on the complete
        // input, so it reads the fire, the shelter and the clothing as the
        // core will.
        if (mapper.magia_vento_segura && harvest.magic.cooling != MagicTier::None) {
            out.magic.hold = CoolingHold(in, thermal, TierDegrees(mapper.magia_vento_segura_fracao, harvest.magic.cooling)); // D338
            in.magic_bonus -= out.magic.hold;
            out.magic.bonus -= out.magic.hold;
        }
        out.wet_cold_hold = WetColdHoldsWarming(in, thermal);

        // The optional signal is consumed only by the final cold target, after
        // the ordinary shelter, wetness, magic and heat paths are finished.
        if (harvest.external_cold_tent.grade != ShelterGrade::None &&
            !under_shelter && !harvest.cell.interior && !water_contact) {
            out.external_cold_cover = true;
            auto cold_place = place;
            // Keep the measured outdoor solar term in ambient_temp. Borrow
            // only the tent's ambient floor and wind protection.
            cold_place.sun_term = 0.0f;
            cold_place.sunny_day = false;
            const auto cover = ApplyShelter(cold_place, harvest.external_cold_tent, in.difficulty, mapper);
            in.external_cold_ambient_gain = std::max(0.0f, cover.ambient_temp - place.ambient_temp);
            in.external_cold_wind_gain = std::max(0.0f, cover.wind_raw - place.wind_raw);
        }
        in.external_fire_sources = std::move(external_fires);
        const float fire_heat = EnvironmentalFireHeat(in, thermal);
        const auto read_air = [fire_heat, &thermal](float air) {
            return air + FireWarmth(fire_heat, air, thermal);
        };
        out.thermometer_outdoor = read_air(harvest.cell.interior ? out.place_ambient : open_ambient);
        out.thermometer_ambient = out.thermometer_outdoor;
        if (under_shelter && !harvest.cell.interior) {
            float local_air = out.sheltered.ambient_temp;
            if (local_air <= place.ambient_temp) {
                // When the floor did not raise the air, show the canvas or
                // field's wind reduction, without the actor's clothing.
                local_air = ApplyColdRelief(local_air, out.sheltered.wind_raw - place.wind_raw);
            }
            out.thermometer_ambient = read_air(local_air);
        } else if (out.external_cold_cover && out.place_ambient < 0.0f) {
            // Reconstruct the air under the canvas from the unscaled floor
            // and remaining wind. The fire can still warm that air after the
            // canvas has relieved its share of the cold.
            const float covered_air = ApplyColdRelief(out.place_ambient + in.wind_raw,
                in.external_cold_ambient_gain + in.external_cold_wind_gain);
            // The legacy thermometer omits outdoor wind. Never show a cooling
            // step just because the optional canvas adds that comparison.
            out.thermometer_ambient = std::max(out.thermometer_outdoor, read_air(covered_air));
        }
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

    RestoredThermal RestoreThermal(float saved_body, float saved_wetness, float saved_rain, float rain_span_seconds,
        float saved_water_share)
    {
        const auto finite = [](float v) { return std::isfinite(v) ? v : 0.0f; };
        const float span = std::max(0.0f, finite(rain_span_seconds));
        RestoredThermal out;
        out.body_temp = std::clamp(finite(saved_body), -100.0f, 100.0f);
        out.wetness = std::clamp(finite(saved_wetness), 0.0f, 1.0f);
        out.rain_seconds = std::clamp(finite(saved_rain), 0.0f, span);
        out.water_share = std::clamp(finite(saved_water_share), 0.0f, 1.0f);
        return out;
    }

    Apply::ShelterKind ReadingShelterOf(const Assembled& assembled, bool interior, bool in_field)
    {
        using Apply::ShelterKind;
        if (interior) {
            return ShelterKind::Indoors;
        }
        if (in_field) {
            return ShelterKind::Conjured;
        }
        if (assembled.shelter.grade == ShelterGrade::Improvisada) {
            return ShelterKind::MakeshiftTent;
        }
        if (assembled.shelter.grade != ShelterGrade::None) {
            return ShelterKind::Tent;
        }
        return assembled.external_cold_cover ? ShelterKind::ExternalColdTent : ShelterKind::Open;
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
        next.water_share = assembled.water_share;
        return next;
    }
}
