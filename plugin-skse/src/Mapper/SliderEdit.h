#pragma once

#include <algorithm>
#include <cmath>

namespace Longwinter::Mapper
{
    inline int StepSlider(int value, int min, int max, int direction)
    {
        if ((direction < 0 && value > min) || (direction > 0 && value < max)) {
            return std::clamp(value + (direction < 0 ? -1 : 1), min, max);
        }
        return value;
    }

    inline float SliderDisplayScale(int decimals)
    {
        return std::pow(10.0f, static_cast<float>(decimals));
    }

    inline float RoundSlider(float value, int decimals)
    {
        const float scale = SliderDisplayScale(decimals);
        return std::floor(value * scale + 0.5f) / scale;
    }

    inline float StepSlider(float value, float min, float max, int decimals, int direction)
    {
        const float scale = SliderDisplayScale(decimals);
        const float ticks = std::floor(value * scale + 0.5f);
        const float shown = ticks / scale;
        if ((direction < 0 && shown > min) || (direction > 0 && shown < max)) {
            return std::clamp((ticks + (direction < 0 ? -1.0f : 1.0f)) / scale, min, max);
        }
        return value;
    }

    struct SliderEdit
    {
        bool dragged = false;
        bool active = false;
        bool released = false;
        bool arrow = false;
        bool stepped = false;
        bool hovered = false;

        bool Changed() const { return dragged || stepped; }

        bool KeepDrag(bool editing) const
        {
            return (editing || dragged) && active && !released && !arrow;
        }

        bool Commit(bool editing) const
        {
            return stepped || ((editing || dragged) && (released || arrow));
        }
    };

    struct SliderLayout
    {
        float width;
        bool arrows_inline;
        bool label_inline;
    };

    inline SliderLayout FitSlider(float available, float preferred, float button, float gap, float label)
    {
        const float arrows = 2.0f * (button + gap);
        const float label_space = label + gap;
        const float minimum = 4.0f * button;
        const bool arrows_inline = available >= minimum + arrows;
        const bool label_inline = arrows_inline && available >= minimum + arrows + label_space;
        const float space = available - (arrows_inline ? arrows : 0.0f) - (label_inline ? label_space : 0.0f);
        return {(std::max)(1.0f, (std::min)(preferred, space)), arrows_inline, label_inline};
    }
}
