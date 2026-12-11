#include "Mapper/Rest.h"

#include "Mapper/Camp.h"

#include <algorithm>
#include <cmath>

namespace Longwinter::Mapper
{
    namespace
    {
        constexpr float kDefaultTimescale = 20.0f;

        float Finite(float value)
        {
            return std::isfinite(value) ? value : 0.0f;
        }

        float NonNegative(float value)
        {
            return (std::max)(0.0f, Finite(value));
        }
    }

    CampComfort ResolveCampComfort(const std::vector<PlacedPiece>& placed,
        bool campfire_in_radius,
        const MapperParams& params)
    {
        return ResolveCampComfort(placed, {}, campfire_in_radius, params);
    }

    CampComfort ResolveCampComfort(const std::vector<PlacedPiece>& placed,
        const std::vector<ConjuredPiece>& conjured,
        bool campfire_in_radius,
        const MapperParams& params)
    {
        const float radius = params.acampamento_raio_metros * kUnitsPerMeter;
        bool conjured_camp = false;
        for (const auto& item : conjured) {
            if (item.kind == ConjuredShelter::Maior && std::isfinite(item.distance_units)
                && std::abs(item.distance_units) <= radius) {
                conjured_camp = true;
            }
        }
        std::vector<CampPiece> mounted;
        bool tent = false;
        for (const auto& item : placed) {
            if (!std::isfinite(item.distance_units) || std::abs(item.distance_units) > radius) {
                continue;
            }
            const CampCatalogEntry* entry = FindCampPlaced(item.placed_local);
            if (!entry) {
                continue;
            }
            tent = tent || entry->kind == CampPieceKind::Tent;
            mounted.push_back(ToCampPiece(*entry));
        }

        CampComfort out;
        if (!tent && !conjured_camp) {
            return out;
        }
        out.in_camp = true;
        out.physical_tent = tent;
        out.pieces = static_cast<int>(mounted.size()) + (conjured_camp ? 1 : 0);
        out.comfort = ComfortSum(mounted) + (conjured_camp ? NonNegative(params.magia_conforto_maior) : 0.0f);
        if (campfire_in_radius) {
            out.campfire = true;
            out.comfort += NonNegative(params.conforto_fogueira);
        }
        return out;
    }

    float RestCapSeconds(float comfort, const MapperParams& params, float timescale, float seasoned_rest)
    {
        const float scale = (std::isfinite(timescale) && timescale > 0.0f) ? timescale : kDefaultTimescale;
        const float cap = NonNegative(comfort) * NonNegative(params.segundos_por_ponto_de_conforto) / scale;
        return cap * (1.0f + std::clamp(Finite(seasoned_rest), 0.0f, 0.20f));
    }

    float StepRest(float remaining, bool in_camp, float cap, float dt, const MapperParams& params)
    {
        const float now = NonNegative(remaining);
        const float step = NonNegative(dt);
        const float ceiling = NonNegative(cap);
        const float ran = (std::max)(0.0f, now - step);
        if (!in_camp) {
            return ran;
        }
        if (now >= ceiling) {
            return (std::max)(ceiling, ran);
        }
        return (std::min)(ceiling, now + NonNegative(params.descanso_ganho_por_segundo) * step);
    }

    float RestOnSleep(float remaining, bool in_camp, float cap)
    {
        const float now = NonNegative(remaining);
        return in_camp ? (std::max)(now, NonNegative(cap)) : now;
    }

    bool IsRested(float remaining)
    {
        return std::isfinite(remaining) && remaining > 0.0f;
    }
}
