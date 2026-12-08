#include "Mapper/NaturalHeat.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string_view>

namespace Longwinter::Mapper
{
    void ConsiderLava(std::optional<LavaSource>& nearest, std::uint32_t form, float distance, float radius)
    {
        if (form && std::isfinite(distance) && distance >= 0.0f && distance <= radius &&
            (!nearest || distance < nearest->distance_units ||
                (distance == nearest->distance_units && form < nearest->form))) {
            nearest = LavaSource{ form, distance };
        }
    }

    NaturalHeatCatalog::Counts NaturalHeatCatalog::Read(std::istream& file, const Resolve& resolve)
    {
        constexpr std::array<std::string_view, 7> types{ "REGN", "WRLD", "CLMT", "WATR", "STAT", "ACTI", "MSTT" };
        Counts counts;
        bool first = true;
        for (std::string text; std::getline(file, text);) {
            if (first && text.starts_with("\xEF\xBB\xBF")) {
                text.erase(0, 3);
            }
            first = false;
            std::istringstream row(text.substr(0, text.find('#')));
            row.imbue(std::locale::classic());
            std::string type, plugin, local;
            if (!(row >> type)) {
                continue;
            }
            ++counts.total;
            const auto kind = std::ranges::find(types, type);
            if (kind == types.end() || !(row >> std::quoted(plugin) >> local) || plugin.empty() ||
                plugin.find_first_of("/\\:") != std::string::npos || local.size() > 6) {
                ++counts.rejected;
                continue;
            }
            const auto index = static_cast<std::size_t>(kind - types.begin());
            const bool warm = index < _profiles.size();
            std::uint32_t id = 0;
            const auto parsed = std::from_chars(local.data(), local.data() + local.size(), id, 16);
            RegionalWarmth profile;
            if (!id || parsed.ec != std::errc{} || parsed.ptr != local.data() + local.size() ||
                (warm && (!(row >> profile.daylight >> profile.night_drop) ||
                    !(profile.daylight >= 0.0f && profile.daylight <= 150.0f) ||
                    !(profile.night_drop >= 0.0f && profile.night_drop <= 150.0f))) || !(row >> std::ws).eof()) {
                ++counts.rejected;
                continue;
            }
            const auto record = resolve(static_cast<NaturalHeatForm>(index), plugin, id);
            if (!record.plugin_present) {
                continue;
            }
            if (!record.form) {
                ++counts.rejected;
                continue;
            }
            profile.form = record.form;
            const bool inserted = warm ? _profiles[index].try_emplace(record.form, profile).second :
                index == static_cast<std::size_t>(NaturalHeatForm::Water) ? _water.insert(record.form).second :
                _objects.insert(record.form).second;
            if (inserted) {
                ++counts.resolved;
            } else {
                ++counts.rejected;
            }
        }
        return counts;
    }

    std::optional<RegionalWarmth> NaturalHeatCatalog::Profile(std::span<const std::uint32_t> regions,
        std::uint32_t world, std::uint32_t climate) const
    {
        std::optional<RegionalWarmth> result;
        for (const auto id : regions) {
            if (const auto region = _profiles[0].find(id); region != _profiles[0].end() &&
                (!result || id < result->form)) {
                result = region->second;
            }
        }
        if (result) {
            return result;
        }
        if (const auto found = _profiles[1].find(world); found != _profiles[1].end()) {
            return found->second;
        }
        if (const auto found = _profiles[2].find(climate); found != _profiles[2].end()) {
            return found->second;
        }
        return std::nullopt;
    }
}
