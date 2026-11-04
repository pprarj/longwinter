#include "Mapper/Magic.h"

#include "Engine/Thermal/DifficultyTable.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Camp.h"

#include <algorithm>
#include <cmath>

namespace Longwinter::Mapper
{
    using namespace Engine::Thermal;

    namespace
    {
        float Finite(float value, float fallback = 0.0f)
        {
            return std::isfinite(value) ? value : fallback;
        }


        // How much one degree of magic_bonus moves the environment: the
        // severity outside, one inside a shelter (the offset undoes the
        // severity on every heat term, magic included).
        float EnvironmentPerDegree(const CellClimate& place, Difficulty level)
        {
            if (place.sheltered) {
                return 1.0f;
            }
            const float severity = GetDifficultyMultipliers(level).severidade_ambiente;
            return (std::isfinite(severity) && severity > 0.0f) ? severity : 1.0f;
        }

        float Positive(float value)
        {
            return std::max(0.0f, Finite(value));
        }
    }

    // The environment the core computes, without the magic term. Same
    // formula as the core's first step, with the shelter's heat rule the
    // Assemble applies (ShelterHeatOffset).
    float EnvironmentWithoutMagic(const ThermalInput& input, const CellClimate& place, const ThermalParams& thermal)
    {
        ThermalInput probe = input;
        probe.magic_bonus = 0.0f;
        const float heat = HeatReceived(probe, thermal);
        const float offset = ShelterHeatOffset(heat, place, probe.difficulty);
        const float sealing = std::clamp(Finite(probe.clothing_sealing), 0.0f, 1.0f);
        const float wind = Finite(probe.wind_raw) * (1.0f - sealing);
        const float severity = GetDifficultyMultipliers(probe.difficulty).severidade_ambiente;
        // D160: the drying cost is part of the core's first step.
        const float drying = EvaporativeCost(probe.evaporation, thermal);
        return (Finite(probe.ambient_temp) + wind + Finite(heat) + offset - drying) * severity;
    }

    const char* ToString(MagicTier tier)
    {
        switch (tier) {
        case MagicTier::None: return "None";
        case MagicTier::Novato: return "Novato";
        case MagicTier::Aprendiz: return "Aprendiz";
        case MagicTier::Adepto: return "Adepto";
        }
        return "?";
    }

    const char* ToString(ConjuredShelter kind)
    {
        switch (kind) {
        case ConjuredShelter::Menor: return "Menor";
        case ConjuredShelter::Maior: return "Maior";
        }
        return "?";
    }

    float TierDegrees(const MagicTierValues& line, MagicTier tier)
    {
        switch (tier) {
        case MagicTier::Novato: return Positive(line.novato);
        case MagicTier::Aprendiz: return Positive(line.aprendiz);
        case MagicTier::Adepto: return Positive(line.adepto);
        case MagicTier::None: break;
        }
        return 0.0f;
    }

    MagicHeat ComputeMagicHeat(const ActiveMagic& magic,
        const ThermalInput& input,
        const CellClimate& place,
        const MapperParams& params,
        const ThermalParams& thermal)
    {
        MagicHeat out;
        out.environment = EnvironmentWithoutMagic(input, place, thermal);
        const float per_degree = EnvironmentPerDegree(place, input.difficulty);

        // The deficit and the surplus, in degrees of magic_bonus.
        const float deficit = Positive(-out.environment) / per_degree;
        const float surplus = Positive(out.environment) / per_degree;

        out.skin = std::min(TierDegrees(params.magia_pele, magic.skin), deficit);
        out.skin_spare = std::max(0.0f, TierDegrees(params.magia_pele, magic.skin) - out.skin);
        out.cooling = std::min(TierDegrees(params.magia_vento, magic.cooling), surplus);
        out.bonus = out.skin - out.cooling;
        return out;
    }

    Relief Soothe(float body_temp, float exposure_debt, MagicTier tier, const MapperParams& params)
    {
        Relief out;
        out.body_temp = Finite(body_temp);
        out.exposure_debt = Positive(exposure_debt);
        if (out.body_temp >= 0.0f) {
            return out;
        }
        out.applied = std::min(TierDegrees(params.magia_alivio, tier), -out.body_temp);
        out.body_temp += out.applied;
        out.exposure_debt += out.applied * Positive(params.magia_alivio_rebote);
        return out;
    }

    Relief ColdDrink(float body_temp, float exposure_debt, const MapperParams& params)
    {
        Relief out;
        out.body_temp = Finite(body_temp);
        out.exposure_debt = Positive(exposure_debt);
        if (out.body_temp <= 0.0f) {
            return out;
        }
        out.applied = std::min(Positive(params.magia_bebida), out.body_temp);
        out.body_temp -= out.applied;
        return out;
    }

    float ConjuredShelterHours(ConjuredShelter kind, const MapperParams& params)
    {
        if (kind == ConjuredShelter::Maior) {
            return std::max(kGreaterShelterMinimumHours, Finite(params.magia_abrigo_maior_horas));
        }
        return Positive(params.magia_abrigo_menor_horas);
    }

    bool ConjuredShelterExpired(ConjuredShelter kind, float placed_hours, float now_hours, const MapperParams& params)
    {
        if (!std::isfinite(placed_hours) || !std::isfinite(now_hours)) {
            return true;
        }
        return now_hours - placed_hours >= ConjuredShelterHours(kind, params);
    }
}
