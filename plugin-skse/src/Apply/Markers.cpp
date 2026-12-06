#include "Apply/Markers.h"

#include <algorithm>
#include <cmath>

namespace Longwinter::Apply
{
    namespace
    {
        float Margin(float value)
        {
            return std::isfinite(value) ? (std::max)(0.0f, value) : 0.0f;
        }
    }

    MarkerState StepMarkers(const MarkerInput& in, const MarkerState& previous, const MarkerParams& params)
    {
        if (!params.ligado) {
            return {};
        }
        using Engine::Thermal::Stage;
        MarkerState out = previous;
        const float t_margin = Margin(params.histerese_termometro);
        const float w_margin = Margin(params.histerese_umidade);

        // D226: the place and the body, each with its margin. A reading that
        // is not a number keeps the cold as it was.
        if (std::isfinite(in.thermometer) && std::isfinite(in.body_temp)) {
            const float b_margin = Margin(params.histerese_corpo);
            const bool place_cold = previous.cold ? in.thermometer <= params.frio_termometro + t_margin
                                                  : in.thermometer <= params.frio_termometro;
            const bool body_cold = previous.cold ? in.body_temp < 0.0f + b_margin : in.body_temp < 0.0f;
            out.cold = place_cold && body_cold;
        }

        const bool hot_stage = static_cast<int>(in.stage) >= static_cast<int>(Stage::Quente);
        if (std::isfinite(in.thermometer)) {
            const bool hot_reading = previous.hot ? in.thermometer >= params.calor_termometro - t_margin
                                                  : in.thermometer >= params.calor_termometro;
            out.hot = hot_stage || hot_reading;
        } else if (hot_stage) {
            out.hot = true;
        }

        // D226: never both, decided in the same tick by the body's side -
        // below zero, cold; else hot. Cold can only turn on with the body
        // below zero and hot by the stage only from Warm, so with any sane
        // margins the one turning on is the body's side and turns the other
        // off; and a pair of thresholds that would let both hold cannot make
        // them trade places tick after tick.
        if (out.cold && out.hot) {
            const bool keep_cold = std::isfinite(in.body_temp)
                ? in.body_temp < 0.0f
                : static_cast<int>(in.stage) <= static_cast<int>(Stage::Fresco);
            if (keep_cold) {
                out.hot = false;
            } else {
                out.cold = false;
            }
        }

        if (std::isfinite(in.wetness)) {
            out.soaked = previous.soaked ? in.wetness >= params.encharcado - w_margin : in.wetness >= params.encharcado;
        }
        return out;
    }
}
