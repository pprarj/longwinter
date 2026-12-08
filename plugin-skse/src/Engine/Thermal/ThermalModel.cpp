#include "Engine/Thermal/ThermalModel.h"

#include "Engine/Thermal/DifficultyTable.h"
#include "Engine/Thermal/RacialTable.h"
#include "Engine/Thermal/StageTable.h"

#include <algorithm>
#include <cmath>

namespace Longwinter::Engine::Thermal
{
    namespace
    {
        constexpr float kBodyTempMin = -100.0f;
        constexpr float kBodyTempMax = 100.0f;
        constexpr float kComfortBand = 25.0f;      // Fresco/Morno: "em conforto" (Q20)
        constexpr float kExposureThreshold = 50.0f; // Q20: acumula so acima disto

        float SanitizeFinite(float value, float fallback)
        {
            return std::isfinite(value) ? value : fallback;
        }

        float Clamp(float value, float lo, float hi)
        {
            return std::min(hi, std::max(lo, value));
        }

        // The body after `ticks` nominal ticks moving from `from` toward `to`
        // at `rate` per tick.
        //
        // Forma composta, e nao linear: N tiques de `taxa` equivalem a um
        // tique de fator N. A forma linear (taxa * fator_tempo) passava de 1
        // com delta grande e fazia o corpo ULTRAPASSAR o alvo - oscilando e
        // divergindo acima de 2. Com delta real
        // vindo do jogo, um engasgo de carga bastava.
        float Approach(float from, float to, float rate, float ticks)
        {
            const float taxa_por_tique = Clamp(rate, 0.0f, 1.0f);
            const float fracao = 1.0f - std::pow(1.0f - taxa_por_tique, ticks);
            return from + (to - from) * fracao;
        }

        // Warming, with the rate switching at the comfort band's lower edge:
        // `rate_recover` below it, `rate_heat` from it up. A tick that crosses
        // the edge is split where it crosses - the recovery rate spends the
        // time it needs to reach the edge, and the heat rate gets the rest -
        // so N short ticks and one long one still land on the same body
        // temperature, on either side of the edge and across it.
        float WarmAcrossComfortEdge(float from, float to, float rate_recover, float rate_heat, float ticks)
        {
            constexpr float edge = -kComfortBand;
            if (from >= edge) {
                return Approach(from, to, rate_heat, ticks);
            }
            if (to <= edge) {
                return Approach(from, to, rate_recover, ticks);
            }

            const float r = Clamp(rate_recover, 0.0f, 1.0f);
            if (r <= 0.0f) {
                return from; // never leaves the cold side, as with a zero rate anywhere
            }
            // Fraction of the way to the target that the edge sits at, in (0, 1).
            const float to_edge = (edge - from) / (to - from);
            const float ticks_to_edge = r >= 1.0f ? 0.0f : std::log(1.0f - to_edge) / std::log(1.0f - r);
            if (ticks <= ticks_to_edge) {
                return Approach(from, to, r, ticks);
            }
            return Approach(edge, to, rate_heat, ticks - ticks_to_edge);
        }
    }

    float HeatAtDistance(const ThermalHeatSource& source, const ThermalParams& params)
    {
        const float distance = std::max(0.0f, SanitizeFinite(source.distance, 0.0f));
        const float output = SanitizeFinite(source.output, 0.0f);
        // Quadratic falloff gives nearby heat a short tail.
        const float falloff = 1.0f + distance * distance * params.calor_queda_por_distancia;
        return output / falloff;
    }

    float SumHeatSources(const ThermalHeatSources& sources, const ThermalParams& params)
    {
        float total = 0.0f;
        for (const auto& source : sources) {
            total += HeatAtDistance(source, params);
        }
        return total;
    }

    float EnvironmentalFireHeat(const ThermalInput& input, const ThermalParams& params)
    {
        return SumHeatSources(input.heat_sources, params) + SumHeatSources(input.external_fire_sources, params);
    }

    float ApplyColdRelief(float environment, float relief)
    {
        return environment < 0.0f && relief > 0.0f ? std::min(0.0f, environment + relief) : environment;
    }

    float HeatRetention(float insulation, const ThermalParams& params)
    {
        const float safe = std::max(0.0f, SanitizeFinite(insulation, 0.0f));
        const float maximo = std::max(0.0f, SanitizeFinite(params.calor_retido_maximo, 0.0f));
        const float meia = std::max(0.0f, SanitizeFinite(params.calor_retido_meia, 0.0f));
        if (safe <= 0.0f || maximo <= 0.0f) {
            return 0.0f;
        }
        if (meia <= 0.0f) {
            return maximo; // degenerate half-point: any clothing retains the maximum
        }
        return maximo * safe / (safe + meia);
    }

    float EffectiveInsulation(const ThermalInput& input, float wet_body, const ThermalParams& params)
    {
        const float clothing = std::max(0.0f, SanitizeFinite(input.clothing_insulation, 0.0f));
        const float wet = Clamp(SanitizeFinite(wet_body, 0.0f), 0.0f, 1.0f);
        float insulation = clothing * (1.0f - WetInsulationLoss(wet, params));
        if (input.is_swimming) {
            insulation = std::min(insulation, clothing * Clamp(SanitizeFinite(params.roupa_na_agua, 0.0f), 0.0f, 1.0f));
        }
        return insulation;
    }

    float WetInsulationLoss(float wet_body, const ThermalParams& params)
    {
        const float wet = Clamp(SanitizeFinite(wet_body, 0.0f), 0.0f, 1.0f);
        if (wet <= 0.0f) {
            return 0.0f;
        }
        const float most = Clamp(SanitizeFinite(params.perda_por_molhado, 0.0f), 0.0f, 1.0f);
        const float curve = std::max(0.0f, SanitizeFinite(params.perda_molhado_curva, 1.0f));
        return Clamp(most * std::pow(wet, curve), 0.0f, 1.0f);
    }

    float ClothedTarget(float env, float insulation, const ThermalParams& params, float wet_body)
    {
        const float safe_env = SanitizeFinite(env, 0.0f);
        const float safe_insulation = std::max(0.0f, SanitizeFinite(insulation, 0.0f));
        if (safe_env < 0.0f) {
            const float teto = Clamp(SanitizeFinite(params.isolamento_teto, 0.88f), 0.0f, 1.0f);
            const float max_block = -safe_env * teto;
            return safe_env + std::min(safe_insulation, max_block);
        }
        const float wet = Clamp(SanitizeFinite(wet_body, 0.0f), 0.0f, 1.0f);
        const float cools = std::max(0.0f, SanitizeFinite(params.molhado_resfria_calor, 0.0f));
        return safe_env * std::max(0.0f, 1.0f + HeatRetention(safe_insulation, params) - wet * cools);
    }

    ThermalParams RestedParams(const ThermalParams& params, float prev_body_temp)
    {
        ThermalParams out = params;
        const float bonus = std::max(0.0f, SanitizeFinite(params.descanso_bonus_aquecer, 0.0f));
        const float reducao = Clamp(SanitizeFinite(params.descanso_reducao_divida, 0.0f), 0.0f, 1.0f);
        // So do lado frio: do lado quente, aquecer mais rapido e superaquecer
        // mais rapido, e o descanso nao pode piorar quem ja esquenta demais.
        if (SanitizeFinite(prev_body_temp, 0.0f) < 0.0f) {
            out.taxa_aquecer = params.taxa_aquecer * (1.0f + bonus);
        }
        out.divida_acumulo_por_grau_segundo = params.divida_acumulo_por_grau_segundo * (1.0f - reducao);
        return out;
    }

    VolumePenalty ComputeVolumePenalty(float volume, const ThermalParams& params)
    {
        const float safe_volume = std::max(0.0f, SanitizeFinite(volume, 0.0f));
        const float excess = std::max(0.0f, safe_volume - params.volume_limiar);
        const float penalty = excess * params.volume_fator;

        // N-2/Q31/Q33: mesma penalidade nos tres eixos - o documento da
        // Fase 1 da um Limiar e um Fator so, sem peso diferente por eixo.
        VolumePenalty out;
        out.movimento = penalty;
        out.velocidade_ataque_corpo_a_corpo = penalty;
        out.tempo_de_puxar_arco = penalty;
        return out;
    }

    bool WetColdHoldsWarming(const ThermalInput& input, const ThermalParams& params)
    {
        if (input.wet_hold_released) {
            return false; // D335: a lined tent lets wet clothing warm
        }
        const float wetness = Clamp(SanitizeFinite(input.wetness, 0.0f), 0.0f, 1.0f)
                            * Clamp(SanitizeFinite(input.wet_weight, 1.0f), 0.0f, 1.0f);
        const float wet_line = SanitizeFinite(params.molhado_sem_recuperar, 2.0f);
        if (wetness <= 0.0f || wetness < wet_line) {
            return false;
        }
        const float ambient = SanitizeFinite(input.ambient_temp, 0.0f);
        if (!(ambient < SanitizeFinite(params.molhado_frio_limiar, 0.0f))) {
            return false;
        }
        return SumHeatSources(input.heat_sources, params) < SanitizeFinite(params.molhado_calor_limiar, 5.0f);
    }

    float EvaporativeCost(float evaporation, const ThermalParams& params)
    {
        const float rate = std::max(0.0f, SanitizeFinite(evaporation, 0.0f));
        const float maximo = std::max(0.0f, SanitizeFinite(params.custo_secar_maximo, 0.0f));
        if (rate <= 0.0f || maximo <= 0.0f) {
            return 0.0f;
        }
        const float meia = std::max(0.0f, SanitizeFinite(params.custo_secar_meia, 0.0f));
        if (meia <= 0.0f) {
            return maximo; // degenerate half-point: any drying pays the maximum
        }
        const float per_minute = rate * 60.0f; // custo_secar_meia is per minute
        return maximo * per_minute / (per_minute + meia);
    }

    float HeatReceived(const ThermalInput& input, const ThermalParams& params)
    {
        return EnvironmentalFireHeat(input, params)
            + input.hot_food_bonus
            + input.hot_drink_bonus
            + input.magic_bonus
            + GetRacialThermalBonus(input.race);
    }

    float NonFireHeat(const ThermalInput& input)
    {
        return SanitizeFinite(input.hot_food_bonus, 0.0f)
            + SanitizeFinite(input.hot_drink_bonus, 0.0f)
            + SanitizeFinite(input.magic_bonus, 0.0f)
            + GetRacialThermalBonus(input.race);
    }

    float FireWarmth(float fire_heat, float base_env, const ThermalParams& params)
    {
        const float fire = SanitizeFinite(fire_heat, 0.0f);
        if (fire <= 0.0f) {
            return fire;
        }
        const float teto = SanitizeFinite(params.teto_fogo, 36.0f);
        const float room = std::max(0.0f, teto - SanitizeFinite(base_env, 0.0f));
        return std::min(fire, room);
    }

    float EffectiveEnvironment(const ThermalInput& input, const ThermalParams& params)
    {
        const DifficultyMultipliers mult = GetDifficultyMultipliers(input.difficulty);
        const float severity = SanitizeFinite(mult.severidade_ambiente, 1.0f);
        const float sealing = Clamp(SanitizeFinite(input.clothing_sealing, 0.0f), 0.0f, 1.0f);
        const float wet_weight = Clamp(SanitizeFinite(input.wet_weight, 1.0f), 0.0f, 1.0f);
        const float vento_efetivo = SanitizeFinite(input.wind_raw, 0.0f) * (1.0f - sealing);
        // D160 (M2): drying costs heat, beside the wind - in the target,
        // never in the accumulator (Q25).
        const float custo_secar = EvaporativeCost(SanitizeFinite(input.evaporation, 0.0f), params) * wet_weight;
        const float world = (SanitizeFinite(input.ambient_temp, 0.0f) + vento_efetivo - custo_secar
                                + GetRacialThermalBonus(input.race)) * severity;
        const float fire = FireWarmth(EnvironmentalFireHeat(input, params), world, params);
        const float taken = (SanitizeFinite(input.hot_food_bonus, 0.0f) + SanitizeFinite(input.hot_drink_bonus, 0.0f)
                                + SanitizeFinite(input.magic_bonus, 0.0f)) * severity;
        const float exposed = world + fire + taken;
        // Keep the same fire calculation and hot-side target. An optional
        // tent reduces only the cold remaining after those terms.
        const float relief = (SanitizeFinite(input.external_cold_ambient_gain, 0.0f)
            + SanitizeFinite(input.external_cold_wind_gain, 0.0f) * (1.0f - sealing)) * severity;
        return ApplyColdRelief(exposed, relief);
    }

    float ExtremeColdPlace(const ThermalInput& input, const ThermalParams& params)
    {
        ThermalInput open = input;
        open.clothing_sealing = 0.0f;
        open.evaporation = 0.0f;
        return EffectiveEnvironment(open, params);
    }

    float ExtremeColdShare(const ThermalInput& input, const ThermalParams& params)
    {
        if (!input.open_sky) {
            return 0.0f;
        }
        const float place = ExtremeColdPlace(input, params);
        const float inicio = SanitizeFinite(params.extremo_inicio, -58.0f);
        const float pleno = SanitizeFinite(params.extremo_pleno, inicio);
        if (!(place < inicio)) {
            return 0.0f;
        }
        if (pleno >= inicio || place <= pleno) {
            return 1.0f;
        }
        return Clamp((inicio - place) / (inicio - pleno), 0.0f, 1.0f);
    }

    ThermalOutput Tick(const ThermalInput& raw_input, const ThermalParams& params)
    {
        // Degenerado: sanear tudo que pode chegar NaN/Inf antes de
        // qualquer conta. O nucleo nao trava nem produz NaN - degrada
        // para o valor neutro.
        ThermalInput input = raw_input;
        input.ambient_temp = SanitizeFinite(input.ambient_temp, 0.0f);
        input.wind_raw = SanitizeFinite(input.wind_raw, 0.0f);
        input.clothing_insulation = std::max(0.0f, SanitizeFinite(input.clothing_insulation, 0.0f));
        input.clothing_sealing = Clamp(SanitizeFinite(input.clothing_sealing, 0.0f), 0.0f, 1.0f);
        input.clothing_volume = std::max(0.0f, SanitizeFinite(input.clothing_volume, 0.0f));
        input.wetness = Clamp(SanitizeFinite(input.wetness, 0.0f), 0.0f, 1.0f);
        input.evaporation = std::max(0.0f, SanitizeFinite(input.evaporation, 0.0f));
        input.wet_weight = Clamp(SanitizeFinite(input.wet_weight, 1.0f), 0.0f, 1.0f);
        // D166: the wetness the body feels (see ThermalInput::wet_weight).
        const float wet_body = input.wetness * input.wet_weight;
        input.hot_food_bonus = SanitizeFinite(input.hot_food_bonus, 0.0f);
        input.hot_drink_bonus = SanitizeFinite(input.hot_drink_bonus, 0.0f);
        input.magic_bonus = SanitizeFinite(input.magic_bonus, 0.0f);
        input.activity = std::max(0.0f, SanitizeFinite(input.activity, 0.0f));
        input.prev_body_temp = Clamp(SanitizeFinite(input.prev_body_temp, 0.0f), kBodyTempMin, kBodyTempMax);
        input.prev_exposure_debt = std::max(0.0f, SanitizeFinite(input.prev_exposure_debt, 0.0f));
        input.delta_seconds = std::max(0.0f, SanitizeFinite(input.delta_seconds, params.tique_segundos));

        ThermalOutput output;
        const Stage prev_stage = ClassifyStage(input.prev_body_temp);

        // Q40: transformar CESSA a progressao sem curar - o estagio
        // congela onde esta e volta a andar ao destransformar - pausa
        // total do tique, nao um multiplicador parcial de severidade.
        if (input.actor_form != ActorForm::None) {
            output.body_temp = input.prev_body_temp;
            output.stage = prev_stage;
            output.stage_changed = false;
            output.stage_direction = StageDirection::Nenhuma;
            output.exposure_debt = input.prev_exposure_debt;
            output.frostbite_marker = input.prev_frostbite_marker;
            output.volume_penalty = ComputeVolumePenalty(input.clothing_volume, params);
            output.skin_wind = input.wind_raw;
            return output;
        }

        const DifficultyMultipliers mult = GetDifficultyMultipliers(input.difficulty);

        // --- Passo 1: o ambiente efetivo ---
        // The difficulty scales what the world does to the body - the place,
        // the wind, the drying, the race, food, drink and magic. D212: NOT
        // the fire. The fires fill the gap up to teto_fogo, on every level,
        // so no number of hearths carries the body past Quente by itself.
        // Inside a shelter the non-fire heat is NOT scaled either; the Mapper
        // hands it over pre-divided (Camp.h), so this stays one formula.
        const float custo_secar = EvaporativeCost(input.evaporation, params) * input.wet_weight;
        const float env = EffectiveEnvironment(input, params);
        output.evaporative_cost = custo_secar;
        output.skin_wind = input.wind_raw;

        // --- Passo 2: o alvo ---
        const float isolamento_efetivo = EffectiveInsulation(input, wet_body, params);

        float t_alvo = ClothedTarget(env, isolamento_efetivo, params, wet_body) + input.activity;

        // A umidade agrava o alvo frio (Q25) - nunca no acumulador.
        if (t_alvo < 0.0f) {
            t_alvo *= (1.0f + wet_body * params.agravo_molhado);
        }

        // D262: extreme cold in the open - past what any clothing holds, the
        // target is pulled down to extremo_alvo and the clothing brakes the
        // cooling instead of setting where it stops.
        const float extreme = ExtremeColdShare(input, params);
        float extreme_brake = 1.0f;
        if (extreme > 0.0f) {
            const float alvo = SanitizeFinite(params.extremo_alvo, -100.0f);
            t_alvo += extreme * (std::min(t_alvo, alvo) - t_alvo);
            float share = 0.0f;
            if (env < 0.0f) {
                const float teto = Clamp(SanitizeFinite(params.isolamento_teto, 0.88f), 0.0f, 1.0f);
                share = std::min(isolamento_efetivo, -env * teto) / -env;
            }
            const float freio = std::max(0.0f, SanitizeFinite(params.extremo_freio, 0.0f));
            extreme_brake = 1.0f + extreme * (1.0f / (1.0f + freio * share) - 1.0f);
        }
        output.extreme_cold = extreme;
        output.extreme_brake = extreme_brake;

        // Choque de agua gelida - Frostfall ColdWaterEffect 40/60/80 + frigid timer 30s:
        // ao entrar na agua fria o alvo cai instantaneo, espelho do hit que no
        // Frostfall te deixa congelando antes de sair do barco (shipwreck 22s desmaio).
        // Nao copia valores/nomes: -18 aqui equivale a empurrar o alvo para perto
        // de -100 quando agua<-15 e molhado, suficiente para 22s->Hipotermia.
        // D160: the magnitude is [Modelo] fChoqueNado.
        if (input.is_swimming && input.wetness >= 0.50f && t_alvo < -15.0f) {
            t_alvo -= std::max(0.0f, SanitizeFinite(params.choque_nado, 0.0f));
        }
        if (!input.is_swimming && input.cold_shelter_floor) {
            t_alvo = (std::max)(t_alvo, *input.cold_shelter_floor);
        }

        // --- Passo 3: a inercia (Q28) - tres taxas ---
        // Cooling has one rate. Warming has two, and they split by where the
        // body IS, not by where it is heading: below the comfort band it is
        // recovering from the cold (taxa_aquecer); from the band's lower edge
        // up it is heating past comfort (taxa_calor).
        const bool esfriando = t_alvo < input.prev_body_temp;
        const bool agua_gelida = wet_body >= 0.50f && t_alvo < -35.0f && esfriando;
        const bool frigid_swim = input.is_swimming && input.wetness >= 0.90f && input.ambient_temp < -15.0f && esfriando;
        const bool frigid_margin = !input.is_swimming && wet_body >= 0.90f && input.ambient_temp < -15.0f && esfriando && t_alvo < -35.0f;
        const bool frigid = frigid_swim || frigid_margin;
        // D160: the two multipliers are [Modelo] fEsfriarAguaGelidaPlena / fEsfriarAguaGelida.
        const float mult_gelida = std::max(0.0f, SanitizeFinite(params.esfriar_agua_gelida, 1.0f));
        const float mult_plena = std::max(0.0f, SanitizeFinite(params.esfriar_agua_gelida_plena, 1.0f));
        // D262: the extreme-cold brake multiplies whichever cooling rate holds.
        float cooling_factor = frigid ? mult_plena : (agua_gelida ? mult_gelida : 1.0f);
        if (input.land_cooling_water_share && !input.is_swimming && input.difficulty != Difficulty::Basico &&
            input.ambient_temp < 0.0f && t_alvo < 0.0f && input.prev_body_temp < kStageBorders[4]) {
            constexpr float dry_land_rate = 0.75f;
            const float land_rate = std::lerp(dry_land_rate, 1.0f, wet_body);
            const float water_share = Clamp(SanitizeFinite(*input.land_cooling_water_share, 0.0f), 0.0f, 1.0f);
            cooling_factor = std::lerp(land_rate, cooling_factor, water_share);
        }
        const float taxa_esfriar_ef = extreme_brake * (params.taxa_esfriar * cooling_factor);
        // DifficultyTable.h: o numero da tabela escala a INERCIA
        // (resistencia a mudar), entao a taxa efetiva e o INVERSO dele.
        const float fator_tempo = input.delta_seconds / params.tique_segundos;

        float body_temp = esfriando
            ? Approach(input.prev_body_temp, t_alvo, taxa_esfriar_ef / mult.inercia, fator_tempo)
            : WarmAcrossComfortEdge(input.prev_body_temp, t_alvo, params.taxa_aquecer / mult.inercia,
                  params.taxa_calor / mult.inercia, fator_tempo);

        // D156: wet in the cold, away from heat, the body does not warm.
        // Only the warming side is held; cooling runs as above.
        if (!esfriando && WetColdHoldsWarming(input, params)) {
            output.wet_cold_held = body_temp > input.prev_body_temp;
            body_temp = input.prev_body_temp;
        }

        body_temp = Clamp(SanitizeFinite(body_temp, input.prev_body_temp), kBodyTempMin, kBodyTempMax);

        // --- Estagio, mudanca e direcao (Q28) ---
        const Stage new_stage = ClassifyStage(body_temp);
        const int prev_rank = static_cast<int>(prev_stage);
        const int new_rank = static_cast<int>(new_stage);

        output.body_temp = body_temp;
        output.stage = new_stage;
        output.stage_changed = (new_stage != prev_stage);
        if (new_rank < prev_rank) {
            output.stage_direction = StageDirection::Esfriando; // enum ordenado do frio pro calor
        } else if (new_rank > prev_rank) {
            output.stage_direction = StageDirection::Aquecendo;
        } else {
            output.stage_direction = StageDirection::Nenhuma;
        }

        // --- Divida de exposicao (Q20): acumula acima do limiar,
        // proporcional ao tempo e ao excesso; nao se paga aquecendo, so
        // decai devagar em conforto ---
        const float excesso = std::abs(body_temp) - kExposureThreshold;
        float debt = input.prev_exposure_debt;
        if (excesso > 0.0f) {
            debt += excesso * params.divida_acumulo_por_grau_segundo * input.delta_seconds;
        } else if (std::abs(body_temp) <= kComfortBand) {
            debt = std::max(0.0f, debt - params.divida_decaimento_por_segundo * input.delta_seconds);
        }
        output.exposure_debt = std::max(0.0f, SanitizeFinite(debt, 0.0f));

        // --- Congelamento terminal (Q29): entrar em Hipotermia ou pior
        // acende o marcador; nada nesta fase o apaga ---
        output.frostbite_marker = input.prev_frostbite_marker
            || new_stage == Stage::Hipotermia
            || new_stage == Stage::Morte;

        // --- Volume (Q31/Q33), em paralelo - nao participa de T_corpo ---
        output.volume_penalty = ComputeVolumePenalty(input.clothing_volume, params);

        return output;
    }
}
