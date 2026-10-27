#pragma once

// Thermometer.h
// Longwinter - Apply (pure)
//
// The optional thermometer (D142 B, D147): what the line on screen says and
// when the always-on mode sends it, as plain data. No engine header - the
// runtime (Runtime/Thermometer) gives the power, listens for the cast and
// sends the text; this decides the text and the timing, so the bench holds
// every format and the "off costs nothing" rule.
//
// Three presentations ([Thermometer] iThermometerMode):
//   0 = bar           "Body [------====|----------]"
//   1 = number        "Body -37.5 Freezing [sheltered]"
//   2 = bar + number  "Body [------====|----------] -37.5 Freezing [sheltered]"
//
// The bar is the body temperature on the signed scale [-100, +100]: cold
// fills left of the centre mark, heat fills right, one cell per 10 points.

#include "Engine/Thermal/ThermalTypes.h"

#include <string>

namespace Longwinter::Apply
{
    struct ThermometerParams
    {
        bool ligado = false;           // bThermometerEnabled: gives the power; off = nothing runs
        int modo = 2;                  // iThermometerMode: 0 bar, 1 number, 2 bar + number
        bool sempre = false;           // bThermometerAlways: the tick also shows it, throttled
        float intervalo = 5.0f;        // fThermometerUpdateSec: seconds between always-on lines
        bool mostrar_abrigo = true;    // bThermometerShowSheltered: the [sheltered] tag

        bool operator==(const ThermometerParams&) const = default;
    };

    inline constexpr int kThermometerHalfCells = 10;

    // The player-facing name of a stage (English, like the other HUD texts).
    const char* ThermometerStageName(Engine::Thermal::Stage stage);

    // "[------====|----------]": 10 cells each side of the centre mark.
    std::string ThermometerBar(float body_temp);

    // The whole line for one reading, in the given mode. An unknown mode
    // reads as 2 (both); a non-finite body reads as 0.
    std::string FormatThermometer(float body_temp, Engine::Thermal::Stage stage, bool sheltered, int mode,
        bool show_sheltered);

    // The always-on clock. Step returns true when a line is due: the interval
    // has passed AND the text changed since the last line sent (or a full
    // minute passed - the HUD message fades, and a long silence hides the
    // reading). Off, or the always-on mode off, Step returns false and does
    // not touch the clock: the tick does not enter.
    struct ThermometerClock
    {
        float since_sent = 0.0f;
        float since_repeat = 0.0f;
        std::string last_text;

        bool Step(const ThermometerParams& params, float delta_seconds, const std::string& text);
        void Clear() { *this = {}; }
    };

    inline constexpr float kThermometerRepeatSeconds = 60.0f;

    // Whether the tick has anything to do for the thermometer at all.
    inline bool ThermometerTicks(const ThermometerParams& params) { return params.ligado && params.sempre; }
}
