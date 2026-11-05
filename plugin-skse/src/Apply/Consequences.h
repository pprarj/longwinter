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

namespace Longwinter::Apply
{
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
    };

    // Estado que a camada carrega de um tique para o outro. So o relogio do
    // desmaio; o resto e funcao pura do tique.
    struct ConsequenceState
    {
        float faint_cooldown = 0.0f; // segundos ate o proximo desmaio poder disparar
    };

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
        // D164: the health regeneration removed, [0, 1] - 1 while cold damage
        // runs and health sits on its floor (within dano_frio_piso_margem),
        // so regeneration and damage stop trading the same sliver each tick.
        float health_regen_penalty = 0.0f;
        float cast_time_offset = 0.0f;         // segundos somados a carga, >= 0
        Engine::Thermal::VolumePenalty volume; // os tres eixos, e so eles
        float thermal_slowness = 0.0f;         // D133: lentidao por estagio [0,1], compoe multiplicativa com volume no Speed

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

    Consequences Evaluate(const Engine::Thermal::ThermalOutput& output,
        const ConsequenceInput& input,
        const ConsequenceParams& params,
        ConsequenceState& state);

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

    // As tres curas do congelamento terminal. Nenhuma outra coisa apaga o
    // marcador - nem voltar a banda de conforto.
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
}
