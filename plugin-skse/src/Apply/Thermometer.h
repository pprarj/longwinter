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

#include <cstdint>
#include <string>
#include <string_view>

namespace Longwinter::Apply
{
    struct ThermometerParams
    {
        bool ligado = true;            // bThermometerEnabled: gives the power (on since D251); off = nothing runs
        int modo = 2;                  // iThermometerMode: 0 bar, 1 number, 2 bar + number
        bool sempre = false;           // bThermometerAlways: the tick also shows it, throttled
        float intervalo = 5.0f;        // fThermometerUpdateSec: seconds between always-on lines
        bool mostrar_abrigo = true;    // bThermometerShowSheltered: the [sheltered] tag

        // D211: the widget - the temperature of the place the body feels,
        // a number and the word of its band, drawn by the DLL beside the
        // bars (which do not change). Independent of the power above.
        bool widget_ligado = true;     // bThermometerWidget
        float widget_x = 0.60f;        // fThermometerWidgetX: left edge, fraction of the screen width
        float widget_y = 38.0f;        // fThermometerWidgetY: top edge, pixels from the top
        float widget_escala = 2.0f;    // fThermometerWidgetScale: screen pixels per font pixel

        // D224: the body widget - the body temperature and the word of its
        // stage, in a box like the thermometer's, below it (0) or beside it
        // (1). Independent of the thermometer widget: alone, it takes the
        // thermometer's place.
        bool corpo_widget_ligado = true; // bBodyWidget
        int corpo_widget_lugar = 0;      // iBodyWidgetPlace: 0 below, 1 beside, 2 its own place (D228)
        // D228: the body widget's own place, used with iBodyWidgetPlace = 2.
        // The default is about where "below" puts it at the default scale, so
        // switching to its own place does not throw the box across the screen.
        float corpo_widget_x = 0.60f;    // fBodyWidgetX: left edge, fraction of the screen width
        float corpo_widget_y = 72.0f;    // fBodyWidgetY: top edge, pixels from the top

        // Conserto rodada 10 C (D344): the bar (cold and heat) and the
        // wetness bar move like the widgets. The defaults are where they
        // were drawn before: centred, 40 px from the top, the wetness under it.
        float barra_x = 0.50f;          // fBarX: the bar's centre, fraction of the screen width
        float barra_y = 40.0f;          // fBarY: the bar's top edge, pixels from the top
        bool umidade_lugar = false;     // bWetBarOwnPlace: 0 under the bar, 1 its own place
        float umidade_x = 0.50f;        // fWetBarX: the wetness bar's centre, fraction of the width
        float umidade_y = 58.0f;        // fWetBarY: its top edge, pixels from the top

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

    // D211: the word for a PLACE in each band of the stage table - the body's
    // stage names ("Hypothermia") do not read as a place.
    const char* PlaceBandName(Engine::Thermal::Stage band);

    // D211: what the widget shows for the place temperature (D206
    // place_ambient, abstract scale): the rounded number and the band word,
    // in capitals (the widget's font has no lower case), and the side for
    // the color: -1 cold (Chilly and colder), 0 mild, +1 warm and hotter.
    // A non-finite value reads as 0.
    struct ThermometerWidgetReading
    {
        std::string text;
        Engine::Thermal::Stage band = Engine::Thermal::Stage::Morno;
        int side = 0;
    };
    ThermometerWidgetReading ThermometerWidget(float place_ambient);

    // D224: what the body widget shows - the rounded body temperature and
    // the stage's name (ThermometerStageName) in capitals, and the side of
    // the stage for the color, as the thermometer's. Non-finite reads as 0.
    ThermometerWidgetReading BodyWidget(float body_temp, Engine::Thermal::Stage stage);

    // D224: where the body widget's box goes, given the thermometer's box
    // (left, top, width, height in pixels): below it (place 0, or any value
    // not 1) or beside it on the right (place 1), `gap` pixels apart.
    struct WidgetOrigin
    {
        float x = 0.0f;
        float y = 0.0f;
    };
    WidgetOrigin BodyWidgetOrigin(int place, float x0, float y0, float width, float height, float gap);

    // D228: where both boxes go on a `screen_w` x `screen_h` screen, each
    // clamped inside it. The thermometer at its own place. The body widget:
    // at its own place with iBodyWidgetPlace = 2, whatever the thermometer
    // does; below or beside the thermometer with 0 or 1, and at the
    // thermometer's place when that one is off (it takes the place).
    struct WidgetSize
    {
        float w = 0.0f;
        float h = 0.0f;
    };
    struct WidgetPlacement
    {
        WidgetOrigin thermometer;
        WidgetOrigin body;
    };
    inline constexpr int kBodyWidgetOwnPlace = 2;
    WidgetPlacement PlaceWidgets(const ThermometerParams& params, bool thermometer_on, float screen_w, float screen_h,
        WidgetSize thermometer, WidgetSize body, float gap);

    // Conserto rodada 10 C (D344): where the two bars go, kept on the screen.
    inline constexpr float kBarWidth = 300.0f;
    inline constexpr float kBarHeight = 14.0f;
    inline constexpr float kWetBarHeight = 6.0f;
    inline constexpr float kBarGap = 4.0f;
    struct BarPlacement
    {
        float bar_x = 0.0f; // left edge
        float bar_y = 0.0f; // top edge
        float wet_x = 0.0f;
        float wet_y = 0.0f;
    };
    BarPlacement PlaceBars(const ThermometerParams& params, float screen_w, float screen_h);

    // Conserto rodada 10 C (D344): whether an open menu hides the bars and
    // the widgets. The game's menus that take the screen (D190) and the
    // console by name; any other menu - another mod's included - by what it
    // does: one that pauses the game, takes the cursor or is modal hides
    // them, unless it is an always-open overlay (a HUD of another mod). The
    // flags are the game's menu flags (IMenu::menuFlags).
    inline constexpr std::uint32_t kMenuPausesGame = 1u << 0;
    inline constexpr std::uint32_t kMenuAlwaysOpen = 1u << 1;
    inline constexpr std::uint32_t kMenuUsesCursor = 1u << 2;
    inline constexpr std::uint32_t kMenuModal = 1u << 4;
    bool MenuHidesHud(std::string_view name, std::uint32_t flags);

    // Whether the tick has anything to do for the thermometer at all.
    inline bool ThermometerTicks(const ThermometerParams& params) { return params.ligado && params.sempre; }
}
