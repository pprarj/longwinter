#include "Mapper/Dump.h"

#include <format>
#include <iterator>

namespace Longwinter::Mapper
{
    using namespace Engine::Thermal;

    const char* ToString(Stage stage)
    {
        switch (stage) {
        case Stage::Morte: return "Morte";
        case Stage::Hipotermia: return "Hipotermia";
        case Stage::Congelando: return "Congelando";
        case Stage::ComFrio: return "ComFrio";
        case Stage::Fresco: return "Fresco";
        case Stage::Morno: return "Morno";
        case Stage::Quente: return "Quente";
        case Stage::Superaquecido: return "Superaquecido";
        case Stage::Exaustao: return "Exaustao";
        case Stage::Desmaio: return "Desmaio";
        }
        return "?";
    }

    const char* ToString(ActorForm form)
    {
        switch (form) {
        case ActorForm::None: return "None";
        case ActorForm::Lobisomem: return "Lobisomem";
        case ActorForm::VampiroComum: return "VampiroComum";
        case ActorForm::VampireLord: return "VampireLord";
        }
        return "?";
    }

    const char* ToString(PlayableRace race)
    {
        switch (race) {
        case PlayableRace::None: return "None";
        case PlayableRace::Nord: return "Nord";
        case PlayableRace::Imperial: return "Imperial";
        case PlayableRace::Breton: return "Breton";
        case PlayableRace::Redguard: return "Redguard";
        case PlayableRace::Altmer: return "Altmer";
        case PlayableRace::Bosmer: return "Bosmer";
        case PlayableRace::Dunmer: return "Dunmer";
        case PlayableRace::Orc: return "Orc";
        case PlayableRace::Khajiit: return "Khajiit";
        case PlayableRace::Argonian: return "Argonian";
        }
        return "?";
    }

    const char* ToString(Difficulty difficulty)
    {
        switch (difficulty) {
        case Difficulty::Basico: return "Basico";
        case Difficulty::Intermediario: return "Intermediario";
        case Difficulty::Realista: return "Realista";
        }
        return "?";
    }

    namespace
    {
        const char* Direction(StageDirection direction)
        {
            switch (direction) {
            case StageDirection::Nenhuma: return "Nenhuma";
            case StageDirection::Esfriando: return "Esfriando";
            case StageDirection::Aquecendo: return "Aquecendo";
            }
            return "?";
        }
    }

    std::string FormatTickDump(const Harvest& harvest, const Assembled& assembled, const ThermalOutput& output)
    {
        const ThermalInput& in = assembled.input;
        std::string line = "TICK";
        auto out = std::back_inserter(line);

        // --- De onde saiu (o que so o jogo confirma: T002, T003, T010) ---
        std::format_to(out, " cell={:08X} interior={:d} source={} derived_ambient={:.2f}",
            harvest.cell.cell_id, harvest.cell.interior, ToString(assembled.cell.source), assembled.cell.ambient_temp);
        // Fracoes de neve lidas (T012); -1 quando a fonte nao existe.
        std::format_to(out, " region_share={:.3f} climate_share={:.3f} region_override={:d}",
            harvest.cell.has_region_weather ? harvest.cell.region_snow_share : -1.0f,
            harvest.cell.has_climate_weather ? harvest.cell.climate_snow_share : -1.0f,
            harvest.cell.region_override);
        std::format_to(out, " volcanic_region={:d} volcanic_region_heat={:.2f} hot_spring_heat={:.2f} water_type={:08X} volcanic_water={:d} water_limit={}",
            harvest.cell.volcanic_region, assembled.cell.volcanic_region_heat, assembled.cell.hot_spring_heat,
            harvest.cell.water_type_id, harvest.cell.volcanic_water,
            assembled.water_temperature_limit ? std::format("{:.2f}", *assembled.water_temperature_limit) : "none");
        std::format_to(out, " heat_profile={:08X} regional_heat={:.2f} night_term={:.2f} sun_term={:.2f}"
                           " lava_form={:08X} lava_distance={:.2f} lava_heat={:.2f}",
            harvest.cell.regional_warmth ? harvest.cell.regional_warmth->form : 0,
            assembled.cell.regional_heat, assembled.cell.night_term, assembled.cell.sun_term,
            harvest.lava ? harvest.lava->form : 0,
            harvest.lava ? harvest.lava->distance_units / kUnitsPerMeter : -1.0f, assembled.lava_heat);
        // D192: snow or ice on the ground around the actor; -1 = no land read.
        std::format_to(out, " ground_snow={:.3f} ground_samples={}",
            harvest.cell.has_ground_snow ? harvest.cell.ground_snow : -1.0f, harvest.cell.ground_samples);
        // D194: the open sea around the actor and the ice placed near it; -1 = not read.
        std::format_to(out, " sea_share={:.3f} sea_samples={} floating_ice={}",
            harvest.cell.has_sea ? harvest.cell.sea_share : -1.0f, harvest.cell.sea_samples,
            harvest.cell.has_floating_ice ? harvest.cell.floating_ice : -1);
        // D206: the snowy-ground share the place used, the iced sea counted in.
        std::format_to(out, " ground_iced={:.3f} place_ambient={:.2f}", assembled.ground_iced, assembled.place_ambient);
        // O abrigo (Fase 3a): grau, material, o piso na escala do alvo, e o
        // lugar que o nucleo recebeu (piso / severidade quando o piso segura)
        // - se o harness nao ve o abrigo, nao testa o abrigo.
        std::format_to(out, " shelter={} shelter_material={} shelter_floor={:.2f} sheltered_ambient={:.2f} shelters_near={}",
            ToString(assembled.shelter.grade),
            assembled.shelter.grade == ShelterGrade::None ? "None" : ToString(assembled.shelter.material),
            assembled.sheltered.shelter_floor, assembled.sheltered.ambient_temp, harvest.shelters.size());
        std::format_to(out, " sunny_day={:d} shelter_sun={:.2f} shelter_heat_offset={:.2f}", assembled.cell.sunny_day,
            assembled.sheltered.shelter_sun, assembled.shelter_heat_offset);
        // Fase 10 Etapa C (D134) - leitores MINIMOS: agua sob os pes + saida interior.
        // Estrada/sombra ADIADOS (veredito B). Sombra = sunny_day acima.
        std::format_to(out, " has_water_flag={:d} near_water={:d} water_height={:.2f} is_swimming={:d} pos_z={:.2f} water_depth={:.2f}",
            harvest.has_water_flag, harvest.near_water, harvest.water_height, harvest.is_swimming, harvest.pos_z, harvest.water_depth);
        // Fase 5: which spell lines were active, and what each one did - the
        // limits make "active" and "did something" two different readings.
        std::format_to(out, " magic_skin_tier={} magic_cooling_tier={} magic_skin={:.2f} magic_cooling={:.2f} magic_env={:.2f}",
            ToString(harvest.magic.skin), ToString(harvest.magic.cooling), assembled.magic.skin,
            assembled.magic.cooling, assembled.magic.environment);
        std::format_to(out, " w_snow={:d} w_rain={:d} w_pleasant={:d} w_wind={:.3f} hour={:.2f}",
            harvest.cell.weather_snow, harvest.cell.weather_rain, harvest.cell.weather_pleasant,
            harvest.cell.weather_wind_speed, harvest.cell.game_hour);
        // D179: the records behind w_rain/w_snow, to tell "it did not rain"
        // from "the reader missed it".
        const auto part = [](const WeatherSample& w) -> std::string {
            if (!w.has_particles) {
                return "none";
            }
            return std::format("{}:{:.1f}", w.particle_rain ? "rain" : "other", w.particle_density);
        };
        std::format_to(out, " w_id={:08X} w_flags=0x{:02X} w_part={} w_fade={:.2f}/{:.2f} w_last={:08X} w_last_flags=0x{:02X} w_last_part={} w_last_fade={:.2f}/{:.2f} w_pct={:.3f} w_fall={}",
            harvest.cell.weather_now.form_id, harvest.cell.weather_now.flags, part(harvest.cell.weather_now),
            harvest.cell.weather_now.begin_fade_in, harvest.cell.weather_now.end_fade_out,
            harvest.cell.weather_last.form_id, harvest.cell.weather_last.flags, part(harvest.cell.weather_last),
            harvest.cell.weather_last.begin_fade_in, harvest.cell.weather_last.end_fade_out,
            harvest.cell.weather_pct, ToString(harvest.cell.weather_fall));
        std::format_to(out, " pieces={} by_material={} by_class={} neutral={}",
            harvest.clothing.size(), assembled.clothing.pieces_by_material,
            assembled.clothing.pieces_by_class, assembled.clothing.pieces_neutral);
        if (const auto& cloak = assembled.clothing.outer_cloak) {
            std::format_to(out, " cloak_outer=\"{}\" cloak_insulation={:.2f} cloak_sealing={:.3f}",
                harvest.clothing[cloak->piece_index].name, cloak->insulation, cloak->sealing);
        }

        // --- ThermalInput, todo campo ---
        std::format_to(out, " ambient_temp={:.2f} wind_raw={:.2f}", in.ambient_temp, in.wind_raw);
        std::format_to(out, " clothing_insulation={:.2f} clothing_sealing={:.3f} clothing_volume={:.2f}",
            in.clothing_insulation, in.clothing_sealing, in.clothing_volume);
        // A ancora da escada (D015): o lugar mais o vento que passa a vedacao.
        const float effective_wind = in.wind_raw * (1.0f - in.clothing_sealing);
        std::format_to(out, " vento_efetivo={:.2f} lugar_mais_vento={:.2f}", effective_wind, in.ambient_temp + effective_wind);
        std::format_to(out, " wetness={:.3f} wet_weight={:.3f} mildness={:.3f} heat_sources={} wet_cold_hold={:d} cold_drying={:.3f}", in.wetness,
            in.wet_weight, assembled.cell.mildness, in.heat_sources.size() + in.external_fire_sources.size(), assembled.wet_cold_hold, assembled.cold_drying);
        // D160: the water's balance, every term (rates per second), what
        // the body paid for it, and the place's sun and night.
        const WetnessStep& w = assembled.wet;
        std::format_to(out, " wet_level={} wet_wetting={:.5f} wet_snow_factor={:.3f} wet_drying={:.5f} dry_base={:.5f} dry_air={:.5f}"
                            " dry_wind={:.5f} dry_sun={:.5f} dry_heat={:.5f} dry_shelter={:.5f} water_band={} water_wetting={:.5f}"
                            " rainwise={:.5f} dry_gear={:.5f}",
            ToString(assembled.wet_level), w.wetting, w.snow_factor, w.drying, w.dry_base, w.dry_still, w.dry_wind, w.dry_sun,
            w.dry_heat, w.dry_shelter, ToString(w.water_band), w.water_wetting, w.rainwise_stopped, w.dry_gear_added);
        std::format_to(out, " wet_drying_held={:d}", w.drying_held); // D264
        std::format_to(out, " f_ar={:.3f} f_vento={:.3f} f_sol={:.3f} evaporation={:.5f} evaporative_cost={:.2f} skin_wind={:.2f}"
                            " wet_cold_held={:d} magic_skin_spare={:.2f}",
            w.air_factor, w.wind_factor, w.sun_factor, w.evaporation, output.evaporative_cost, output.skin_wind, output.wet_cold_held,
            assembled.magic.skin_spare);
        std::format_to(out, " air_temp={:.2f} sun_term={:.2f} night={:d} night_clear={:d}", assembled.cell.air_temp,
            assembled.cell.sun_term, assembled.cell.night, assembled.cell.night_clear);
        for (const auto& source : in.heat_sources) {
            std::format_to(out, " heat={:.1f}@{:.2f}m", source.output, source.distance);
        }
        if (const auto& canvas = harvest.greater_canvas) {
            const char* branch = canvas->fire_units < 0.0f ? "no_fire" : canvas->cover <= 0.0f ? "outside_canvas"
                : canvas->fire_units == canvas->effective_units ? "near_fire" : canvas->cover < 1.0f ? "edge" : "plateau";
            std::format_to(out, " greater_canvas={} greater_cover={:.3f} greater_local=({:.1f},{:.1f},{:.1f})"
                                " greater_fire_u={:.1f} greater_effective_u={:.1f}",
                branch, canvas->cover, canvas->across, canvas->along, canvas->height, canvas->fire_units, canvas->effective_units);
        }
        std::format_to(out, " hot_food_bonus={:.2f} hot_drink_bonus={:.2f} magic_bonus={:.2f}",
            in.hot_food_bonus, in.hot_drink_bonus, in.magic_bonus);
        std::format_to(out, " race={} activity={:.2f} actor_form={} difficulty={}",
            ToString(in.race), in.activity, ToString(in.actor_form), ToString(in.difficulty));
        std::format_to(out, " prev_body_temp={:.3f} prev_exposure_debt={:.3f} prev_frostbite_marker={:d} delta_seconds={:.3f}",
            in.prev_body_temp, in.prev_exposure_debt, in.prev_frostbite_marker, in.delta_seconds);

        // --- ThermalOutput, todo campo ---
        std::format_to(out, " body_temp={:.3f} stage={} stage_changed={:d} stage_direction={}",
            output.body_temp, ToString(output.stage), output.stage_changed, Direction(output.stage_direction));
        std::format_to(out, " exposure_debt={:.3f} frostbite_marker={:d}", output.exposure_debt, output.frostbite_marker);
        // D262: the extreme-cold rule, its share and its brake on the cooling.
        std::format_to(out, " extreme_cold={:.3f} extreme_brake={:.3f}", output.extreme_cold, output.extreme_brake);
        std::format_to(out, " fire_rain_protection={:.3f} fire_rain_warmth={:.2f}",
            output.fire_rain_protection, output.fire_rain_warmth);
        std::format_to(out, " vp_movimento={:.3f} vp_ataque={:.3f} vp_arco={:.3f}",
            output.volume_penalty.movimento, output.volume_penalty.velocidade_ataque_corpo_a_corpo,
            output.volume_penalty.tempo_de_puxar_arco);

        return line;
    }
}
