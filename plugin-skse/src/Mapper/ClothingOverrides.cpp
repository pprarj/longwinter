#include "Mapper/ClothingOverrides.h"

#include "Mapper/Ini.h"
#include "Mapper/IniWriter.h"

#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <type_traits>

namespace Longwinter::Mapper
{
    namespace
    {
        constexpr std::array<std::string_view, 6> kMaterials{
            "automatic", "cloth", "wool", "fur", "waxed", "custom"
        };
        constexpr std::array<std::string_view, 3> kCloaks{ "automatic", "yes", "no" };

        char Fold(char ch)
        {
            return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch + ('a' - 'A')) : ch;
        }

        bool Literal(unsigned char ch)
        {
            return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '.' || ch == '-' || ch == '_';
        }

        template <class T>
        std::optional<T> Number(std::string_view text, int base = 10)
        {
            if (text.empty()) {
                return std::nullopt;
            }
            T number{};
            const auto end = text.data() + text.size();
            std::from_chars_result result{};
            if constexpr (std::is_integral_v<T>) {
                result = std::from_chars(text.data(), end, number, base);
            } else {
                result = std::from_chars(text.data(), end, number);
            }
            return result.ec == std::errc{} && result.ptr == end ? std::optional{number} : std::nullopt;
        }

        template <class Enum, std::size_t N>
        std::optional<Enum> Option(std::string_view text, const std::array<std::string_view, N>& options)
        {
            for (std::size_t index = 0; index < options.size(); ++index) {
                if (text == options[index]) {
                    return static_cast<Enum>(index);
                }
            }
            return std::nullopt;
        }

        std::string_view Take(std::string_view& text)
        {
            const auto comma = text.find(',');
            const auto value = text.substr(0, comma);
            text = comma == std::string_view::npos ? std::string_view{} : text.substr(comma + 1);
            return value;
        }

        bool ValidCustom(const MaterialValues& values)
        {
            return std::isfinite(values.insulation) && values.insulation >= 0.0f && values.insulation <= 100.0f &&
                std::isfinite(values.sealing) && values.sealing >= 0.0f && values.sealing <= 1.0f &&
                std::isfinite(values.volume) && values.volume >= 0.0f && values.volume <= 100.0f;
        }

        std::optional<ClothingOverride> ParseOverride(std::string_view text)
        {
            if (text.empty() || text.back() == ',') {
                return std::nullopt;
            }
            const auto material = Option<ClothingMaterial>(Take(text), kMaterials);
            const auto cloak = Option<ClothingCloak>(Take(text), kCloaks);
            if (!material || !cloak || (*material == ClothingMaterial::Automatic && *cloak == ClothingCloak::Automatic)) {
                return std::nullopt;
            }
            ClothingOverride result{ *material, *cloak, {} };
            if (*material == ClothingMaterial::Custom) {
                const auto insulation = Number<float>(Take(text));
                const auto sealing = Number<float>(Take(text));
                const auto volume = Number<float>(Take(text));
                if (!insulation || !sealing || !volume) {
                    return std::nullopt;
                }
                result.custom = { *insulation, *sealing, *volume };
                if (!ValidCustom(result.custom)) {
                    return std::nullopt;
                }
            }
            return text.empty() ? std::optional{result} : std::nullopt;
        }
    }

    std::optional<ClothingKey> MakeClothingKey(std::string_view plugin, std::uint32_t local_id, bool light)
    {
        if (plugin.empty() || plugin.size() > 259 || !local_id || local_id > (light ? 0xFFFu : 0xFFFFFFu) ||
            plugin.find_first_of("/\\:") != std::string_view::npos || plugin.find('\0') != std::string_view::npos) {
            return std::nullopt;
        }
        std::string normalized;
        for (const char ch : plugin) {
            normalized += Fold(ch);
        }
        if (!normalized.ends_with(".esp") && !normalized.ends_with(".esm") && !normalized.ends_with(".esl")) {
            return std::nullopt;
        }
        return ClothingKey{ std::move(normalized), local_id };
    }

    std::string EncodeClothingKey(const ClothingKey& key)
    {
        std::string encoded;
        for (const unsigned char ch : key.plugin) {
            if (Literal(ch)) {
                encoded += static_cast<char>(ch);
            } else {
                encoded += std::format("%{:02x}", ch);
            }
        }
        return encoded + std::format("|{:06x}", key.local_id);
    }

    std::optional<ClothingKey> DecodeClothingKey(std::string_view text)
    {
        const auto separator = text.find('|');
        if (separator == std::string_view::npos || text.size() - separator != 7) {
            return std::nullopt;
        }
        const auto local = Number<std::uint32_t>(text.substr(separator + 1), 16);
        if (!local) {
            return std::nullopt;
        }
        std::string plugin;
        for (std::size_t i = 0; i < separator; ++i) {
            if (text[i] == '%' && i + 2 < separator) {
                const auto byte = Number<unsigned int>(text.substr(i + 1, 2), 16);
                if (!byte) {
                    return std::nullopt;
                }
                plugin += static_cast<char>(*byte);
                i += 2;
            } else if (Literal(static_cast<unsigned char>(Fold(text[i])))) {
                plugin += text[i];
            } else {
                return std::nullopt;
            }
        }
        const auto key = MakeClothingKey(plugin, *local);
        std::string folded;
        for (const char ch : text) {
            folded += Fold(ch);
        }
        return key && EncodeClothingKey(*key) == folded ? key : std::nullopt;
    }

    ClothingOverrides ReadClothingOverrides(const Ini& ini)
    {
        ClothingOverrides overrides;
        for (const auto& [name, text] : ini.Section(kClothingSection)) {
            if (const auto key = DecodeClothingKey(name)) {
                if (const auto value = ParseOverride(text)) {
                    overrides[*key] = *value;
                } else {
                    overrides.erase(*key); // the last entry owns the key, even if invalid
                }
            }
        }
        return overrides;
    }

    bool EditClothingOverride(std::string& text, const ClothingKey& key, std::optional<ClothingOverride> value)
    {
        const std::string name = EncodeClothingKey(key);
        if (DecodeClothingKey(name) != key) {
            return false;
        }
        if (!value) {
            return RemoveIniValue(text, kClothingSection, name);
        }
        const auto material = static_cast<std::size_t>(value->material);
        const auto cloak = static_cast<std::size_t>(value->cloak);
        if (material >= kMaterials.size() || cloak >= kCloaks.size()) {
            return false;
        }
        std::string encoded = std::format("{},{}", kMaterials[material], kCloaks[cloak]);
        if (value->material == ClothingMaterial::Custom) {
            encoded += "," + FormatIniFloat(value->custom.insulation) + "," +
                FormatIniFloat(value->custom.sealing) + "," + FormatIniFloat(value->custom.volume);
        }
        if (ParseOverride(encoded) != value) {
            return false;
        }
        return SetIniValue(text, kClothingSection, name, encoded) != IniWrite::Rejected;
    }
}
