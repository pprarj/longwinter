#pragma once

#include "Mapper/MagicCatalog.h"

#include <cstddef>
#include <functional>
#include <iosfwd>
#include <string>
#include <unordered_map>

namespace Longwinter::Mapper
{
    enum class ExternalMagicForm { Effect, Spell };

    struct ExternalMagicRow
    {
        ExternalMagicForm kind;
        std::string plugin;
        std::uint32_t local;
        MagicLine line;
        MagicTier tier;
    };

    bool IsInstantExternalLine(MagicLine line);

    enum class ExternalMagicResolution { Found, MissingPlugin, InvalidForm, Internal, AmbiguousEffect };

    struct ExternalMagicTarget
    {
        ExternalMagicResolution result;
        std::uint32_t form = 0;
        std::uint32_t carrier = 0; // ApplyEvent identifies only the MGEF.
    };

    struct ExternalMagicReport
    {
        std::size_t total = 0;
        std::size_t resolved = 0;
        std::size_t missing_plugins = 0;
        std::size_t rejected = 0;
        std::size_t first_rejected_line = 0;
        const char* first_rejection = "-";
    };

    class ExternalMagicCatalog
    {
    public:
        using Resolve = std::function<ExternalMagicTarget(const ExternalMagicRow&)>;
        ExternalMagicReport Read(std::istream& file, const Resolve& resolve);

        const MagicCatalogEntry* FindActive(std::uint32_t effect, std::uint32_t spell) const;
        const MagicCatalogEntry* FindApplied(std::uint32_t effect) const;
        const MagicCatalogEntry* FindSpell(std::uint32_t spell) const;

    private:
        std::unordered_map<std::uint32_t, MagicCatalogEntry> _effects;
        std::unordered_map<std::uint32_t, MagicCatalogEntry> _spells;
        std::unordered_map<std::uint32_t, std::uint32_t> _instant_carriers;
    };
}
