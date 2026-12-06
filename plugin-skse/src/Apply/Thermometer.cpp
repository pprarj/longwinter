#include "Apply/Thermometer.h"

#include "Engine/Thermal/StageTable.h"

#include <algorithm>
#include <cctype>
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

    const char* PlaceBandName(Engine::Thermal::Stage band)
    {
        using Engine::Thermal::Stage;
        switch (band) {
        case Stage::Morte: return "Deadly cold";
        case Stage::Hipotermia: return "Bitter cold";
        case Stage::Congelando: return "Freezing";
        case Stage::ComFrio: return "Cold";
        case Stage::Fresco: return "Chilly";
        case Stage::Morno: return "Mild";
        case Stage::Quente: return "Warm";
        case Stage::Superaquecido: return "Hot";
        case Stage::Exaustao: return "Scorching";
        case Stage::Desmaio: return "Deadly heat";
        }
        return "Mild";
    }

    ThermometerWidgetReading BodyWidget(float body_temp, Engine::Thermal::Stage stage)
    {
        using Engine::Thermal::Stage;
        const float t = std::isfinite(body_temp) ? std::clamp(body_temp, -999.0f, 999.0f) : 0.0f;
        ThermometerWidgetReading out;
        out.band = stage;
        std::string word = ThermometerStageName(stage);
        for (char& c : word) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        out.text = std::format("{} {}", std::lround(t), word);
        const int index = static_cast<int>(stage);
        out.side = index <= static_cast<int>(Stage::Fresco) ? -1 : (index >= static_cast<int>(Stage::Quente) ? 1 : 0);
        return out;
    }

    WidgetOrigin BodyWidgetOrigin(int place, float x0, float y0, float width, float height, float gap)
    {
        if (place == 1) {
            return { x0 + width + gap, y0 };
        }
        return { x0, y0 + height + gap };
    }

    BarPlacement PlaceBars(const ThermometerParams& params, float screen_w, float screen_h)
    {
        const float w = std::isfinite(screen_w) && screen_w > 0.0f ? screen_w : 1920.0f;
        const float h = std::isfinite(screen_h) && screen_h > 0.0f ? screen_h : 1080.0f;
        const auto finite = [](float v, float fallback) { return std::isfinite(v) ? v : fallback; };
        const auto left = [&](float centre) {
            return std::clamp(std::clamp(finite(centre, 0.5f), 0.0f, 1.0f) * w - kBarWidth * 0.5f, 0.0f, (std::max)(0.0f, w - kBarWidth));
        };
        const auto top = [&](float y, float height) { return std::clamp(finite(y, 0.0f), 0.0f, (std::max)(0.0f, h - height)); };
        BarPlacement out;
        out.bar_x = left(params.barra_x);
        out.bar_y = top(params.barra_y, kBarHeight);
        if (params.umidade_lugar) {
            out.wet_x = left(params.umidade_x);
            out.wet_y = top(params.umidade_y, kWetBarHeight);
        } else {
            out.wet_x = out.bar_x;
            out.wet_y = out.bar_y + kBarHeight + kBarGap;
        }
        return out;
    }

    bool MenuHidesHud(std::string_view name, std::uint32_t flags)
    {
        static constexpr std::string_view kByName[] = { "Loading Menu", "Fader Menu", "Mist Menu", "Main Menu", "InventoryMenu",
            "MagicMenu", "MapMenu", "StatsMenu", "Journal Menu", "TweenMenu", "ContainerMenu", "BarterMenu", "GiftMenu",
            "Crafting Menu", "Lockpicking Menu", "Book Menu", "Sleep/Wait Menu", "RaceSex Menu", "Training Menu",
            "Dialogue Menu", "Credits Menu", "Console", "MessageBoxMenu", "Console Native UI Menu", "Creation Club Menu",
            "Mod Manager Menu", "Kinect Menu", "SafeZoneMenu", "Tutorial Menu", "Favorites Menu", "Quantity Menu" };
        if (name == "HUD Menu" || name == "Cursor Menu") {
            return false; // the HUD itself, and the cursor that comes with a menu already counted
        }
        for (const auto n : kByName) {
            if (n == name) {
                return true;
            }
        }
        if ((flags & kMenuAlwaysOpen) != 0) {
            return false;
        }
        return (flags & (kMenuPausesGame | kMenuUsesCursor | kMenuModal)) != 0;
    }

    WidgetPlacement PlaceWidgets(const ThermometerParams& params, bool thermometer_on, float screen_w, float screen_h,
        WidgetSize thermometer, WidgetSize body, float gap)
    {
        const auto finite = [](float v, float fallback) { return std::isfinite(v) ? v : fallback; };
        const auto clampx = [&](float x, float w) { return std::clamp(finite(x, 0.0f), 0.0f, (std::max)(0.0f, screen_w - w)); };
        const auto clampy = [&](float y, float h) { return std::clamp(finite(y, 0.0f), 0.0f, (std::max)(0.0f, screen_h - h)); };
        WidgetPlacement out;
        out.thermometer = { clampx(screen_w * finite(params.widget_x, 0.0f), thermometer.w),
            clampy(params.widget_y, thermometer.h) };
        WidgetOrigin at;
        if (params.corpo_widget_lugar == kBodyWidgetOwnPlace) {
            at = { screen_w * finite(params.corpo_widget_x, 0.0f), finite(params.corpo_widget_y, 0.0f) };
        } else if (thermometer_on) {
            at = BodyWidgetOrigin(params.corpo_widget_lugar, out.thermometer.x, out.thermometer.y, thermometer.w,
                thermometer.h, gap);
        } else {
            at = { screen_w * finite(params.widget_x, 0.0f), finite(params.widget_y, 0.0f) };
        }
        out.body = { clampx(at.x, body.w), clampy(at.y, body.h) };
        return out;
    }

    ThermometerWidgetReading ThermometerWidget(float place_ambient)
    {
        using Engine::Thermal::Stage;
        const float t = std::isfinite(place_ambient) ? std::clamp(place_ambient, -999.0f, 999.0f) : 0.0f;
        ThermometerWidgetReading out;
        out.band = Engine::Thermal::ClassifyStage(t);
        const long rounded = std::lround(t);
        std::string word = PlaceBandName(out.band);
        for (char& c : word) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        out.text = std::format("{} {}", rounded, word);
        const int index = static_cast<int>(out.band);
        out.side = index <= static_cast<int>(Stage::Fresco) ? -1 : (index >= static_cast<int>(Stage::Quente) ? 1 : 0);
        return out;
    }
}
