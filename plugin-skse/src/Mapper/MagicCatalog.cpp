#include "Mapper/MagicCatalog.h"

#include <algorithm>

namespace Longwinter::Mapper
{
    namespace
    {
        constexpr MagicCatalogEntry kMagic[] = {
#define LW_MAGIC_CATALOG
#include "Mapper/MagicCatalogData.inc"
#undef LW_MAGIC_CATALOG
        };

        constexpr ConjuredShelterEntry kConjured[] = {
#define LW_CONJURED_CATALOG
#include "Mapper/MagicCatalogData.inc"
#undef LW_CONJURED_CATALOG
        };

        MagicTier Higher(MagicTier a, MagicTier b)
        {
            return static_cast<int>(a) >= static_cast<int>(b) ? a : b;
        }
    }

    const char* ToString(MagicLine line)
    {
        switch (line) {
        case MagicLine::Skin:
            return "Skin";
        case MagicLine::Wind:
            return "Wind";
        case MagicLine::Soothe:
            return "Soothe";
        case MagicLine::Drink:
            return "Drink";
        case MagicLine::Shelter:
            return "Shelter";
        }
        return "?";
    }

    std::span<const MagicCatalogEntry> MagicCatalog()
    {
        return kMagic;
    }

    std::span<const ConjuredShelterEntry> ConjuredShelterCatalog()
    {
        return kConjured;
    }

    const MagicCatalogEntry* FindMagicByEffect(std::uint32_t effect_local)
    {
        for (const auto& entry : kMagic) {
            if (entry.effect_local == effect_local) {
                return &entry;
            }
        }
        return nullptr;
    }

    const MagicCatalogEntry* FindMagicBySpell(std::uint32_t spell_local)
    {
        for (const auto& entry : kMagic) {
            if (entry.spell_local == spell_local) {
                return &entry;
            }
        }
        return nullptr;
    }

    const ConjuredShelterEntry* FindConjured(ConjuredShelter kind)
    {
        for (const auto& entry : kConjured) {
            if (entry.kind == kind) {
                return &entry;
            }
        }
        return nullptr;
    }

    ConjuredShelter ShelterKindOf(const MagicCatalogEntry& entry)
    {
        return entry.tier == MagicTier::None ? ConjuredShelter::Maior : ConjuredShelter::Menor;
    }

    ActiveMagic ActiveMagicOf(std::span<const MagicCatalogEntry* const> active)
    {
        ActiveMagic out;
        for (const MagicCatalogEntry* entry : active) {
            if (!entry) {
                continue;
            }
            if (entry->line == MagicLine::Skin) {
                out.skin = Higher(out.skin, entry->tier);
            } else if (entry->line == MagicLine::Wind) {
                out.cooling = Higher(out.cooling, entry->tier);
            }
        }
        return out;
    }
}
