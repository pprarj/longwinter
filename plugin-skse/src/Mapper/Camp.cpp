#include "Mapper/Camp.h"

#include <algorithm>
#include <cmath>

namespace Longwinter::Mapper
{
    namespace
    {
        // Tenda nao e casa: o lugar nunca vai inteiro a 0.
        constexpr float kShelterFractionMax = 0.95f;

        float Finite(float value)
        {
            return std::isfinite(value) ? value : 0.0f;
        }
    }

    const char* ToString(ShelterGrade grade)
    {
        switch (grade) {
        case ShelterGrade::None: return "None";
        case ShelterGrade::Lona: return "Lona";
        case ShelterGrade::Viagem: return "Viagem";
        case ShelterGrade::Inverno: return "Inverno";
        }
        return "?";
    }

    ShelterValues ShelterValuesOf(ShelterGrade grade, const MapperParams& params)
    {
        switch (grade) {
        case ShelterGrade::Lona: return params.abrigo_lona;
        case ShelterGrade::Viagem: return params.abrigo_viagem;
        case ShelterGrade::Inverno: return params.abrigo_inverno;
        case ShelterGrade::None: break;
        }
        return {};
    }

    CellClimate ApplyShelter(const CellClimate& place, const ShelterValues& shelter)
    {
        const float fraction = std::clamp(Finite(shelter.fracao), 0.0f, kShelterFractionMax);
        const float cut = std::clamp(Finite(shelter.corte_vento), 0.0f, 1.0f);

        CellClimate out = place;
        out.ambient_temp = place.ambient_temp + (0.0f - place.ambient_temp) * fraction;
        out.wind_raw = place.wind_raw * (1.0f - cut);
        out.shelter_fraction = fraction;
        out.shelter_wind_cut = cut;
        return out;
    }

    ShelterGrade ResolveShelter(const std::vector<NearbyShelter>& nearby, const MapperParams& params)
    {
        ShelterGrade best = ShelterGrade::None;
        for (const auto& shelter : nearby) {
            if (shelter.grade == ShelterGrade::None || !std::isfinite(shelter.distance_units)) {
                continue;
            }
            const float radius_units = ShelterValuesOf(shelter.grade, params).raio_metros * kUnitsPerMeter;
            if (std::abs(shelter.distance_units) <= radius_units) {
                best = (std::max)(best, shelter.grade);
            }
        }
        return best;
    }

    bool IsReusable(const CampPiece& piece)
    {
        switch (piece.kind) {
        case CampPieceKind::Tent: return true;
        case CampPieceKind::Campfire: return false;
        case CampPieceKind::Station: return piece.permanent;
        }
        return false;
    }

    ShelterGrade ShelterOf(const CampPiece& piece)
    {
        return piece.kind == CampPieceKind::Tent ? piece.shelter : ShelterGrade::None;
    }

    float BundleWeight(const std::vector<CampPiece>& bundle)
    {
        float total = 0.0f;
        for (const auto& piece : bundle) {
            total += (std::max)(0.0f, Finite(piece.weight));
        }
        return total;
    }

    ShelterGrade BestShelter(const std::vector<CampPiece>& mounted)
    {
        ShelterGrade best = ShelterGrade::None;
        for (const auto& piece : mounted) {
            best = (std::max)(best, ShelterOf(piece));
        }
        return best;
    }

    StrikeResult StrikeCamp(const std::vector<CampPiece>& mounted)
    {
        StrikeResult out;
        for (const auto& piece : mounted) {
            (IsReusable(piece) ? out.back_to_bundle : out.left_behind).push_back(piece);
        }
        return out;
    }

    bool CountsForGroupSweep(const GroupMember& member, const MapperParams& params)
    {
        if (member.is_player) {
            return true;
        }
        if (!member.recruited || !std::isfinite(member.distance_units)) {
            return false;
        }
        return std::abs(member.distance_units) <= params.grupo_raio_metros * kUnitsPerMeter;
    }
}
