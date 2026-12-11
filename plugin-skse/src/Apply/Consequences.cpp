#include "Apply/Consequences.h"

#include "Apply/Frostbite.h"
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

    namespace
    {
        float HotStaminaRate(Stage stage)
        {
            switch (stage) {
            case Stage::Superaquecido: return 0.15f;
            case Stage::Exaustao: return 0.35f;
            case Stage::Desmaio: return 0.50f;
            default: return 0.0f;
            }
        }

        bool Comfortable(Stage stage)
        {
            return stage == Stage::Fresco || stage == Stage::Morno;
        }

        float RecoverySpan(float seconds)
        {
            return std::clamp(Finite(seconds, 0.0f), 0.0f, kThermalRecoverySeconds);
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

    float ThermalSlowness(float body_temp, const ConsequenceParams& params)
    {
        const float body = Finite(body_temp, 0.0f);
        if (body < 0.0f) {
            return Clamp01(Ramp(-body, Finite(params.lentidao_frio_inicio, 50.0f), Finite(params.lentidao_frio_pleno, 90.0f))
                           * Clamp01(params.lentidao_frio_maximo));
        }
        if (body > 0.0f) {
            return Clamp01(Ramp(body, Finite(params.lentidao_calor_inicio, 50.0f), Finite(params.lentidao_calor_pleno, 90.0f))
                           * Clamp01(params.lentidao_calor_maximo));
        }
        return 0.0f;
    }

    SkillPenalty StageSkillPenalty(Stage stage, const ConsequenceParams& params, Difficulty difficulty)
    {
        SkillPenalty out;
        const float dano = std::max(0.0f, Finite(Engine::Thermal::GetDifficultyMultipliers(difficulty).dano, 1.0f));
        const auto points = [dano](float value) { return std::max(0.0f, Finite(value, 0.0f) * dano); };
        switch (stage) {
        case Stage::Congelando:
            out.combat = points(params.pericia_combate_congelando);
            out.thievery = points(params.pericia_ladino_congelando);
            break;
        case Stage::Hipotermia:
            out.combat = points(params.pericia_combate_hipotermia);
            out.thievery = points(params.pericia_ladino_hipotermia);
            out.sneak = points(params.pericia_furtividade_fala_hipotermia);
            break;
        case Stage::Morte:
            out.combat = points(params.pericia_combate_morte);
            out.thievery = points(params.pericia_ladino_morte);
            out.sneak = points(params.pericia_furtividade_fala_morte);
            break;
        default:
            break;
        }
        out.magic = out.combat;
        out.speech = out.sneak;
        return out;
    }

    float WakeHoldLeft(float hold, float dt, bool in_water, const ConsequenceParams& params)
    {
        float left = std::max(0.0f, Finite(hold, 0.0f) - std::max(0.0f, Finite(dt, 0.0f)));
        if (in_water) {
            left = std::min(left, std::max(0.0f, Finite(params.resgate_intervalo_apos_acordar_agua_segundos, 0.0f)));
        }
        return left;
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
        state.wake_hold = WakeHoldLeft(state.wake_hold, dt, input.in_water, params);
        const bool suspended = params.combate_suspende && input.in_combat; // D205
        out.combat_suspended = suspended;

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
                // D205: a faint waits for the fight to end, and its clock
                // does not restart - it falls on the first tick after.
                if (state.faint_cooldown <= 0.0f && state.wake_hold <= 0.0f && !suspended) {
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
                // D233: above the floor too - the stage rate sits below the
                // game's own regeneration, so with regen on the bar refilled
                // between ticks and never fell.
                if (wanted > 0.0f) {
                    out.health_regen_penalty = 1.0f;
                }
            }
        }

        // --- Continuas ---
        if (output.frostbite_marker) {
            out.frostbite_health_penalty = Clamp01(params.congelamento_penalidade_vida * dano)
                * (1.0f - RecoverySpan(input.cold_recovery_seconds) / kThermalRecoverySeconds);
        }

        if (body_temp < 0.0f) {
            const float depth_m = Ramp(-body_temp, params.magicka_frio_inicio, params.magicka_frio_pleno);
            out.magicka_regen_penalty = Clamp01(depth_m * params.magicka_frio_maximo * dano);
            const float depth_s = Ramp(-body_temp, params.stamina_frio_inicio, params.stamina_frio_pleno);
            out.stamina_regen_penalty = Clamp01(depth_s * params.stamina_frio_maximo * dano);
        }

        // O Basico ignora o calor por inteiro - conjuracao inclusive.
        if (body_temp > 0.0f && heat != HeatRegime::Ignorado) {
            if (params.ligado) {
                out.stamina_regen_penalty = Clamp01(HotStaminaRate(output.stage) * dano);
            }
            const float depth = Ramp(body_temp, params.conjuracao_calor_inicio, params.conjuracao_calor_pleno);
            // Nunca negativo: o calor ATRASA a carga, e um offset negativo
            // morreria calado contra o piso da engine.
            out.cast_time_offset = std::max(0.0f, Finite(depth * params.conjuracao_calor_maximo_segundos * dano, 0.0f));
        }

        // D256: the stage's skill points and, in Cold, its health
        // regeneration - continuous, so a transformation keeps them (D063).
        out.stage_skills = StageSkillPenalty(output.stage, params, input.difficulty);
        if (output.stage == Stage::ComFrio) {
            out.health_regen_penalty = std::max(out.health_regen_penalty, Clamp01(params.regen_vida_comfrio * dano));
        }
        // D257: the frostbitten parts, on top of the stage.
        out.frostbite = FrostbitePenaltyOf(input.frostbite_grades, params, dano);

        // O volume nao depende de nivel nem de estagio: casaco pesado pesa
        // igual no conforto.
        const float cap = Clamp01(params.volume_teto);
        out.volume.movimento = std::clamp(Finite(output.volume_penalty.movimento, 0.0f), 0.0f, cap);
        out.volume.velocidade_ataque_corpo_a_corpo =
            std::clamp(Finite(output.volume_penalty.velocidade_ataque_corpo_a_corpo, 0.0f), 0.0f, cap);
        out.volume.tempo_de_puxar_arco = std::clamp(Finite(output.volume_penalty.tempo_de_puxar_arco, 0.0f), 0.0f, cap);

        // D204: slowness in a ramp by the body temperature, both sides.
        out.thermal_slowness = ThermalSlowness(body_temp, params);

        // D205: in a fight the slowness and the regeneration penalties are
        // held back; they come back at the value of the moment when it ends.
        if (suspended) {
            out.thermal_slowness = 0.0f;
            out.magicka_regen_penalty = 0.0f;
            out.stamina_regen_penalty = 0.0f;
        }

        out.debt_band = ClassifyDebt(output.exposure_debt, params);
        return out;
    }

    ThermalRecovery RestoreThermalRecovery(bool frostbite, float cold_elapsed, float heat_left)
    {
        const float cold = RecoverySpan(cold_elapsed);
        return { frostbite && cold < kThermalRecoverySeconds ? cold : 0.0f, RecoverySpan(heat_left) };
    }

    void AdvanceThermalRecovery(ThermalRecovery& recovery, ThermalOutput& output, const RecoverySample& sample)
    {
        if (!output.frostbite_marker) {
            recovery.cold_elapsed = 0.0f;
        }
        // The body must already have been comfortable at the start of the tick.
        using Engine::Thermal::kStageBorders;
        const float cold_border = kStageBorders[3];
        const float freezing_border = kStageBorders[2];
        const bool too_cold = sample.environment <= cold_border &&
            (sample.local_air <= cold_border || sample.environment <= freezing_border);
        if (!(std::isfinite(sample.seconds) && sample.seconds > 0.0f)
            || !Comfortable(sample.previous_stage) || !Comfortable(output.stage)
            || !std::isfinite(sample.environment) || !std::isfinite(sample.local_air)
            || too_cold || sample.local_air >= kStageBorders[5]) {
            return;
        }
        // Ordinary fire warmth is valid for cold recovery. The default
        // environmental cap for fire warmth is +36.
        const float warm = ThermalParams{}.teto_fogo;
        if (output.frostbite_marker && sample.environment <= warm) {
            recovery.cold_elapsed += sample.seconds;
            if (recovery.cold_elapsed >= kThermalRecoverySeconds) {
                recovery.cold_elapsed = 0.0f;
                output.frostbite_marker = false;
            }
        }
        if (sample.resting_in_heat_regime && sample.environment < kStageBorders[4] && sample.local_air < kStageBorders[4]) {
            recovery.heat_left = std::max(0.0f, recovery.heat_left - sample.seconds);
        }
    }

    bool RecordHeatFaint(ThermalRecovery& recovery, Stage stage, const Consequences& fall)
    {
        if (stage != Stage::Desmaio || !fall.faint || fall.kill || fall.heat_regime == HeatRegime::Ignorado) {
            return false;
        }
        recovery.heat_left = kThermalRecoverySeconds;
        return true;
    }

    float HeatstrokePenalty(const ThermalRecovery& recovery, const Consequences& consequences, Difficulty difficulty)
    {
        if (consequences.combat_suspended || consequences.heat_regime == HeatRegime::Ignorado) {
            return 0.0f;
        }
        const float scale = Engine::Thermal::GetDifficultyMultipliers(difficulty).dano;
        return Clamp01(0.20f * scale) * (RecoverySpan(recovery.heat_left) / kThermalRecoverySeconds);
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

    float KillDamage(float health, float max)
    {
        const float h = std::isfinite(health) ? std::max(0.0f, health) : 0.0f;
        const float m = std::isfinite(max) ? std::max(0.0f, max) : 0.0f;
        return h + m + 1.0f;
    }
}
