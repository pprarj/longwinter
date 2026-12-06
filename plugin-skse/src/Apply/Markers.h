#pragma once

// Markers.h
// Longwinter - Apply (pure)
//
// D220: the marker effects - three invisible abilities on the player (no
// icon, no text, nothing applied) that say "this body feels cold", "feels
// hot", "is soaked". They exist for other mods to read with HasMagicEffect
// (an animation pack's conditions, a dialogue line, a script), so the rule
// that puts them on and takes them off is public and lives here, on the
// bench. The forms are in Longwinter_Core.esp and their ids are fixed:
//
//   feels cold  MGEF LW_EffectMarkerFeelsCold 0x8BB  SPEL LW_AbilityMarkerFeelsCold 0x8BC
//   feels hot   MGEF LW_EffectMarkerFeelsHot  0x8BD  SPEL LW_AbilityMarkerFeelsHot  0x8BE
//   soaked      MGEF LW_EffectMarkerSoaked    0x8BF  SPEL LW_AbilityMarkerSoaked    0x8C0
//
// Each one turns on at its edge and off only past the edge plus a margin
// (hysteresis), so a reading that hovers at the edge does not flicker it.

#include "Engine/Thermal/ThermalTypes.h"

namespace Longwinter::Apply
{
    struct MarkerParams
    {
        // [Marcadores] bMarcadores: off, no marker is ever on.
        bool ligado = true;
        // Feels cold at or below this on the thermometer widget (the place
        // as the body feels it, fire included - D217). -10 is where the
        // widget reads Chilly; the cold huddle is asked for from there.
        // D226: AND only with the body below zero (Cool or colder) - the
        // place alone does not make the body feel cold.
        float frio_termometro = -10.0f;
        // Feels hot at or above this on the thermometer, or in Warm or
        // hotter. 25 is where the widget reads Warm.
        float calor_termometro = 25.0f;
        // Thermometer margin to turn off: cold off above -10 + 3, hot off
        // below 25 - 3. Three points is a little more than the swing of a
        // fire's reach between two ticks.
        float histerese_termometro = 3.0f;
        // D226: body margin to turn the cold off: on below 0, off at 0 + 2
        // or warmer. Two points is about what the body moves in two ticks
        // beside a fire, so a body hovering at zero does not flicker it.
        float histerese_corpo = 2.0f;
        // Soaked at or above this wetness (the soaked level of the bar,
        // Mapper nivel_encharcado), off below it minus the margin.
        float encharcado = 0.73f;
        float histerese_umidade = 0.05f;

        bool operator==(const MarkerParams&) const = default;
    };

    struct MarkerInput
    {
        float thermometer = 0.0f; // the widget's value (AssembledInput::thermometer_ambient)
        Engine::Thermal::Stage stage = Engine::Thermal::Stage::Morno;
        // D226: the body temperature (ThermalOutput::body_temp); below zero
        // is Cool or colder.
        float body_temp = 0.0f;
        float wetness = 0.0f;     // 0..1
    };

    struct MarkerState
    {
        bool cold = false;
        bool hot = false;
        bool soaked = false;

        bool operator==(const MarkerState&) const = default;
    };

    // The markers this tick, from the last tick's. A non-finite reading
    // keeps that marker as it was.
    //
    // D226: cold = thermometer at or below frio_termometro AND body below
    // zero, each with its own margin to turn off. Cold and hot are never on
    // together: when both would be, the body's side keeps its own (below
    // zero, cold) and the other goes off in the same tick - which, with the
    // shipped margins, is always the one turning on.
    MarkerState StepMarkers(const MarkerInput& in, const MarkerState& previous, const MarkerParams& params);
}
