#include "Mapper/Magic.h"

#include "Engine/Thermal/DifficultyTable.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Camp.h"

#include <algorithm>
#include <cmath>
#include <string_view>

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
        // D212: the core's own first step, the fire capped and unscaled.
        probe.magic_bonus = ShelterHeatOffset(NonFireHeat(probe), place, probe.difficulty);
        return EffectiveEnvironment(probe, thermal);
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
        // D290: the temporary Resist Frost, in what the skin left of the deficit.
        out.resist = std::min(ResistFrostDegrees(magic.resist_frost, params), std::max(0.0f, deficit - out.skin));
        out.bonus = out.skin + out.resist - out.cooling;
        return out;
    }

    float ResistFrostDegrees(float resist_percent, const MapperParams& params)
    {
        const float cap = std::clamp(Finite(params.magia_resist_frio_teto), 0.0f, 100.0f);
        const float percent = std::clamp(Finite(resist_percent), 0.0f, cap);
        return percent * Positive(params.magia_resist_frio_graus) / 100.0f;
    }

    float WardShare(const ActiveMagic& magic, const MapperParams& params)
    {
        if (magic.ward == MagicTier::None) {
            return 0.0f;
        }
        return std::clamp(Finite(params.magia_protecao_agua), 0.0f, 1.0f);
    }

    float CoolingHold(const ThermalInput& input, const ThermalParams& thermal, float hold_share)
    {
        const float share = std::clamp(std::isfinite(hold_share) ? hold_share : 1.0f, 0.0f, 1.0f);
        if (share <= 0.0f) {
            return 0.0f;
        }
        const float env = EffectiveEnvironment(input, thermal);
        if (!std::isfinite(env) || env <= 0.0f) {
            return 0.0f;
        }
        const float floor_body = std::max(0.0f, Finite(input.prev_body_temp));
        ThermalInput probe = input;
        const auto body_with = [&](float hold) {
            probe.magic_bonus = input.magic_bonus - hold;
            return Tick(probe, thermal).body_temp;
        };
        const float free_body = body_with(0.0f);
        if (free_body <= floor_body) {
            return 0.0f;
        }
        // D338: the body may still rise by the part of the rise not held.
        const float ceiling = floor_body + (free_body - floor_body) * (1.0f - share);
        // At the end of the Assemble the shelter offset is already summed, so
        // one degree of magic moves the core environment by the severity.
        const float severity = GetDifficultyMultipliers(input.difficulty).severidade_ambiente;
        const float per_degree = (std::isfinite(severity) && severity > 0.0f) ? severity : 1.0f;
        const float most = env / per_degree;
        if (body_with(most) > ceiling) {
            return most; // the whole surplus cannot hold it: all of it, never past zero
        }
        float lo = 0.0f;
        float hi = most;
        for (int i = 0; i < 40; ++i) {
            const float mid = 0.5f * (lo + hi);
            if (body_with(mid) > ceiling) {
                lo = mid;
            } else {
                hi = mid;
            }
        }
        return hi;
    }

    SteamDryResult SteamDry(float body_temp, float wetness, bool in_water, const MapperParams& params)
    {
        SteamDryResult out;
        out.body_temp = Finite(body_temp);
        out.wetness = std::clamp(Finite(wetness), 0.0f, 1.0f);
        if (in_water) {
            out.refused = "water";
            return out;
        }
        if (out.wetness <= 0.001f) {
            out.refused = "dry";
            return out;
        }
        out.removed = out.wetness;
        out.cost = out.removed * Positive(params.magia_secar_custo);
        out.wetness = 0.0f;
        out.body_temp = std::max(-100.0f, out.body_temp - out.cost);
        return out;
    }

    const char* SteamDryText(const SteamDryResult& result)
    {
        if (result.refused && std::string_view(result.refused) == "water") {
            return "The water around you will not let go.";
        }
        if (result.refused) {
            return "There is no water on you to drive off.";
        }
        return "The water leaves you as steam, and takes some of your warmth with it.";
    }

    FireDryResult FireDry(float wetness, bool in_water, float since_last, const MapperParams& params)
    {
        FireDryResult out;
        out.wetness = std::clamp(Finite(wetness), 0.0f, 1.0f);
        if (Positive(params.fogo_seca) <= 0.0f) {
            return out;
        }
        if (in_water) {
            out.in_water = true;
            return out;
        }
        const float lock = Positive(params.fogo_seca_trava);
        if (lock > 0.0f && Finite(since_last) < lock) {
            out.held = true;
            return out;
        }
        out.counted = true;
        const float floor = std::clamp(Finite(params.fogo_seca_piso), 0.0f, 1.0f);
        if (out.wetness <= floor) {
            return out;
        }
        out.removed = std::min(Positive(params.fogo_seca), out.wetness - floor);
        out.wetness -= out.removed;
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

    RecastXp RecastGivesXp(const ActiveMagic& active)
    {
        RecastXp out;
        out.skin = active.skin == MagicTier::None;
        out.cooling = active.cooling == MagicTier::None;
        out.ward = active.ward == MagicTier::None;
        return out;
    }

    bool SootheGivesXp(float since_last, const MapperParams& params)
    {
        const float recarga = Positive(params.magia_alivio_recarga);
        return !(recarga > 0.0f && !(Finite(since_last) >= recarga));
    }

    Relief SootheGated(float body_temp, float exposure_debt, MagicTier tier, float since_last, const MapperParams& params)
    {
        const float recarga = Positive(params.magia_alivio_recarga);
        if (recarga > 0.0f && !(Finite(since_last) >= recarga)) {
            Relief out;
            out.body_temp = Finite(body_temp);
            out.exposure_debt = Positive(exposure_debt);
            out.held = true;
            return out;
        }
        return Soothe(body_temp, exposure_debt, tier, params);
    }

    const char* ReliefText(const Relief& relief)
    {
        if (relief.held) {
            return "The soothing spell has no warmth left to lend yet.";
        }
        if (relief.applied > 0.0f) {
            return "The warmth is borrowed: you will recover from the cold more slowly.";
        }
        return nullptr;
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
