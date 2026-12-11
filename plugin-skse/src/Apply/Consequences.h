#pragma once

// Consequences.h
// Longwinter - Apply (camada de aplicacao, pura)
//
// A saida do nucleo passa a MORDER aqui. Isto recebe a ThermalOutput do
// tique e devolve O QUE aplicar - dano, morte, desmaio, penalidades
// continuas, offset de conjuracao - sem tocar em ator nenhum. Quem aplica
// e o runtime; por isso o alvo nao inclui header de engine, e a regra toda
// roda no banco.
//
// Nada aqui acrescenta campo ao nucleo: tudo sai do que a ThermalOutput ja
// carrega, mais o nivel e a vida atual do ator.

#include "Apply/ConsequenceParams.h"
#include "Engine/Thermal/ThermalOutput.h"
#include "Engine/Thermal/ThermalParams.h"
#include "Engine/Thermal/ThermalTypes.h"

#include <array>
#include <cstddef>

namespace Longwinter::Apply
{
    // D257: the parts frostbite reaches, in the order of the Mapper's
    // clothing zones (head, body, hands, feet).
    enum class BodyPart : std::size_t
    {
        Cabeca,
        Corpo,
        Maos,
        Pes
    };
    inline constexpr std::size_t kBodyPartCount = 4;

    // D256: skill points taken away, by group.
    struct SkillPenalty
    {
        float combat = 0.0f;   // One-Handed, Two-Handed, Archery, Block
        float magic = 0.0f;    // Alteration, Conjuration, Destruction, Illusion, Restoration
        float thievery = 0.0f; // Lockpicking, Pickpocket
        float sneak = 0.0f;
        float speech = 0.0f;
    };

    // D257: what the frostbitten parts take, on top of the stage. Never
    // held back in a fight: it is an injury, not the cold of the moment.
    struct FrostbitePenalty
    {
        float regen = 0.0f;        // body: health, magicka and stamina regeneration, [0, 1]
        SkillPenalty skills;       // head: speech, magic; hands: combat, thievery; feet: sneak
        float bow = 0.0f;          // hands: bow draw, [0, 1]
        float cast_seconds = 0.0f; // hands: seconds added to casting, >= 0
        float speed = 0.0f;        // feet: movement, [0, 1]
    };

    // O que a camada precisa alem da saida do nucleo.
    struct ConsequenceInput
    {
        Engine::Thermal::Difficulty difficulty = Engine::Thermal::Difficulty::Intermediario;
        float health_fraction = 1.0f; // vida atual / vida maxima, [0, 1]
        float delta_seconds = 3.0f;   // o mesmo dt do tique
        // Transformado (lobisomem, vampiro, Vampire Lord): o nucleo congela o
        // estagio, e aqui congela o que e EVENTO - dano, morte, desmaio. As
        // penalidades continuas ficam onde estavam: pausar nao cura.
        bool transformed = false;
        // D158: o estagio letal desmaia ANTES de matar, e a morte vira desfecho
        // do resgate que falhou. So o jogador liga (o runtime, por
        // `bResgate` e `bAntesDaMorte`); NPC e seguidor seguem a tabela deles.
        bool rescue_before_death = false;
        // D205: the player is in a fight. With `combate_suspende` on, the
        // slowness and the magicka and stamina penalties are held back and a
        // faint waits; the temperature (the core) is not touched.
        bool in_combat = false;
        // D257: each part's frostbite grade (Frostbite.h), for its penalties.
        std::array<int, kBodyPartCount> frostbite_grades{};
        // D309: the player is in the water (swimming) - the hold after waking
        // drops to resgate_intervalo_apos_acordar_agua_segundos.
        bool in_water = false;
        float cold_recovery_seconds = 0.0f; // terminal frostbite only
    };

    // Estado que a camada carrega de um tique para o outro. So o relogio do
    // desmaio; o resto e funcao pura do tique.
    struct ConsequenceState
    {
        float faint_cooldown = 0.0f; // segundos ate o proximo desmaio poder disparar
        // D309: the hold after waking, apart from the faint interval, so the
        // water can cut it without cutting the interval.
        float wake_hold = 0.0f;
    };

    // D309: the hold after waking one tick later - dt off, and in the water
    // no more than resgate_intervalo_apos_acordar_agua_segundos. >= 0.
    float WakeHoldLeft(float hold, float dt, bool in_water, const ConsequenceParams& params);

    // Faixa da divida, para o aviso ao jogador.
    enum class DebtBand
    {
        Nenhuma,
        Leve,
        Pesada
    };

    struct Consequences
    {
        // Fracao da vida MAXIMA a tirar neste tique, >= 0. Nunca leva a vida
        // abaixo de `dano_frio_piso_vida`.
        float health_damage = 0.0f;
        bool kill = false;  // Morte com frio Letal, ou Desmaio com calor Letal
        bool faint = false; // desmaio (Morte sem frio Letal, ou Desmaio com SoDesmaio), EVENTO deste tique
        // D158: o desmaio caiu no estagio LETAL (resgate antes da morte) - a
        // falha do resgate pode matar. Falso em todo desmaio que nao mata.
        bool faint_lethal = false;

        // Continuas - o runtime as segura enquanto valerem, pelo ledger.
        float frostbite_health_penalty = 0.0f; // fracao da vida maxima, [0, 1]
        float magicka_regen_penalty = 0.0f;    // fracao da regeneracao removida, [0, 1]
        float stamina_regen_penalty = 0.0f;    // fracao da regeneracao de stamina removida, [0, 1]
        float heatstroke_stamina_penalty = 0.0f; // separate from stage and frostbitten body
        // D164: the health regeneration removed, [0, 1] - 1 while cold damage
        // runs and health sits on its floor (within dano_frio_piso_margem),
        // so regeneration and damage stop trading the same sliver each tick.
        float health_regen_penalty = 0.0f;
        float cast_time_offset = 0.0f;         // segundos somados a carga, >= 0
        Engine::Thermal::VolumePenalty volume; // os tres eixos, e so eles
        bool combat_suspended = false;         // D205: this tick held the penalties back for a fight
        float thermal_slowness = 0.0f;         // D133: lentidao por estagio [0,1], compoe multiplicativa com volume no Speed
        // D256: the skill points the stage takes. The regeneration fields
        // above are the stage's alone; the axes compose them with frostbite.
        SkillPenalty stage_skills;
        // D257: the frostbitten parts, composed by the axes (ActorAxes).
        FrostbitePenalty frostbite;

        DebtBand debt_band = DebtBand::Nenhuma;
        // O regime de calor que valeu neste tique, depois do interruptor do
        // Realista - para o log dizer por que o calor nao matou.
        Engine::Thermal::HeatRegime heat_regime = Engine::Thermal::HeatRegime::SoDesmaio;
    };

    // O regime do nivel, rebaixado de Letal para SoDesmaio se o calor letal
    // estiver desligado.
    Engine::Thermal::HeatRegime EffectiveHeatRegime(Engine::Thermal::Difficulty difficulty, const ConsequenceParams& params);

    // D171: the level's cold regime under the player's ceiling
    // (desfecho_frio_maximo below 2 takes the death away).
    Engine::Thermal::ColdRegime EffectiveColdRegime(Engine::Thermal::Difficulty difficulty, const ConsequenceParams& params);

    // D171: true when the last cold stage may make the actor faint (the
    // ceiling is 1 or more).
    bool ColdFaintAllowed(const ConsequenceParams& params);

    // The cold damage the stage asks for, as a fraction of maximum health per
    // second, with the level's multiplier - before the health floor. D170
    // reads it to tell the player; Evaluate uses the same rate.
    float ColdDamagePerSecond(Engine::Thermal::Stage stage, const ConsequenceParams& params,
        Engine::Thermal::Difficulty difficulty);

    // D204: the thermal slowness for a body temperature - a ramp from the
    // entry of Congelando/Superaquecido to the entry of Morte/Desmaio, held
    // past it. Always in [0, 1].
    float ThermalSlowness(float body_temp, const ConsequenceParams& params);

    // D256: the skill points a stage takes, with the level's multiplier.
    SkillPenalty StageSkillPenalty(Engine::Thermal::Stage stage, const ConsequenceParams& params,
        Engine::Thermal::Difficulty difficulty);

    Consequences Evaluate(const Engine::Thermal::ThermalOutput& output,
        const ConsequenceInput& input,
        const ConsequenceParams& params,
        ConsequenceState& state);

    inline constexpr float kThermalRecoverySeconds = 120.0f;

    struct ThermalRecovery
    {
        float cold_elapsed = 0.0f; // zero with the legacy marker set means a full injury
        float heat_left = 0.0f;    // zero means no heatstroke
    };

    struct RecoverySample
    {
        Engine::Thermal::Stage previous_stage = Engine::Thermal::Stage::Morno;
        float environment = 0.0f;
        float local_air = 0.0f;
        float seconds = 0.0f;
        bool resting_in_heat_regime = false;
    };

    ThermalRecovery RestoreThermalRecovery(bool frostbite, float cold_elapsed, float heat_left);
    void AdvanceThermalRecovery(ThermalRecovery& recovery, Engine::Thermal::ThermalOutput& output, const RecoverySample& sample);
    // Use only after applying the fall on the player. Returns whether it caused heatstroke.
    bool RecordHeatFaint(ThermalRecovery& recovery, Engine::Thermal::Stage stage, const Consequences& fall);
    float HeatstrokePenalty(const ThermalRecovery& recovery, const Consequences& consequences, Engine::Thermal::Difficulty difficulty);

    // A divida se paga no TEMPO DE RECUPERACAO, e so nele. Devolve os
    // parametros do tique com a taxa que leva de volta ao conforto dividida
    // pela divida - aquecer, vindo do frio; esfriar, vindo do calor - ate o
    // piso. Nao toca a taxa que AFASTA do conforto, nem a divida, nem o
    // descanso: compoe por cima do que o descanso ja fez.
    Engine::Thermal::ThermalParams DebtSlowedParams(const Engine::Thermal::ThermalParams& params,
        float prev_body_temp,
        float debt,
        const ConsequenceParams& consequence);

    // O fator que DebtSlowedParams aplica, em (piso, 1].
    float RecoveryFactor(float debt, const ConsequenceParams& params);

    DebtBand ClassifyDebt(float debt, const ConsequenceParams& params);

    // As tres curas imediatas do congelamento terminal.
    enum class FrostbiteCure
    {
        Nenhuma,
        Cama,
        Templo,
        Pocao
    };

    // O `prev_frostbite_marker` do PROXIMO tique: o marcador que o nucleo
    // devolveu, apagado se houve cura. E por aqui, na entrada, que a cura
    // chega - o nucleo nunca apaga o marcador sozinho.
    bool NextFrostbiteMarker(bool marker_from_output, FrostbiteCure cure);

    // D219: the damage that kills from `health` with `max` health. Health can
    // sit below zero, and health + max + 1 then turned negative - a heal. The
    // negative parts count as zero, so the damage is always at least 1 and
    // takes the value down past zero.
    float KillDamage(float health, float max);
}
