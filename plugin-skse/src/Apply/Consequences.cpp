#include "Apply/Consequences.h"

#include "Engine/Thermal/DifficultyTable.h"
#include "Engine/Thermal/StageTable.h"

#include <algorithm>
#include <cmath>

namespace Longwinter::Apply
{
    using Engine::Thermal::ColdRegime;
    using Engine::Thermal::Difficulty;
    using Engine::Thermal::HeatRegime;
    using Engine::Thermal::Stage;
    using Engine::Thermal::ThermalOutput;
    using Engine::Thermal::ThermalParams;

    namespace
    {
        float Finite(float value, float fallback)
        {
            return std::isfinite(value) ? value : fallback;
        }

        float Clamp01(float value)
        {
            return std::clamp(Finite(value, 0.0f), 0.0f, 1.0f);
        }

        // 0 antes de `start`, 1 depois de `full`, linear entre os dois.
        // Faixa degenerada (full <= start) vira degrau em `start`.
        float Ramp(float value, float start, float full)
        {
            if (!(full > start)) {
                return value >= start ? 1.0f : 0.0f;
            }
            return Clamp01((value - start) / (full - start));
        }

        float ColdDamageRate(Stage stage, const ConsequenceParams& params)
        {
            switch (stage) {
            case Stage::Congelando:
                return params.dano_congelando_por_segundo;
            case Stage::Hipotermia:
            case Stage::Morte:
                // D134: fora do Realista a Morte nao mata, e quem cai nela
                // nunca doi menos que em Hipotermia. No Realista ela mata e
                // este valor nao e lido.
                return params.dano_hipotermia_por_segundo;
            default:
                return 0.0f;
            }
        }
    }

    HeatRegime EffectiveHeatRegime(Difficulty difficulty, const ConsequenceParams& params)
    {
        const HeatRegime regime = Engine::Thermal::GetDifficultyMultipliers(difficulty).calor;
        if (regime == HeatRegime::Letal && !params.calor_letal_ligado) {
            return HeatRegime::SoDesmaio;
        }
        return regime;
    }

    ColdRegime EffectiveColdRegime(Difficulty difficulty, const ConsequenceParams& params)
    {
        const ColdRegime regime = Engine::Thermal::GetDifficultyMultipliers(difficulty).frio;
        if (regime == ColdRegime::Letal && params.desfecho_frio_maximo < 2) {
            return ColdRegime::Ignorado;
        }
        return regime;
    }

    bool ColdFaintAllowed(const ConsequenceParams& params)
    {
        return params.desfecho_frio_maximo >= 1;
    }

    float ColdDamagePerSecond(Stage stage, const ConsequenceParams& params, Engine::Thermal::Difficulty difficulty)
    {
        const float dano = std::max(0.0f, Finite(Engine::Thermal::GetDifficultyMultipliers(difficulty).dano, 1.0f));
        return std::max(0.0f, Finite(ColdDamageRate(stage, params), 0.0f)) * dano;
    }

    Consequences Evaluate(const ThermalOutput& output,
        const ConsequenceInput& input,
        const ConsequenceParams& params,
        ConsequenceState& state)
    {
        Consequences out;
        const float dano = std::max(0.0f, Finite(Engine::Thermal::GetDifficultyMultipliers(input.difficulty).dano, 1.0f));
        const float dt = std::max(0.0f, Finite(input.delta_seconds, 0.0f));
        const float body_temp = Finite(output.body_temp, 0.0f);
        const HeatRegime heat = EffectiveHeatRegime(input.difficulty, params);
        const ColdRegime cold = EffectiveColdRegime(input.difficulty, params);
        out.heat_regime = heat;

        state.faint_cooldown = std::max(0.0f, Finite(state.faint_cooldown, 0.0f) - dt);

        // --- Eventos: morte, desmaio, dano. Transformado congela os tres ---
        if (!input.transformed) {
            // D134: onde o estagio final nao mata, ele desmaia - do lado
            // quente so no regime SoDesmaio (o Basico ignora o calor), do
            // lado frio em todo nivel cujo frio nao e Letal. O mesmo
            // intervalo serve aos dois lados.
            // D171: under a ceiling of 0 the last cold stage does neither.
            const bool cold_faint = output.stage == Stage::Morte && cold != ColdRegime::Letal && ColdFaintAllowed(params);
            const bool heat_faint = output.stage == Stage::Desmaio && heat == HeatRegime::SoDesmaio;
            // D158: com o resgate antes da morte (so o jogador), o estagio
            // letal tambem desmaia primeiro - a morte e desfecho do resgate
            // que falhou (D134).
            const bool lethal = Engine::Thermal::IsLethalStage(output.stage, heat, cold);
            if (lethal && !input.rescue_before_death) {
                out.kill = true;
            } else if (lethal || cold_faint || heat_faint) {
                if (state.faint_cooldown <= 0.0f) {
                    out.faint = true;
                    out.faint_lethal = lethal;
                    state.faint_cooldown = std::max(0.0f, Finite(params.desmaio_intervalo_segundos, 0.0f));
                }
            }

            // O dano e continuo: taxa do estagio vezes o tempo, a cada tique -
            // nunca amarrado a troca de estagio, que some se o jogador oscila
            // na borda e dobra se ele atravessa duas vezes.
            if (!out.kill) {
                const float rate = std::max(0.0f, Finite(ColdDamageRate(output.stage, params), 0.0f));
                const float wanted = rate * dano * dt;
                const float floor = Clamp01(params.dano_frio_piso_vida);
                const float room = std::max(0.0f, Clamp01(input.health_fraction) - floor);
                out.health_damage = std::min(wanted, room);
                // D164: on the floor, while the cold still bites, no regen.
                const float margin = Clamp01(params.dano_frio_piso_margem);
                if (wanted > 0.0f && Clamp01(input.health_fraction) <= floor + margin) {
                    out.health_regen_penalty = 1.0f;
                }
            }
        }

        // --- Continuas ---
        if (output.frostbite_marker) {
            out.frostbite_health_penalty = Clamp01(params.congelamento_penalidade_vida * dano);
        }

        if (body_temp < 0.0f) {
            const float depth_m = Ramp(-body_temp, params.magicka_frio_inicio, params.magicka_frio_pleno);
            out.magicka_regen_penalty = Clamp01(depth_m * params.magicka_frio_maximo * dano);
            const float depth_s = Ramp(-body_temp, params.stamina_frio_inicio, params.stamina_frio_pleno);
            out.stamina_regen_penalty = Clamp01(depth_s * params.stamina_frio_maximo * dano);
        }

        // O Basico ignora o calor por inteiro - conjuracao inclusive.
        if (body_temp > 0.0f && heat != HeatRegime::Ignorado) {
            const float depth = Ramp(body_temp, params.conjuracao_calor_inicio, params.conjuracao_calor_pleno);
            // Nunca negativo: o calor ATRASA a carga, e um offset negativo
            // morreria calado contra o piso da engine.
            out.cast_time_offset = std::max(0.0f, Finite(depth * params.conjuracao_calor_maximo_segundos * dano, 0.0f));
        }

        // O volume nao depende de nivel nem de estagio: casaco pesado pesa
        // igual no conforto.
        const float cap = Clamp01(params.volume_teto);
        out.volume.movimento = std::clamp(Finite(output.volume_penalty.movimento, 0.0f), 0.0f, cap);
        out.volume.velocidade_ataque_corpo_a_corpo =
            std::clamp(Finite(output.volume_penalty.velocidade_ataque_corpo_a_corpo, 0.0f), 0.0f, cap);
        out.volume.tempo_de_puxar_arco = std::clamp(Finite(output.volume_penalty.tempo_de_puxar_arco, 0.0f), 0.0f, cap);

        // D133: lentidao por estagio, nos dois lados.
        switch (output.stage) {
        case Stage::Congelando: out.thermal_slowness = Clamp01(params.lentidao_congelando); break;
        case Stage::Hipotermia: out.thermal_slowness = Clamp01(params.lentidao_hipotermia); break;
        case Stage::Morte:
            out.thermal_slowness = std::max(Clamp01(params.lentidao_morte), Clamp01(params.lentidao_hipotermia));
            break;
        case Stage::Superaquecido: out.thermal_slowness = Clamp01(params.lentidao_superaquecido); break;
        case Stage::Exaustao: out.thermal_slowness = Clamp01(params.lentidao_exaustao); break;
        case Stage::Desmaio:
            out.thermal_slowness = std::max(Clamp01(params.lentidao_desmaio), Clamp01(params.lentidao_exaustao));
            break;
        default: out.thermal_slowness = 0.0f; break;
        }
        // D163 (over D133/D134): Morte and Desmaio have their own slowness,
        // never less than the stage before - outside the Realistic level the
        // player stays on their feet there between two faints.

        out.debt_band = ClassifyDebt(output.exposure_debt, params);
        return out;
    }

    float RecoveryFactor(float debt, const ConsequenceParams& params)
    {
        const float safe_debt = std::max(0.0f, Finite(debt, 0.0f));
        const float floor = Clamp01(params.divida_recuperacao_piso);
        const float reference = Finite(params.divida_referencia, 0.0f);
        if (!(reference > 0.0f)) {
            return safe_debt > 0.0f ? floor : 1.0f;
        }
        return std::max(floor, 1.0f / (1.0f + safe_debt / reference));
    }

    ThermalParams DebtSlowedParams(const ThermalParams& params, float prev_body_temp, float debt, const ConsequenceParams& consequence)
    {
        ThermalParams out = params;
        const float factor = RecoveryFactor(debt, consequence);
        const float prev = Finite(prev_body_temp, 0.0f);
        // Recuperar e voltar ao conforto: vindo do frio, a taxa que conta e
        // a de aquecer; vindo do calor, a de esfriar. A outra taxa e a que
        // AFASTA do conforto, e a divida nunca a acelera.
        if (prev < 0.0f) {
            out.taxa_aquecer = params.taxa_aquecer * factor;
        } else if (prev > 0.0f) {
            out.taxa_esfriar = params.taxa_esfriar * factor;
        }
        return out;
    }

    DebtBand ClassifyDebt(float debt, const ConsequenceParams& params)
    {
        const float safe_debt = std::max(0.0f, Finite(debt, 0.0f));
        if (safe_debt <= 0.0f) {
            return DebtBand::Nenhuma; // sem divida nao ha aviso, qualquer que seja a faixa
        }
        if (safe_debt >= params.divida_aviso_pesada) {
            return DebtBand::Pesada;
        }
        if (safe_debt >= params.divida_aviso_leve) {
            return DebtBand::Leve;
        }
        return DebtBand::Nenhuma;
    }

    bool NextFrostbiteMarker(bool marker_from_output, FrostbiteCure cure)
    {
        return marker_from_output && cure == FrostbiteCure::Nenhuma;
    }
}
