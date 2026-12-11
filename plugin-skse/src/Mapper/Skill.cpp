#include "Mapper/Skill.h"

#include <algorithm>
#include <cmath>

namespace Longwinter::Mapper
{
    namespace
    {
        float Finite(float value, float fallback)
        {
            return std::isfinite(value) ? value : fallback;
        }

        int StartLevel(const MapperParams& params)
        {
            return (std::clamp)(params.pericia_nivel_inicial, 0, 99);
        }

        int TopLevel(const MapperParams& params)
        {
            return (std::max)(StartLevel(params) + 1, (std::min)(params.pericia_nivel_maximo, 100));
        }

        float NonNegative(float value)
        {
            return std::isfinite(value) ? (std::max)(0.0f, value) : 0.0f;
        }

        // A lock in game hours: pays when the lock hours have passed since the
        // last paid event. A clock that went back (a console edit) pays and
        // restarts the lock.
        SkillGrant TimedGrant(float& last_hours, float now_hours, float lock_hours, float xp)
        {
            SkillGrant grant;
            const float value = NonNegative(xp);
            if (value <= 0.0f) {
                grant.refused = "zero";
                return grant;
            }
            if (!std::isfinite(now_hours)) {
                grant.refused = "clock";
                return grant;
            }
            const float since = now_hours - last_hours;
            if (since >= 0.0f && since < NonNegative(lock_hours)) {
                grant.refused = "lock";
                return grant;
            }
            last_hours = now_hours;
            grant.xp = value;
            return grant;
        }
    }

    const char* ToString(SkillTree tree)
    {
        return tree == SkillTree::Camping ? "Camping" : "Survival";
    }

    const char* ToString(SkillSource source)
    {
        switch (source) {
        case SkillSource::Cold:
            return "cold";
        case SkillSource::Mount:
            return "mount";
        case SkillSource::Fire:
            return "fire";
        case SkillSource::Sleep:
            return "sleep";
        }
        return "?";
    }

    SkillTree TreeOf(SkillSource source)
    {
        return source == SkillSource::Cold ? SkillTree::Survival : SkillTree::Camping;
    }

    int PerkRequiredLevel(int standard_level, const MapperParams& params)
    {
        return (std::min)(standard_level, TopLevel(params));
    }

    SkillLevel ReadSkill(float level, float ratio, float points, const MapperParams& params)
    {
        SkillLevel out;
        const int start = StartLevel(params);
        const int top = TopLevel(params);
        const float l = Finite(level, 0.0f);
        const int whole = l > 0.0f ? static_cast<int>(std::floor(l + 1.0e-4f)) : 0;
        out.level = (std::clamp)(whole, start, top);
        const float r = Finite(ratio, 0.0f);
        out.ratio = (r >= 0.0f && r < 1.0f && out.level < top) ? r : 0.0f;
        const float p = Finite(points, 0.0f);
        out.points = p > 0.0f ? static_cast<int>(std::floor(p + 1.0e-4f)) : 0;
        return out;
    }

    float XpToNextLevel(int level, const MapperParams& params)
    {
        const float base = Finite(params.pericia_xp_por_nivel, 1.0f);
        const float step = Finite(params.pericia_xp_passo, 0.0f);
        const float need = base + step * static_cast<float>(level - StartLevel(params));
        return (std::max)(0.01f, need);
    }

    SkillAdvance AdvanceSkill(const SkillLevel& skill, float xp, int owned, const MapperParams& params)
    {
        SkillAdvance out;
        out.before = skill;
        out.after = skill;
        out.xp = NonNegative(xp);
        const int top = TopLevel(params);
        const int per_point = (std::clamp)(params.pericia_niveis_por_ponto, 1, 100);
        const int owned_clamped = (std::clamp)(owned, 0, kPerksPerTree);
        SkillLevel& s = out.after;
        if (s.level >= top) {
            s.level = top;
            s.ratio = 0.0f;
            out.at_max = true;
            return out;
        }
        float bank = s.ratio * XpToNextLevel(s.level, params) + out.xp;
        // One level per pass; the top bounds the loop.
        while (s.level < top) {
            const float need = XpToNextLevel(s.level, params);
            if (bank + 1.0e-5f < need) {
                break;
            }
            bank = (std::max)(0.0f, bank - need);
            ++s.level;
            ++out.levels;
            if (s.level % per_point == 0) {
                if (s.points + owned_clamped < kPerksPerTree) {
                    ++s.points;
                    ++out.points_granted;
                } else {
                    ++out.points_held;
                }
            }
        }
        if (s.level >= top) {
            s.level = top;
            s.ratio = 0.0f;
            out.at_max = true;
        } else {
            s.ratio = (std::clamp)(bank / XpToNextLevel(s.level, params), 0.0f, 0.9999f);
        }
        return out;
    }

    bool RecoverLevel100Point(SkillLevel& skill, int owned, const MapperParams& params)
    {
        // The published tree capped owned + free at three. The standard
        // schedule from level 15 crossed its fourth threshold at 100.
        // Spending moves points into owned perks, so the sum stays four.
        if (params.pericia_nivel_inicial != 15 || params.pericia_nivel_maximo != 100 ||
            params.pericia_niveis_por_ponto != 25 || skill.level != 100 ||
            skill.points < 0 || skill.points > 3 || owned != 3 - skill.points) {
            return false;
        }
        ++skill.points;
        return true;
    }

    int GameDayOf(float game_hours)
    {
        if (!std::isfinite(game_hours) || game_hours < 0.0f) {
            return -1;
        }
        return static_cast<int>(std::floor(game_hours / 24.0f));
    }

    SkillGrant GrantMount(SkillLocks& locks, float now_hours, const MapperParams& params)
    {
        return TimedGrant(locks.mount_hours, now_hours, params.pericia_trava_montar_horas, params.pericia_xp_montar);
    }

    SkillGrant GrantFire(SkillLocks& locks, float now_hours, const MapperParams& params)
    {
        return TimedGrant(locks.fire_hours, now_hours, params.pericia_trava_fogueira_horas, params.pericia_xp_fogueira);
    }

    SkillGrant GrantSleep(SkillLocks& locks, float now_hours, bool in_tent, const MapperParams& params)
    {
        SkillGrant grant;
        if (!in_tent) {
            grant.refused = "no_tent";
            return grant;
        }
        const float value = NonNegative(params.pericia_xp_dormir);
        if (value <= 0.0f) {
            grant.refused = "zero";
            return grant;
        }
        const int day = GameDayOf(now_hours);
        if (day < 0) {
            grant.refused = "clock";
            return grant;
        }
        // Once per game day, as the Campfire tent sleep (D295).
        if (day == locks.sleep_day) {
            grant.refused = "same_day";
            return grant;
        }
        locks.sleep_day = day;
        grant.xp = value;
        return grant;
    }

    const char* ColdRefusal(const ColdExposure& exposure)
    {
        if (exposure.blueprint) {
            return "blueprint";
        }
        if (exposure.interior) {
            return "interior";
        }
        if (exposure.sheltered) {
            return "sheltered";
        }
        if (exposure.near_heat) {
            return "near_heat";
        }
        if (!std::isfinite(exposure.environment) || exposure.environment >= 0.0f) {
            return "not_cold";
        }
        using Engine::Thermal::Stage;
        switch (exposure.stage) {
        case Stage::ComFrio:
        case Stage::Congelando:
        case Stage::Hipotermia:
            return nullptr;
        default:
            return "stage";
        }
    }

    SkillGrant GrantCold(SkillLocks& locks, const ColdExposure& exposure, float now_hours, const MapperParams& params)
    {
        SkillGrant grant;
        if (const char* why = ColdRefusal(exposure)) {
            grant.refused = why;
            return grant;
        }
        const float seconds = NonNegative(exposure.real_seconds);
        const float rate = NonNegative(params.pericia_xp_frio_minuto);
        if (seconds <= 0.0f || rate <= 0.0f) {
            grant.refused = "zero";
            return grant;
        }
        const int day = GameDayOf(now_hours);
        if (day < 0) {
            grant.refused = "clock";
            return grant;
        }
        if (day != locks.cold_day) {
            locks.cold_day = day;
            locks.cold_today = 0.0f;
        }
        const float cap = NonNegative(params.pericia_xp_frio_teto_dia);
        const float room = cap - NonNegative(locks.cold_today);
        if (room <= 0.0f) {
            grant.refused = "day_cap";
            return grant;
        }
        const float xp = (std::min)(room, rate * seconds / 60.0f);
        locks.cold_today = NonNegative(locks.cold_today) + xp;
        grant.xp = xp;
        return grant;
    }
}
