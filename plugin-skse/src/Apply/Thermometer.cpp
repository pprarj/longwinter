#include "Apply/Thermometer.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace Longwinter::Apply
{
    const char* ThermometerStageName(Engine::Thermal::Stage stage)
    {
        using Engine::Thermal::Stage;
        switch (stage) {
        case Stage::Morte:
            return "Dying of cold";
        case Stage::Hipotermia:
            return "Hypothermia";
        case Stage::Congelando:
            return "Freezing";
        case Stage::ComFrio:
            return "Cold";
        case Stage::Fresco:
            return "Chilly";
        case Stage::Morno:
            return "Comfortable";
        case Stage::Quente:
            return "Warm";
        case Stage::Superaquecido:
            return "Overheated";
        case Stage::Exaustao:
            return "Heat exhaustion";
        case Stage::Desmaio:
            return "Fainting";
        default:
            return "Comfortable";
        }
    }

    std::string ThermometerBar(float body_temp)
    {
        const float t = std::isfinite(body_temp) ? std::clamp(body_temp, -100.0f, 100.0f) : 0.0f;
        const int cells = static_cast<int>(std::lround(std::fabs(t) / 10.0f));
        std::string bar = "[";
        for (int i = kThermometerHalfCells; i >= 1; --i) {
            bar += (t < 0.0f && i <= cells) ? '=' : '-';
        }
        bar += '|';
        for (int i = 1; i <= kThermometerHalfCells; ++i) {
            bar += (t > 0.0f && i <= cells) ? '=' : '-';
        }
        bar += ']';
        return bar;
    }

    std::string FormatThermometer(float body_temp, Engine::Thermal::Stage stage, bool sheltered, int mode,
        bool show_sheltered)
    {
        const float t = std::isfinite(body_temp) ? body_temp : 0.0f;
        const std::string tag = (show_sheltered && sheltered) ? " [sheltered]" : "";
        const std::string number = std::format("{:.1f} {}{}", t, ThermometerStageName(stage), tag);
        switch (mode) {
        case 0:
            return "Body " + ThermometerBar(t);
        case 1:
            return "Body " + number;
        default:
            return "Body " + ThermometerBar(t) + " " + number;
        }
    }

    bool ThermometerClock::Step(const ThermometerParams& params, float delta_seconds, const std::string& text)
    {
        if (!ThermometerTicks(params)) {
            return false;
        }
        const float dt = std::isfinite(delta_seconds) && delta_seconds > 0.0f ? delta_seconds : 0.0f;
        since_sent += dt;
        since_repeat += dt;
        const float interval = std::isfinite(params.intervalo) && params.intervalo > 0.0f ? params.intervalo : 5.0f;
        if (since_sent < interval) {
            return false;
        }
        if (text == last_text && since_repeat < kThermometerRepeatSeconds) {
            return false;
        }
        since_sent = 0.0f;
        since_repeat = 0.0f;
        last_text = text;
        return true;
    }
}
