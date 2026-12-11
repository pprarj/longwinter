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

        // Two fractions on one value multiply: 1 - (1 - a)(1 - b).
        float Compose(float a, float b)
        {
            return 1.0f - (1.0f - Clamp01(a)) * (1.0f - Clamp01(b));
        }

        float PenaltyOf(Axis axis, const Consequences& c)
        {
            switch (axis) {
            case Axis::Health:
                return c.frostbite_health_penalty;
            // D257: the frostbitten body slows every regeneration, on top
            // of the stage.
            case Axis::Magicka:
                return Compose(c.magicka_regen_penalty, c.frostbite.regen);
            case Axis::Stamina:
                return Compose(Compose(c.stamina_regen_penalty, c.heatstroke_stamina_penalty), c.frostbite.regen);
            case Axis::HealRate:
                return Compose(c.health_regen_penalty, c.frostbite.regen);
            case Axis::Speed:
                // D257: frostbitten feet, a third factor.
                return Compose(Compose(c.volume.movimento, c.thermal_slowness), c.frostbite.speed);
            case Axis::WeaponRight:
            case Axis::WeaponLeft:
                return c.volume.velocidade_ataque_corpo_a_corpo;
            case Axis::Bow:
                // D257: frostbitten hands draw the bow slower.
                return Compose(c.volume.tempo_de_puxar_arco, c.frostbite.bow);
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
                // D256: skill axes are in points; the step is passo_minimo points.
                return IsSkillAxis(axis) ? 1.0f : 0.0f;
            }
        }
    }

    bool IsSkillAxis(Axis axis)
    {
        return axis >= Axis::OneHanded && axis <= Axis::Speech;
    }

    float SkillPoints(Axis axis, const Consequences& c)
    {
        const SkillPenalty& s = c.stage_skills;
        const SkillPenalty& f = c.frostbite.skills;
        switch (axis) {
        case Axis::OneHanded:
        case Axis::TwoHanded:
        case Axis::Archery:
        case Axis::Block:
            return std::max(0.0f, Finite(s.combat) + Finite(f.combat));
        case Axis::Alteration:
        case Axis::Conjuration:
        case Axis::Destruction:
        case Axis::Illusion:
        case Axis::Restoration:
            return std::max(0.0f, Finite(s.magic) + Finite(f.magic));
        case Axis::Lockpicking:
        case Axis::Pickpocket:
            return std::max(0.0f, Finite(s.thievery) + Finite(f.thievery));
        case Axis::Sneak:
            return std::max(0.0f, Finite(s.sneak) + Finite(f.sneak));
        case Axis::Speech:
            return std::max(0.0f, Finite(s.speech) + Finite(f.speech));
        default:
            return 0.0f;
        }
    }

    float SkillTarget(float points, float without_ours)
    {
        const float p = std::max(0.0f, Finite(points));
        const float room = std::max(0.0f, Finite(without_ours));
        return -std::min(p, room);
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
        case Axis::OneHanded:
            return "one_handed";
        case Axis::TwoHanded:
            return "two_handed";
        case Axis::Archery:
            return "archery";
        case Axis::Block:
            return "block";
        case Axis::Alteration:
            return "alteration";
        case Axis::Conjuration:
            return "conjuration";
        case Axis::Destruction:
            return "destruction";
        case Axis::Illusion:
            return "illusion";
        case Axis::Restoration:
            return "restoration";
        case Axis::Lockpicking:
            return "lockpicking";
        case Axis::Pickpocket:
            return "pickpocket";
        case Axis::Sneak:
            return "sneak";
        case Axis::Speech:
            return "speech";
        default:
            return "?";
        }
    }

    float AxisTarget(Axis axis, const Consequences& consequences, const AxisReading& reading, const ConsequenceParams& params)
    {
        if (IsSkillAxis(axis)) {
            return SkillTarget(SkillPoints(axis, consequences), reading.current - reading.ours);
        }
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
        case RestoreBranch::NotPersisted:
            return Finite(saved);
        default:
            return 0.0f;
        }
    }

    float ReappliedOnRestore(RestoreBranch branch, float saved)
    {
        return branch == RestoreBranch::NotPersisted ? Finite(saved) : 0.0f;
    }
}
