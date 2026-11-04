#include "Apply/ActorAxes.h"

#include <algorithm>
#include <cmath>

namespace Longwinter::Apply
{
    namespace
    {
        float Finite(float value)
        {
            return std::isfinite(value) ? value : 0.0f;
        }

        float Fraction(float value)
        {
            return std::clamp(Finite(value), 0.0f, 1.0f);
        }

        // The melee multipliers rest at 0 and the game swings at normal speed
        // there: 0 (or anything not positive) is the neutral 1.
        float EffectiveMultiplier(float value)
        {
            return value > 0.0f ? value : 1.0f;
        }

        float Clamp01(float v) { return std::clamp(Finite(v), 0.0f, 1.0f); }

        float PenaltyOf(Axis axis, const Consequences& c)
        {
            switch (axis) {
            case Axis::Health:
                return c.frostbite_health_penalty;
            case Axis::Magicka:
                return c.magicka_regen_penalty;
            case Axis::Stamina:
                return c.stamina_regen_penalty;
            case Axis::HealRate:
                return c.health_regen_penalty;
            case Axis::Speed:
                {
                    // D133: volume e lentidao termica no MESMO eixo, multiplicativa.
                    const float v = Clamp01(c.volume.movimento);
                    const float t = Clamp01(c.thermal_slowness);
                    return 1.0f - (1.0f - v) * (1.0f - t);
                }
            case Axis::WeaponRight:
            case Axis::WeaponLeft:
                return c.volume.velocidade_ataque_corpo_a_corpo;
            case Axis::Bow:
                return c.volume.tempo_de_puxar_arco;
            default:
                return 0.0f;
            }
        }

        // What one whole unit of penalty is worth on the axis, in the actor
        // value's own units.
        float ScaleOf(Axis axis, const AxisReading& reading, const ConsequenceParams& params)
        {
            switch (axis) {
            case Axis::Health:
            case Axis::Magicka:
            case Axis::Stamina:
            case Axis::Speed:
            case Axis::HealRate:
                return std::max(0.0f, Finite(reading.base));
            case Axis::WeaponRight:
            case Axis::WeaponLeft:
                return EffectiveMultiplier(Finite(reading.current - reading.ours));
            case Axis::Bow:
                return std::max(0.0f, Finite(params.arco_escala));
            default:
                return 0.0f;
            }
        }
    }

    const char* ToString(Axis axis)
    {
        switch (axis) {
        case Axis::Health:
            return "health";
        case Axis::Magicka:
            return "magicka";
        case Axis::Stamina:
            return "stamina";
        case Axis::Speed:
            return "speed";
        case Axis::WeaponRight:
            return "weapon_right";
        case Axis::WeaponLeft:
            return "weapon_left";
        case Axis::Bow:
            return "bow";
        case Axis::HealRate:
            return "heal_rate";
        default:
            return "?";
        }
    }

    float AxisTarget(Axis axis, const Consequences& consequences, const AxisReading& reading, const ConsequenceParams& params)
    {
        const float penalty = Fraction(PenaltyOf(axis, consequences));
        if (penalty <= 0.0f) {
            return 0.0f;
        }
        switch (axis) {
        case Axis::WeaponRight:
        case Axis::WeaponLeft:
            {
                // Bring the EFFECTIVE multiplier to (1 - penalty) of what it
                // is without us. From the resting 0 that means writing the
                // whole (1 - penalty): 0 and 1 are the same speed, and a
                // small negative number would not be.
                const float without = Finite(reading.current - reading.ours);
                const float wanted = EffectiveMultiplier(without) * (1.0f - penalty);
                return Finite(wanted - without);
            }
        default:
            return Finite(-penalty * ScaleOf(axis, reading, params));
        }
    }

    float AxisMinStep(Axis axis, const AxisReading& reading, const ConsequenceParams& params)
    {
        return std::max(0.0f, Finite(params.passo_minimo)) * ScaleOf(axis, reading, params);
    }

    const char* ToString(RestoreBranch branch)
    {
        switch (branch) {
        case RestoreBranch::Nothing:
            return "nothing";
        case RestoreBranch::Persisted:
            return "persisted";
        case RestoreBranch::NotPersisted:
            return "not_persisted";
        case RestoreBranch::Ambiguous:
            return "ambiguous";
        default:
            return "?";
        }
    }

    const char* ToString(ModifierPersistence persistence)
    {
        switch (persistence) {
        case ModifierPersistence::Persists:
            return "persists";
        case ModifierPersistence::Lost:
            return "lost";
        case ModifierPersistence::Unmeasured:
            return "unmeasured";
        default:
            return "?";
        }
    }

    ModifierPersistence AxisPersistence(Axis axis)
    {
        switch (axis) {
        case Axis::Health:
            return ModifierPersistence::Persists;
        case Axis::Speed:
        case Axis::WeaponRight:
        case Axis::WeaponLeft:
        case Axis::Bow:
            return ModifierPersistence::Lost;
        default:
            return ModifierPersistence::Unmeasured;
        }
    }

    RestoreBranch ClassifyRestore(float saved, float read, ModifierPersistence persistence)
    {
        const float s = Finite(saved);
        const float r = Finite(read);
        if (s == 0.0f) {
            return RestoreBranch::Nothing;
        }
        // Float sums of the same deltas can differ in the last bits once
        // another effect shares the slot; a thousandth of the saved size is
        // far below any penalty and far above that noise.
        const float tolerance = 1e-3f * std::max(1.0f, std::fabs(s));
        if (std::fabs(r - s) <= tolerance) {
            return RestoreBranch::Persisted;
        }
        if (std::fabs(r) <= tolerance) {
            return RestoreBranch::NotPersisted;
        }
        // Someone else writes the slot. On an axis whose modifier the load
        // is known to drop, what the actor carries is theirs alone.
        if (persistence == ModifierPersistence::Lost) {
            return RestoreBranch::NotPersisted;
        }
        return RestoreBranch::Ambiguous;
    }

    float RestoredTotal(RestoreBranch branch, float saved)
    {
        switch (branch) {
        case RestoreBranch::Persisted:
        case RestoreBranch::Ambiguous:
            return Finite(saved);
        default:
            return 0.0f;
        }
    }
}
