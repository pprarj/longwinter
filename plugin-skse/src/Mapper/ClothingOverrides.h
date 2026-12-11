#pragma once

#include "Mapper/MapperParams.h"

#include <compare>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace Longwinter::Mapper
{
    class Ini;
    inline constexpr std::string_view kClothingSection = "ClothingOverrides";

    struct ClothingKey
    {
        std::string plugin;
        std::uint32_t local_id = 0;
        auto operator<=>(const ClothingKey&) const = default;
    };

    enum class ClothingMaterial { Automatic, Cloth, Wool, Fur, WaxedCloth, Custom };
    enum class ClothingCloak { Automatic, Yes, No };

    struct ClothingOverride
    {
        ClothingMaterial material = ClothingMaterial::Automatic;
        ClothingCloak cloak = ClothingCloak::Automatic;
        MaterialValues custom;
        bool operator==(const ClothingOverride&) const = default;
    };

    using ClothingOverrides = std::map<ClothingKey, ClothingOverride>;

    std::optional<ClothingKey> MakeClothingKey(std::string_view plugin, std::uint32_t local_id, bool light = false);
    std::string EncodeClothingKey(const ClothingKey& key);
    std::optional<ClothingKey> DecodeClothingKey(std::string_view text);
    ClothingOverrides ReadClothingOverrides(const Ini& ini);
    bool EditClothingOverride(std::string& text, const ClothingKey& key, std::optional<ClothingOverride> value);
}
