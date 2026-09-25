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
    }

    float SumHeatSources(const ThermalHeatSources& sources, const ThermalParams& params)
    {
        float total = 0.0f;
        for (const auto& source : sources) {
            const float distance = std::max(0.0f, SanitizeFinite(source.distance, 0.0f));
            const float output = SanitizeFinite(source.output, 0.0f);
            // Quadratic: close to the fire it barely differs from a linear
            // falloff, but the heat dies out far away instead of leaving a
            // long tail across the room.
            const float falloff = 1.0f + distance * distance * params.calor_queda_por_distancia;
            total += output / falloff;
        }
        return total;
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

    float ClothedTarget(float env, float insulation, const ThermalParams& params)
    {
        const float safe_env = SanitizeFinite(env, 0.0f);
        const float safe_insulation = std::max(0.0f, SanitizeFinite(insulation, 0.0f));
        if (safe_env < 0.0f) {
            return safe_env + std::min(safe_insulation, -safe_env);
        }
        return safe_env * (1.0f + HeatRetention(safe_insulation, params));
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

    float HeatReceived(const ThermalInput& input, const ThermalParams& params)
    {
        return SumHeatSources(input.heat_sources, params)
            + input.hot_food_bonus
            + input.hot_drink_bonus
            + input.magic_bonus
            + GetRacialThermalBonus(input.race);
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
            return output;
        }

        const DifficultyMultipliers mult = GetDifficultyMultipliers(input.difficulty);

        // --- Passo 1: o ambiente efetivo ---
        const float vento_efetivo = input.wind_raw * (1.0f - input.clothing_sealing);

        const float calor_recebido = HeatReceived(input, params);

        // The difficulty scales everything the world does to the body - the
        // place, the wind AND the heat received. Scaling only the place left
        // every inhabited interior (place = 0) identical on all three levels,
        // exactly where the fires are. Inside a shelter the heat received is
        // NOT scaled; the Mapper hands it over pre-divided (Camp.h), so this
        // line stays one formula for every case.
        const float env = (input.ambient_temp + vento_efetivo + calor_recebido) * mult.severidade_ambiente;

        // --- Passo 2: o alvo ---
        const float isolamento_efetivo =
            input.clothing_insulation * (1.0f - input.wetness * params.perda_por_molhado);

        float t_alvo = ClothedTarget(env, isolamento_efetivo, params) + input.activity;

        // --- A umidade agrava o ALVO frio, nao o acumulador (Q25) ---
        // Aplicado ao T_corpo acumulado, o ganho se compunha a cada tique e
        // divergia para -100 mesmo com alvo em conforto. No alvo, que se
        // recalcula das entradas e nunca realimenta,
        // a inercia converge por construcao - a estabilidade e da forma, nao
        // do valor de AgravoMolhado.
        if (t_alvo < 0.0f) {
            t_alvo *= (1.0f + input.wetness * params.agravo_molhado);
        }

        // --- Passo 3: a inercia (Q28) - duas taxas, direcoes diferentes ---
        const bool esfriando = t_alvo < input.prev_body_temp;
        const float taxa_base = esfriando ? params.taxa_esfriar : params.taxa_aquecer;
        // DifficultyTable.h: o numero da tabela escala a INERCIA
        // (resistencia a mudar), entao a taxa efetiva e o INVERSO dele.
        const float taxa = taxa_base / mult.inercia;
        const float fator_tempo = input.delta_seconds / params.tique_segundos;

        // Forma composta, e nao linear: N tiques de `taxa` equivalem a um
        // tique de fator N. A forma linear (taxa * fator_tempo) passava de 1
        // com delta grande e fazia o corpo ULTRAPASSAR o alvo - oscilando e
        // divergindo acima de 2. Com delta real
        // vindo do jogo, um engasgo de carga bastava.
        const float taxa_por_tique = Clamp(taxa, 0.0f, 1.0f);
        const float fracao = 1.0f - std::pow(1.0f - taxa_por_tique, fator_tempo);

        float body_temp = input.prev_body_temp + (t_alvo - input.prev_body_temp) * fracao;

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
