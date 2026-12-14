#pragma once

#include "Mapper/HeatSeed.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace Longwinter::Mapper
{
    enum class NaturalHeatForm { Region, Worldspace, Climate, Water, Static, Activator, MovableStatic, Fire };

    struct FireSource
    {
        HeatTier tier;
        bool warms_hands;
    };

    struct RegionalWarmth
    {
        std::uint32_t form = 0;
        float daylight = 0.0f;
        float night_drop = 0.0f;
    };

    struct LavaSource
    {
        std::uint32_t form;
        float distance_units;
    };

    void ConsiderLava(std::optional<LavaSource>& nearest, std::uint32_t form, float distance, float radius);

    class NaturalHeatCatalog
    {
    public:
        struct Record
        {
            std::uint32_t form = 0;
            bool plugin_present = false;
        };
        struct Counts
        {
            std::size_t total = 0;
            std::size_t resolved = 0;
            std::size_t rejected = 0;
        };
        using Resolve = std::function<Record(NaturalHeatForm, const std::string&, std::uint32_t)>;

        Counts Read(std::istream& file, const Resolve& resolve);
        std::optional<RegionalWarmth> Profile(std::span<const std::uint32_t> regions,
            std::uint32_t world, std::uint32_t climate) const;
        bool IsLavaWater(std::uint32_t form) const { return _water.contains(form); }
        bool HasProfiles() const { return !_profiles[0].empty() || !_profiles[1].empty() || !_profiles[2].empty(); }
        bool HasRegionProfiles() const { return !_profiles[0].empty(); }
        bool HasLavaWater() const { return !_water.empty(); }
        bool IsLavaObject(std::uint32_t form) const { return _objects.contains(form); }
        bool HasLavaObjects() const { return !_objects.empty(); }
        const std::unordered_map<std::uint32_t, FireSource>& Fires() const { return _fires; }

    private:
        std::array<std::unordered_map<std::uint32_t, RegionalWarmth>, 3> _profiles;
        std::unordered_set<std::uint32_t> _water;
        std::unordered_set<std::uint32_t> _objects;
        std::unordered_map<std::uint32_t, FireSource> _fires;
    };
}
