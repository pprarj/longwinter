#include "Mapper/Camp.h"

#include "Engine/Thermal/DifficultyTable.h"

#include <algorithm>
#include <cmath>

namespace Longwinter::Mapper
{
    using namespace Engine::Thermal;

    namespace
    {
        float Finite(float value)
        {
            return std::isfinite(value) ? value : 0.0f;
        }
    }

    const char* ToString(ShelterGrade grade)
    {
        switch (grade) {
        case ShelterGrade::None: return "None";
        case ShelterGrade::Basica: return "Basica";
        case ShelterGrade::Avancada: return "Avancada";
        case ShelterGrade::Especial: return "Especial";
        }
        return "?";
    }

    const char* ToString(ShelterMaterial material)
    {
        switch (material) {
        case ShelterMaterial::Encerada: return "Encerada";
        case ShelterMaterial::Forrada: return "Forrada";
        }
        return "?";
    }

    ShelterGradeValues GradeValuesOf(ShelterGrade grade, const MapperParams& params)
    {
        switch (grade) {
        case ShelterGrade::Basica: return params.abrigo_basica;
        case ShelterGrade::Avancada: return params.abrigo_avancada;
        case ShelterGrade::Especial: return params.abrigo_especial;
        case ShelterGrade::None: break;
        }
        return {};
    }

    ShelterMaterialValues MaterialValuesOf(ShelterMaterial material, const MapperParams& params)
    {
        switch (material) {
        case ShelterMaterial::Encerada: return params.material_encerada;
        case ShelterMaterial::Forrada: return params.material_forrada;
        }
        return {};
    }

    float ShelterFloor(const Shelter& shelter, const MapperParams& params)
    {
        if (shelter.grade == ShelterGrade::None) {
            return 0.0f;
        }
        return GradeValuesOf(shelter.grade, params).piso + Finite(MaterialValuesOf(shelter.material, params).piso_desloca);
    }

    float ShelterSunOf(const Shelter& shelter, Difficulty level, const MapperParams& params)
    {
        if (shelter.grade == ShelterGrade::None) {
            return 0.0f;
        }
        const float by_level = level == Difficulty::Basico ? params.sol_basico
            : level == Difficulty::Realista                ? params.sol_realista
                                                           : params.sol_intermediario;
        const float held = std::clamp(Finite(MaterialValuesOf(shelter.material, params).retem_sol), 0.0f, 1.0f);
        return (std::max)(0.0f, Finite(by_level)) * held;
    }

    CellClimate ApplyShelter(const CellClimate& place, const Shelter& shelter, Difficulty level, const MapperParams& params)
    {
        CellClimate out = place;
        if (shelter.grade == ShelterGrade::None) {
            return out;
        }

        const float severity = GetDifficultyMultipliers(level).severidade_ambiente;
        const float sev = (std::isfinite(severity) && severity > 0.0f) ? severity : 1.0f;
        const float floor = ShelterFloor(shelter, params);
        // The tent warms in the sun, and the sun lifts the FLOOR, not the
        // place. Added after the division, it reaches the target as
        // sun * severity. How MUCH sun is the level's call. Being a floor,
        // the tent is never warmer than the place outside where the floor
        // does not hold.
        const float sun = place.sunny_day ? ShelterSunOf(shelter, level, params) : 0.0f;
        // D160 (M5): inside, the general sun of the open place is shaded;
        // the tent's own (above) takes its place - never both.
        const float shaded = place.ambient_temp - (std::isfinite(place.sun_term) ? (std::max)(0.0f, place.sun_term) : 0.0f);
        out.ambient_temp = shaded;
        out.sun_term = 0.0f;
        out.wind_raw = 0.0f;
        out.sheltered = true;
        if (std::isfinite(floor)) {
            out.ambient_temp = (std::max)(shaded, floor / sev + sun);
            out.shelter_floor = floor;
            out.shelter_sun = sun;
        }
        return out;
    }

    float ShelterHeatOffset(float heat_received, const CellClimate& place, Difficulty level)
    {
        if (!place.sheltered || !std::isfinite(heat_received)) {
            return 0.0f;
        }
        const float severity = GetDifficultyMultipliers(level).severidade_ambiente;
        const float sev = (std::isfinite(severity) && severity > 0.0f) ? severity : 1.0f;
        return heat_received * (1.0f / sev - 1.0f);
    }

    ShelterWetness ShelterWetnessOf(const Shelter& shelter, const MapperParams& params)
    {
        if (shelter.grade == ShelterGrade::None) {
            return {};
        }
        const auto material = MaterialValuesOf(shelter.material, params);
        ShelterWetness out;
        out.rain_block = std::clamp(Finite(material.barra_chuva), 0.0f, 1.0f);
        out.snow_block = 1.0f; // D034: neve nao entra em tenda nenhuma
        out.dry = (std::max)(0.0f, Finite(material.secar));
        return out;
    }

    Shelter ResolveShelter(const std::vector<NearbyShelter>& nearby, const MapperParams& params)
    {
        Shelter best;
        float best_distance = 0.0f;
        for (const auto& candidate : nearby) {
            const ShelterGrade grade = candidate.shelter.grade;
            if (grade == ShelterGrade::None || !std::isfinite(candidate.distance_units)) {
                continue;
            }
            const float distance = std::abs(candidate.distance_units);
            if (distance > GradeValuesOf(grade, params).raio_metros * kUnitsPerMeter) {
                continue;
            }
            if (grade > best.grade || (grade == best.grade && distance < best_distance)) {
                best = candidate.shelter;
                best_distance = distance;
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

    Shelter ShelterOf(const CampPiece& piece)
    {
        return piece.kind == CampPieceKind::Tent ? piece.shelter : Shelter{};
    }

    float BundleWeight(const std::vector<CampPiece>& bundle)
    {
        float total = 0.0f;
        for (const auto& piece : bundle) {
            total += (std::max)(0.0f, Finite(piece.weight));
        }
        return total;
    }

    Shelter BestShelter(const std::vector<CampPiece>& mounted)
    {
        Shelter best;
        for (const auto& piece : mounted) {
            const Shelter candidate = ShelterOf(piece);
            if (candidate.grade > best.grade) {
                best = candidate;
            }
        }
        return best;
    }

    float ComfortSum(const std::vector<CampPiece>& mounted)
    {
        float total = 0.0f;
        for (const auto& piece : mounted) {
            total += (std::max)(0.0f, Finite(piece.comfort));
        }
        return total;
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
