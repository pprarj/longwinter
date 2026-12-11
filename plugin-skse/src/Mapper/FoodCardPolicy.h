#pragma once

#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

namespace Longwinter::Mapper::FoodCard
{
    inline std::optional<std::uint32_t> FormId(double value)
    {
        // Scaleform can carry signed ActionScript ints or unsigned form IDs.
        if (!std::isfinite(value) || std::trunc(value) != value || value == 0.0 ||
            value < (std::numeric_limits<std::int32_t>::min)() || value > (std::numeric_limits<std::uint32_t>::max)()) {
            return std::nullopt;
        }
        return static_cast<std::uint32_t>(static_cast<std::int64_t>(value));
    }

    inline bool Matches(std::uint32_t selected, bool exposes_id, std::optional<std::uint32_t> card,
        std::string_view selected_name, std::string_view card_name, bool unique_row)
    {
        if (!selected || (!selected_name.empty() && !card_name.empty() && selected_name != card_name)) {
            return false;
        }
        return exposes_id ? card == selected : unique_row && !selected_name.empty() && selected_name == card_name;
    }

    inline constexpr std::string_view kPrefix = "Longwinter: ";

    inline std::optional<std::string> ReplaceLine(std::string_view text, std::string_view wanted)
    {
        constexpr std::string_view separator = "<br>";
        if (wanted.empty() && !text.contains(kPrefix)) {
            return std::nullopt;
        }
        std::string native(text);
        for (std::size_t first = 0; first < native.size();) {
            const auto last = native.find(separator, first);
            const auto line = std::string_view(native).substr(first, last - first);
            if (line.starts_with(kPrefix) && line.ends_with('.') &&
                (line.contains(" body warmth now") || line.contains("cold relief +"))) {
                if (first == 0) {
                    native.erase(0, last == std::string::npos ? last : last + separator.size());
                } else {
                    native.erase(first - separator.size(), last == std::string::npos ? last : last - first + separator.size());
                }
            } else if (last == std::string::npos) {
                break;
            } else {
                first = last + separator.size();
            }
        }
        if (!wanted.empty()) {
            if (!native.empty()) {
                native += separator;
            }
            native += wanted;
        }
        return native != text ? std::optional{std::move(native)} : std::nullopt;
    }
}
