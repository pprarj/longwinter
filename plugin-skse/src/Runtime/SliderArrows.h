#pragma once

#include "Mapper/SliderEdit.h"

#include <filesystem>
#include <cstdio>
#include "SKSEMenuFramework.h"

namespace Longwinter::Runtime::SliderArrows
{
    template <class Draw, class Step>
    Mapper::SliderEdit DrawRow(const char* label, Draw draw, Step step)
    {
        ImGuiMCP::PushID(label);
        const float available = ImGuiMCP::GetContentRegionAvail().x;
        const float button = ImGuiMCP::GetFrameHeight();
        const auto* style = ImGuiMCP::GetStyle();
        const float gap = style ? style->ItemSpacing.x : 0.0f;
        const auto layout = Mapper::FitSlider(available, ImGuiMCP::CalcItemWidth(), button, gap,
            ImGuiMCP::CalcTextSize(label).x);
        bool label_hovered = false;
        if (!layout.label_inline) {
            ImGuiMCP::TextWrapped("%s", label);
            label_hovered = ImGuiMCP::IsItemHovered();
        }
        ImGuiMCP::SetNextItemWidth(layout.width);

        // Capture the slider while it is the last item. A button may take
        // focus in this frame, so the caller handles the entire row once.
        Mapper::SliderEdit edit;
        edit.dragged = draw();
        edit.active = ImGuiMCP::IsItemActive();
        edit.released = ImGuiMCP::IsItemDeactivatedAfterEdit();
        edit.hovered = ImGuiMCP::IsItemHovered() || label_hovered;

        if (layout.arrows_inline) {
            ImGuiMCP::SameLine();
        }
        const ImGuiMCP::ImVec2 button_size(button, 0.0f);
        const bool less = ImGuiMCP::Button("<", button_size);
        edit.hovered = ImGuiMCP::IsItemHovered() || edit.hovered;
        if (available >= 2.0f * button + gap) {
            ImGuiMCP::SameLine();
        }
        const bool more = ImGuiMCP::Button(">", button_size);
        edit.hovered = ImGuiMCP::IsItemHovered() || edit.hovered;
        if (layout.label_inline) {
            ImGuiMCP::SameLine();
            ImGuiMCP::AlignTextToFramePadding();
            ImGuiMCP::Text("%s", label);
            edit.hovered = ImGuiMCP::IsItemHovered() || edit.hovered;
        }
        ImGuiMCP::PopID();
        edit.arrow = less || more;
        if (edit.arrow) {
            edit.stepped = step(less ? -1 : 1);
        }
        return edit;
    }

    inline Mapper::SliderEdit Int(const char* label, int& value, int min, int max)
    {
        return DrawRow(label, [&] {
            return ImGuiMCP::SliderInt("##value", &value, min, max);
        }, [&](int direction) {
            const int next = Mapper::StepSlider(value, min, max, direction);
            const bool changed = next != value;
            value = next;
            return changed;
        });
    }

    inline Mapper::SliderEdit Float(const char* label, float& value, float min, float max, int decimals)
    {
        char format[8];
        std::snprintf(format, sizeof(format), "%%.%df", decimals);
        return DrawRow(label, [&] {
            return ImGuiMCP::SliderFloat("##value", &value, min, max, format);
        }, [&](int direction) {
            const float next = Mapper::StepSlider(value, min, max, decimals, direction);
            const bool changed = std::isfinite(next) && next != value;
            value = next;
            return changed;
        });
    }
}
