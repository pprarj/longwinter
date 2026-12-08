#include "Mapper/MagicCatalog.h"

#include <algorithm>
#include <cmath>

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
        case MagicLine::Ward:
            return "Ward";
        case MagicLine::Dry:
            return "Dry";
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

    void AddActiveMagic(ActiveMagic& out, const MagicCatalogEntry& entry)
    {
        if (entry.line == MagicLine::Skin) {
            out.skin = Higher(out.skin, entry.tier);
        } else if (entry.line == MagicLine::Wind) {
            out.cooling = Higher(out.cooling, entry.tier);
        } else if (entry.line == MagicLine::Ward) {
            out.ward = Higher(out.ward, entry.tier);
        }
    }

    ActiveMagic ActiveMagicOf(std::span<const MagicCatalogEntry* const> active)
    {
        ActiveMagic out;
        for (const auto* entry : active) {
            if (entry) {
                AddActiveMagic(out, *entry);
            }
        }
        return out;
    }

    ShownValues ShownValuesOf(const MagicCatalogEntry& entry, const MapperParams& params, float timescale)
    {
        const auto finite = [](float v) { return std::isfinite(v) ? v : 0.0f; };
        ShownValues out;
        switch (entry.line) {
        case MagicLine::Skin:
            out.magnitude = TierDegrees(params.magia_pele, entry.tier);
            break;
        case MagicLine::Wind:
            out.magnitude = TierDegrees(params.magia_vento, entry.tier);
            break;
        case MagicLine::Soothe:
            out.magnitude = TierDegrees(params.magia_alivio, entry.tier);
            break;
        case MagicLine::Drink:
            out.magnitude = std::max(0.0f, finite(params.magia_bebida));
            break;
        case MagicLine::Ward:
            out.magnitude = std::round(std::clamp(finite(params.magia_protecao_agua), 0.0f, 1.0f) * 100.0f);
            break;
        case MagicLine::Dry:
            out.magnitude = std::max(0.0f, finite(params.magia_secar_custo));
            break;
        case MagicLine::Shelter:
            {
                const float scale = (std::isfinite(timescale) && timescale > 0.0f) ? timescale : 20.0f;
                const float hours = ConjuredShelterHours(ShelterKindOf(entry), params);
                out.duration = static_cast<int>(std::lround(std::max(0.0f, finite(hours)) * 3600.0f / scale));
            }
            break;
        }
        return out;
    }
}
