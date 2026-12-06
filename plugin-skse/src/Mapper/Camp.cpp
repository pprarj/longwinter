#include "Mapper/Camp.h"
#include "Mapper/CampPlan.h"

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
        case ShelterGrade::Improvisada: return "Improvisada";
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
        case ShelterMaterial::Simples: return "Simples";
        }
        return "?";
    }

    const char* ToString(TentModel model)
    {
        switch (model) {
        case TentModel::Proprio: return "proprio";
        case TentModel::Conjurado: return "conjurado";
        case TentModel::Atual: break;
        }
        return "atual";
    }

    TentModel TentModelOf(int value)
    {
        return value == 1 ? TentModel::Proprio : TentModel::Atual;
    }

    float OwnShellScale(ShelterGrade grade)
    {
        if (grade == ShelterGrade::Avancada) return kMediumTentScale;
        if (grade == ShelterGrade::Especial) return kLargeTentScale;
        return 1.0f;
    }

    std::optional<TentGeometry> OwnTentGeometryOf(ShelterGrade grade, ShelterMaterial material, bool original_size)
    {
        // D349 (the D278 rule), measured with Dev/Sondas/fase12-f/medir.py on
        // the Codex consolidated meshes (medida.txt): the reach of the
        // collision hulls from the camp point, the render canvas ahead of it
        // (the entrance) and to the side below 200 units, divided by 70. Both
        // materials measure the same in every size.
        (void)material;
        switch (grade) {
        case ShelterGrade::Improvisada: return TentGeometry{ 1.46f, 1.49f, 1.85f }; // encerada_descartavel
        case ShelterGrade::Basica: return TentGeometry{ 1.71f, 1.48f, 2.24f };
        case ShelterGrade::Avancada: return original_size ? TentGeometry{ 4.14f, 4.26f, 5.44f } : TentGeometry{ 2.95f, 3.03f, 3.88f };
        case ShelterGrade::Especial: return original_size ? TentGeometry{ 6.22f, 4.93f, 5.89f } : TentGeometry{ 4.24f, 3.36f, 4.02f };
        default: return std::nullopt;
        }
    }

    std::optional<TentGeometry> ConjuredGeometryOf(ShelterGrade grade)
    {
        // D354, measured by Dev/Sondas/fase12-f/medir.py (medida.txt, the
        // D278 rule) on the installed ethereal meshes: the lesser shelter at
        // scale 1, the greater shell at 1.5.
        switch (grade) {
        case ShelterGrade::Avancada: return TentGeometry{ 1.44f, 1.32f, 1.46f };
        case ShelterGrade::Especial: return TentGeometry{ 4.24f, 3.71f, 4.28f };
        default: return std::nullopt;
        }
    }

    float ConjuredShellScale(ShelterGrade grade)
    {
        return grade == ShelterGrade::Especial ? kConjuredShellScaleMaior : 1.0f;
    }

    float OwnTentArtCenterUnits(const Shelter& shelter)
    {
        // D354: the ethereal meshes open at their origin too; the camp point
        // is the middle of the hulls (medida.txt: c 90, and 156 x 1.5).
        if (shelter.model == TentModel::Conjurado) {
            switch (shelter.grade) {
            case ShelterGrade::Avancada: return 90.0f;
            case ShelterGrade::Especial: return 234.0f;
            default: return 0.0f;
            }
        }
        // D349: the large meshes (largewideleather, lw_fur_tent_shell) run
        // y -30..659 from an origin at the entrance; their hulls -23..653.
        return shelter.model == TentModel::Proprio && shelter.grade == ShelterGrade::Especial ? 315.0f * (shelter.original_size ? 1.0f : kLargeTentScale) : 0.0f;
    }

    GroundPoint TentCenterFromRef(float ref_x, float ref_y, float ref_angle_z, const Shelter& shelter, float ref_angle_x)
    {
        const bool lined = shelter.model == TentModel::Proprio && shelter.grade == ShelterGrade::Especial &&
            shelter.material == ShelterMaterial::Forrada;
        const float c = OwnTentArtCenterUnits(shelter) * (lined ? std::cos(Finite(ref_angle_x)) : 1.0f);
        const float a = Finite(ref_angle_z);
        return { Finite(ref_x) + c * std::sin(a), Finite(ref_y) + c * std::cos(a) };
    }

    GroundPoint TentRefFromCenter(float center_x, float center_y, float ref_angle_z, const Shelter& shelter)
    {
        const float c = OwnTentArtCenterUnits(shelter);
        const float a = Finite(ref_angle_z);
        return { Finite(center_x) - c * std::sin(a), Finite(center_y) - c * std::cos(a) };
    }

    float ShelterRadiusMeters(const Shelter& shelter, const MapperParams& params)
    {
        if (shelter.model == TentModel::Proprio) {
            if (const auto own = OwnTentGeometryOf(shelter.grade, shelter.material, shelter.original_size)) {
                return own->raio_metros;
            }
        }
        if (shelter.model == TentModel::Conjurado) {
            return ConjuredBarrierOf(shelter.grade).Radius() / kUnitsPerMeter;
        }
        return GradeValuesOf(shelter.grade, params).raio_metros;
    }

    ShelterGradeValues GradeValuesOf(ShelterGrade grade, const MapperParams& params)
    {
        switch (grade) {
        case ShelterGrade::Improvisada: return params.abrigo_improvisada;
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
        case ShelterMaterial::Simples: return params.material_simples;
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
        // D245: the canvas keeps out its share of the wind; 1 is all of it.
        const float sealed = std::clamp(Finite(MaterialValuesOf(shelter.material, params).veda_vento), 0.0f, 1.0f);
        out.wind_raw = (std::isfinite(place.wind_raw) ? place.wind_raw : 0.0f) * (1.0f - sealed);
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
            if (distance > ShelterRadiusMeters(candidate.shelter, params) * kUnitsPerMeter) {
                continue;
            }
            const bool spell = candidate.shelter.model == TentModel::Conjurado;
            const bool best_spell = best.model == TentModel::Conjurado;
            if (spell != best_spell ? spell : grade > best.grade || (grade == best.grade && distance < best_distance)) {
                best = candidate.shelter;
                best_distance = distance;
            }
        }
        return best;
    }

    bool WithinConjuredHeight(ShelterGrade grade, float relative_z)
    {
        // Ground at the edge need not be at the height of the camp point.
        return relative_z >= -kUnitsPerMeter && relative_z <= ConjuredBarrierOf(grade).Height();
    }

    float LinedCanvasCoverage(ShelterGrade grade, float across, float along, float height)
    {
        if ((grade != ShelterGrade::Avancada && grade != ShelterGrade::Especial) || std::abs(height) > 150.0f) {
            return 0.0f;
        }
        const bool large = grade == ShelterGrade::Especial;
        const float side = large ? 365.0f : 325.0f;
        const float back = large ? 325.0f : 270.0f;
        const float front = large ? 345.0f : 298.0f;
        const float edge = (std::min)({ side - std::abs(across), along + back, front - along });
        return std::clamp(edge / (0.8f * kUnitsPerMeter), 0.0f, 1.0f);
    }

    float LinedFireDistance(float distance_units, float covered_fraction)
    {
        const float under_canvas = (std::min)(distance_units, 2.4f * kUnitsPerMeter);
        return std::lerp(distance_units, under_canvas, std::clamp(covered_fraction, 0.0f, 1.0f));
    }

    bool UnderLesserCanvas(float dx, float dy, float dz, float yaw, float scale)
    {
        if (!(scale > 0.0f) || !std::isfinite(scale)) {
            return false;
        }
        const float c = std::cos(yaw), s = std::sin(yaw);
        const float across = (dx * c - dy * s) / scale;
        const float along = (dx * s + dy * c) / scale;
        const float height = dz / scale;
        // Cross sections of the lesser Veil at local Y=2 and 179, in
        // unscaled mesh units, projected onto the tent reference.
        const float x = std::abs(across);
        if (!(x <= 99.0f && along >= 2.0f && along <= 179.0f && height >= -28.0f)) {
            return false;
        }
        constexpr std::array samples{ 0.0f, 30.0f, 60.0f, 75.0f, 85.0f, 95.0f, 99.0f };
        constexpr std::array front{ 165.0f, 141.0f, 110.0f, 90.0f, 71.0f, 38.0f, 0.0f };
        constexpr std::array rear{ 148.0f, 124.0f, 93.0f, 70.0f, 47.0f, 0.0f, 0.0f };
        const auto right = static_cast<std::size_t>(std::lower_bound(samples.begin() + 1, samples.end(), x) - samples.begin());
        const auto left = right - 1;
        const float tx = (x - samples[left]) / (samples[right] - samples[left]);
        const float ty = (along - 2.0f) / 177.0f;
        const float roof = std::lerp(std::lerp(front[left], front[right], tx),
            std::lerp(rear[left], rear[right], tx), ty);
        return roof > 20.0f && height + 20.0f <= roof;
    }

    float GreaterCanvasCoverage(float across, float along, float height)
    {
        if (std::abs(height) > 150.0f) {
            return 0.0f;
        }
        // The tent's roof, centred on the layout anchor at 1.5x scale.
        // The enclosing spell field is wider and only uses normal fire heat.
        constexpr float half_width = 279.0f;
        constexpr float half_length = 246.0f;
        const float edge = (1.0f - std::hypot(across / half_width, along / half_length)) * half_length;
        return std::clamp(edge / (0.8f * kUnitsPerMeter), 0.0f, 1.0f);
    }

    float GreaterFireDistance(float distance_units, float covered_fraction)
    {
        const float cover = std::clamp(covered_fraction, 0.0f, 1.0f);
        return LinedFireDistance(distance_units, cover * cover * (3.0f - 2.0f * cover));
    }

    const char* ConjuredCrossing::Update(std::uint32_t field, bool inside)
    {
        if (field_id != field) {
            field_id = field;
            announced_inside = inside;
            pending = false;
            return nullptr;
        }
        if (!field_id || inside == announced_inside) {
            pending = false;
            return nullptr;
        }
        if (!pending) {
            pending = true;
            return nullptr;
        }
        pending = false;
        announced_inside = inside;
        return inside ? "You enter the conjured shelter." : "You leave the conjured shelter.";
    }

    bool IsReusable(const CampPiece& piece)
    {
        switch (piece.kind) {
        case CampPieceKind::Tent: return piece.permanent; // D246: the single-use tent is spent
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

    BlueprintMenuReaction ReactToMenu(const std::string& menu_name, bool pauses_game, bool uses_cursor)
    {
        if (menu_name == "Journal Menu") {
            return BlueprintMenuReaction::Cancel; // D213
        }
        return pauses_game || uses_cursor ? BlueprintMenuReaction::End : BlueprintMenuReaction::Keep;
    }
}
