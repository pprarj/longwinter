// test_fase17.cpp
// Longwinter - Fase 17: the skills rise by playing (D294-D299).
//
// Each source of experience and its lock (D294, D295), the level curve and
// the perk points with their cap (D296), the globals as a save holds them,
// the calibration against the Frostfall and Campfire references, and the
// .ini keys. The six perks themselves are in test_mapper_perks.cpp (D153).

#include "TestFramework.h"

#include "Mapper/Ini.h"
#include "Mapper/MapperParams.h"
#include "Mapper/SettingsCatalog.h"
#include "Mapper/Skill.h"

#include <cmath>
#include <limits>
#include <string>

namespace
{
    namespace E = Longwinter::Engine::Thermal;
    namespace M = Longwinter::Mapper;

    M::ColdExposure ColdOutside(float seconds)
    {
        M::ColdExposure c;
        c.environment = -40.0f;
        c.stage = E::Stage::ComFrio;
        c.real_seconds = seconds;
        return c;
    }

    // Real minutes of counted cold until the skill reaches `level`, one
    // minute per step, the day cap ignored (every minute on a new day).
    int ColdMinutesTo(int level, const M::MapperParams& m, int& days_at_cap)
    {
        M::SkillLevel s = M::ReadSkill(0.0f, 0.0f, 0.0f, m);
        M::SkillLocks locks;
        int minutes = 0;
        float hours = 0.0f;
        days_at_cap = 1;
        while (s.level < level && minutes < 100000) {
            M::SkillGrant g = M::GrantCold(locks, ColdOutside(60.0f), hours, m);
            if (g.refused) {
                hours += 24.0f;
                ++days_at_cap;
                continue;
            }
            s = M::AdvanceSkill(s, g.xp, 0, m).after;
            ++minutes;
        }
        return minutes;
    }
}

LW_TEST(Fase17_ReadSkill_AFreshSaveStartsAtTheStart)
{
    const M::MapperParams m;
    const M::SkillLevel fresh = M::ReadSkill(0.0f, 0.0f, 0.0f, m);
    LW_CHECK_EQ(fresh.level, 15);
    LW_CHECK_NEAR(fresh.ratio, 0.0, 1e-6);
    LW_CHECK_EQ(fresh.points, 0);

    const float nan = std::numeric_limits<float>::quiet_NaN();
    const M::SkillLevel broken = M::ReadSkill(nan, nan, -3.0f, m);
    LW_CHECK_EQ(broken.level, 15);
    LW_CHECK_NEAR(broken.ratio, 0.0, 1e-6);
    LW_CHECK_EQ(broken.points, 0);

    const M::SkillLevel over = M::ReadSkill(250.0f, 0.5f, 2.0f, m);
    LW_CHECK_EQ(over.level, 100);
    LW_CHECK_NEAR(over.ratio, 0.0, 1e-6); // at the top there is no next level
    LW_CHECK_EQ(over.points, 2);

    const M::SkillLevel mid = M::ReadSkill(42.0f, 0.25f, 1.0f, m);
    LW_CHECK_EQ(mid.level, 42);
    LW_CHECK_NEAR(mid.ratio, 0.25, 1e-6);
    LW_CHECK_NEAR(M::ReadSkill(42.0f, 1.5f, 0.0f, m).ratio, 0.0, 1e-6);
}

LW_TEST(Fase17_PerkRequirementRespectsTheConfiguredSkillCap)
{
    M::MapperParams params;
    constexpr std::array expected{ 15, 20, 25, 30, 35, 40, 45, 60, 65 };
    LW_CHECK_EQ(M::kStandardPerkRequirements.size(), expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        LW_CHECK_EQ(M::kStandardPerkRequirements[i].level, expected[i]);
        LW_CHECK_EQ(M::PerkRequiredLevel(expected[i], params), expected[i]);
    }
    params.pericia_nivel_maximo = 40;
    LW_CHECK_EQ(M::PerkRequiredLevel(25, params), 25);
    LW_CHECK_EQ(M::PerkRequiredLevel(45, params), 40);
    LW_CHECK_EQ(M::PerkRequiredLevel(65, params), 40);
    params.pericia_nivel_inicial = 45;
    LW_CHECK_EQ(M::PerkRequiredLevel(65, params), 46);
}

LW_TEST(Fase17_Advance_APointAtEachTwentyFive)
{
    const M::MapperParams m;
    M::SkillLevel s = M::ReadSkill(0.0f, 0.0f, 0.0f, m);
    const M::SkillAdvance a = M::AdvanceSkill(s, 10.0f, 0, m);
    LW_CHECK_EQ(a.after.level, 25);
    LW_CHECK_EQ(a.levels, 10);
    LW_CHECK_EQ(a.points_granted, 1);
    LW_CHECK_EQ(a.after.points, 1);
    LW_CHECK(!a.at_max);

    // 24.5 -> 25.0 crosses one threshold; the ratio carries.
    M::SkillLevel half = M::ReadSkill(24.0f, 0.5f, 0.0f, m);
    const M::SkillAdvance b = M::AdvanceSkill(half, 0.5f, 0, m);
    LW_CHECK_EQ(b.after.level, 25);
    LW_CHECK_NEAR(b.after.ratio, 0.0, 1e-4);
    LW_CHECK_EQ(b.points_granted, 1);

    const M::SkillAdvance c = M::AdvanceSkill(M::ReadSkill(30.0f, 0.0f, 0.0f, m), 0.25f, 0, m);
    LW_CHECK_EQ(c.after.level, 30);
    LW_CHECK_NEAR(c.after.ratio, 0.25, 1e-4);
    LW_CHECK_EQ(c.levels, 0);
}

LW_TEST(Fase17_Advance_NeverMorePointsThanPerksLeft)
{
    const M::MapperParams m;
    // All five perks bought: the threshold is crossed and held.
    const M::SkillAdvance owned = M::AdvanceSkill(M::ReadSkill(74.0f, 0.0f, 0.0f, m), 1.0f, 5, m);
    LW_CHECK_EQ(owned.after.level, 75);
    LW_CHECK_EQ(owned.points_granted, 0);
    LW_CHECK_EQ(owned.points_held, 1);
    // Two unspent and three bought: the tree is full.
    const M::SkillAdvance full = M::AdvanceSkill(M::ReadSkill(74.0f, 0.0f, 2.0f, m), 1.0f, 3, m);
    LW_CHECK_EQ(full.points_granted, 0);
    LW_CHECK_EQ(full.after.points, 2);
    // One bought, none unspent: the next threshold pays.
    const M::SkillAdvance room = M::AdvanceSkill(M::ReadSkill(49.0f, 0.0f, 0.0f, m), 1.0f, 1, m);
    LW_CHECK_EQ(room.points_granted, 1);
    // 15 -> 100 in one go: the standard schedule pays four points.
    const M::SkillAdvance all = M::AdvanceSkill(M::ReadSkill(0.0f, 0.0f, 0.0f, m), 500.0f, 0, m);
    LW_CHECK_EQ(all.after.level, 100);
    LW_CHECK_EQ(all.points_granted, 4);
    LW_CHECK_EQ(all.points_held, 0);
    LW_CHECK(all.at_max);
}

LW_TEST(Perks_Level100RecoversOnceFromTheStockSchedule)
{
    M::MapperParams m;
    for (int owned = 0; owned <= 3; ++owned) {
        auto old = M::ReadSkill(100, 0, static_cast<float>(3 - owned), m);
        LW_CHECK(M::RecoverLevel100Point(old, owned, m));
        LW_CHECK_EQ(old.points + owned, 4);
        LW_CHECK(!M::RecoverLevel100Point(old, owned, m));
        if (old.points > 0) {
            --old.points;
            LW_CHECK(!M::RecoverLevel100Point(old, owned + 1, m));
        }
    }
    auto middle = M::ReadSkill(75, 0.25f, 3, m);
    LW_CHECK(!M::RecoverLevel100Point(middle, 0, m));
    LW_CHECK_EQ(middle.points, 3);
    LW_CHECK_EQ(middle.ratio, 0.25f);
    auto low = M::ReadSkill(100, 0, 2, m);
    LW_CHECK(!M::RecoverLevel100Point(low, 0, m));
    m.pericia_niveis_por_ponto = 20;
    auto other = M::ReadSkill(100, 0, 3, m);
    LW_CHECK(!M::RecoverLevel100Point(other, 0, m));
    LW_CHECK_EQ(M::AdvanceSkill(M::ReadSkill(0, 0, 0, m), 100.0f, 0, m).points_granted, 5);
}

LW_TEST(Perks_BalanceSettingsReachTheModelAndSharedMenuCatalog)
{
    const auto ini = M::Ini::Parse("[CSF]\nfPerkRainwise=0.1\nfPerkTrailCook=0.3\nfPerkDryGear=0.4\nfPerkSeasonedRest=0.05\n");
    M::MapperParams mapper;
    E::ThermalParams thermal;
    Longwinter::Apply::ConsequenceParams consequences;
    M::DebugFlags debug;
    Longwinter::Apply::VisualParams visual;
    const auto parsed = M::ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(parsed.rejected, 0);
    LW_CHECK_EQ(mapper.perk_rainwise, 0.1f);
    LW_CHECK_EQ(mapper.perk_trail_cook, 0.3f);
    LW_CHECK_EQ(mapper.perk_dry_gear, 0.4f);
    LW_CHECK_EQ(mapper.perk_seasoned_rest, 0.05f);
    for (const auto* key : {"fPerkRainwise", "fPerkTrailCook", "fPerkDryGear", "fPerkSeasonedRest"}) {
        LW_CHECK(M::FindSetting("CSF", key) != nullptr);
    }
}

LW_TEST(Fase17_Advance_TheTopKeepsTheExperienceOut)
{
    const M::MapperParams m;
    const M::SkillAdvance top = M::AdvanceSkill(M::ReadSkill(100.0f, 0.0f, 0.0f, m), 50.0f, 0, m);
    LW_CHECK(top.at_max);
    LW_CHECK_EQ(top.levels, 0);
    LW_CHECK_EQ(top.after.level, 100);
    LW_CHECK_NEAR(top.after.ratio, 0.0, 1e-6);
    // Negative or not finite experience does nothing.
    const M::SkillAdvance neg = M::AdvanceSkill(M::ReadSkill(40.0f, 0.3f, 0.0f, m), -5.0f, 0, m);
    LW_CHECK_EQ(neg.after.level, 40);
    LW_CHECK_NEAR(neg.after.ratio, 0.3, 1e-4);
    const M::SkillAdvance nan = M::AdvanceSkill(M::ReadSkill(40.0f, 0.3f, 0.0f, m), std::numeric_limits<float>::infinity(), 0, m);
    LW_CHECK_NEAR(nan.xp, 0.0, 1e-6);
}

LW_TEST(Fase17_Curve_TheStepGrowsTheCost)
{
    M::MapperParams m;
    LW_CHECK_NEAR(M::XpToNextLevel(15, m), 1.0, 1e-6);
    LW_CHECK_NEAR(M::XpToNextLevel(90, m), 1.0, 1e-6);
    m.pericia_xp_passo = 0.1f;
    LW_CHECK_NEAR(M::XpToNextLevel(15, m), 1.0, 1e-6);
    LW_CHECK_NEAR(M::XpToNextLevel(25, m), 2.0, 1e-5);
    m.pericia_xp_por_nivel = -4.0f;
    m.pericia_xp_passo = 0.0f;
    LW_CHECK_NEAR(M::XpToNextLevel(30, m), 0.01, 1e-6); // never zero: the loop always ends
}

LW_TEST(Fase17_Mount_LockedForTwelveGameHours)
{
    const M::MapperParams m;
    M::SkillLocks locks;
    const M::SkillGrant first = M::GrantMount(locks, 100.0f, m);
    LW_CHECK(first.refused == nullptr);
    LW_CHECK_NEAR(first.xp, 3.0, 1e-6);
    // Strike and pitch again at once: the loop does not pay.
    const M::SkillGrant again = M::GrantMount(locks, 100.2f, m);
    LW_CHECK(again.refused != nullptr);
    LW_CHECK_EQ(std::string(again.refused), std::string("lock"));
    LW_CHECK_NEAR(again.xp, 0.0, 1e-6);
    LW_CHECK(M::GrantMount(locks, 111.9f, m).refused != nullptr);
    const M::SkillGrant later = M::GrantMount(locks, 112.0f, m);
    LW_CHECK(later.refused == nullptr);
    // A clock that went back (console) pays and restarts the lock.
    LW_CHECK(M::GrantMount(locks, 50.0f, m).refused == nullptr);
    LW_CHECK(M::GrantMount(locks, 51.0f, m).refused != nullptr);
}

LW_TEST(Fase17_Fire_LockedForSixGameHours)
{
    const M::MapperParams m;
    M::SkillLocks locks;
    LW_CHECK(M::GrantFire(locks, 10.0f, m).refused == nullptr);
    LW_CHECK_EQ(std::string(M::GrantFire(locks, 15.9f, m).refused), std::string("lock"));
    const M::SkillGrant later = M::GrantFire(locks, 16.0f, m);
    LW_CHECK(later.refused == nullptr);
    LW_CHECK_NEAR(later.xp, 3.0, 1e-6);
    // The fire lock is its own: a mount right after still pays.
    LW_CHECK(M::GrantMount(locks, 16.1f, m).refused == nullptr);
    M::MapperParams off;
    off.pericia_xp_fogueira = 0.0f;
    M::SkillLocks fresh;
    LW_CHECK_EQ(std::string(M::GrantFire(fresh, 10.0f, off).refused), std::string("zero"));
}

LW_TEST(Fase17_Sleep_OncePerGameDayInOurTent)
{
    const M::MapperParams m;
    M::SkillLocks locks;
    LW_CHECK_EQ(std::string(M::GrantSleep(locks, 30.0f, false, m).refused), std::string("no_tent"));
    const M::SkillGrant night = M::GrantSleep(locks, 30.0f, true, m); // day 1
    LW_CHECK(night.refused == nullptr);
    LW_CHECK_NEAR(night.xp, 3.0, 1e-6);
    LW_CHECK_EQ(std::string(M::GrantSleep(locks, 40.0f, true, m).refused), std::string("same_day"));
    LW_CHECK(M::GrantSleep(locks, 49.0f, true, m).refused == nullptr); // day 2
    LW_CHECK_EQ(locks.sleep_day, 2);
}

LW_TEST(Fase17_Cold_OnlyOutsideInTheColdWithoutFire)
{
    const M::MapperParams m;
    M::SkillLocks locks;
    M::ColdExposure c = ColdOutside(60.0f);
    LW_CHECK(M::ColdRefusal(c) == nullptr);

    M::ColdExposure in = c;
    in.interior = true;
    LW_CHECK_EQ(std::string(M::ColdRefusal(in)), std::string("interior"));
    M::ColdExposure tent = c;
    tent.sheltered = true;
    LW_CHECK_EQ(std::string(M::ColdRefusal(tent)), std::string("sheltered"));
    M::ColdExposure fire = c;
    fire.near_heat = true;
    LW_CHECK_EQ(std::string(M::ColdRefusal(fire)), std::string("near_heat"));
    M::ColdExposure warm = c;
    warm.environment = 5.0f;
    LW_CHECK_EQ(std::string(M::ColdRefusal(warm)), std::string("not_cold"));
    M::ColdExposure cool = c;
    cool.stage = E::Stage::Fresco;
    LW_CHECK_EQ(std::string(M::ColdRefusal(cool)), std::string("stage"));
    M::ColdExposure dead = c;
    dead.stage = E::Stage::Morte;
    LW_CHECK_EQ(std::string(M::ColdRefusal(dead)), std::string("stage"));
    M::ColdExposure deep = c;
    deep.stage = E::Stage::Hipotermia;
    LW_CHECK(M::ColdRefusal(deep) == nullptr);

    const M::SkillGrant minute = M::GrantCold(locks, c, 5.0f, m);
    LW_CHECK(minute.refused == nullptr);
    LW_CHECK_NEAR(minute.xp, 0.5, 1e-5); // fXpFrioPorMinuto per real minute
    const M::SkillGrant tick = M::GrantCold(locks, ColdOutside(3.0f), 5.0f, m);
    LW_CHECK_NEAR(tick.xp, 0.025, 1e-5);
    LW_CHECK(M::GrantCold(locks, in, 5.0f, m).refused != nullptr);
}

LW_TEST(Fase17_Cold_TheDayCapHoldsUntilTheNextDay)
{
    const M::MapperParams m;
    M::SkillLocks locks;
    float paid = 0.0f;
    for (int i = 0; i < 30; ++i) { // thirty real minutes in one game day
        paid += M::GrantCold(locks, ColdOutside(60.0f), 20.0f, m).xp;
    }
    LW_CHECK_NEAR(paid, 10.0, 1e-3); // fXpFrioTetoDia
    LW_CHECK_EQ(std::string(M::GrantCold(locks, ColdOutside(60.0f), 23.9f, m).refused), std::string("day_cap"));
    const M::SkillGrant next = M::GrantCold(locks, ColdOutside(60.0f), 24.1f, m);
    LW_CHECK(next.refused == nullptr);
    LW_CHECK_NEAR(next.xp, 0.5, 1e-5);
    LW_CHECK_EQ(locks.cold_day, 1);
}

// D296: the calibration. Survival against the Frostfall (point i asks 150*i
// exposure updates: the second and third cost more), Camping against the
// Campfire (3, 5, 7 actions: 3, 8, 15 in all).
LW_TEST(Fase17_Calibration_PointsOverANormalGame)
{
    const M::MapperParams m;
    int days = 0;
    LW_CHECK_EQ(ColdMinutesTo(25, m, days), 20);
    LW_CHECK_EQ(ColdMinutesTo(50, m, days), 70);
    const int third = ColdMinutesTo(75, m, days);
    LW_CHECK_EQ(third, 120);
    LW_CHECK_EQ(days, 6); // at most 20 counted minutes per game day

    // Camping: one action is 3 xp; 4, 12 and 20 actions for the three points.
    const float action = m.pericia_xp_montar;
    LW_CHECK_NEAR(action, m.pericia_xp_fogueira, 1e-6);
    LW_CHECK_NEAR(action, m.pericia_xp_dormir, 1e-6);
    M::SkillLevel s = M::ReadSkill(0.0f, 0.0f, 0.0f, m);
    int actions = 0;
    int at[3] = { 0, 0, 0 };
    int points = 0;
    while (points < 3 && actions < 100) {
        const M::SkillAdvance a = M::AdvanceSkill(s, action, 0, m);
        s = a.after;
        ++actions;
        for (int k = 0; k < a.points_granted; ++k) {
            at[points++] = actions;
        }
    }
    LW_CHECK_EQ(at[0], 4);
    LW_CHECK_EQ(at[1], 12);
    LW_CHECK_EQ(at[2], 20);
}

LW_TEST(Fase17_Ini_Keys)
{
    const auto ini = M::Ini::Parse(
        "[CSF]\nbLigado = 0\nbAvisoNivel = 0\niNivelInicial = 10\niNivelMaximo = 90\niNiveisPorPonto = 20\n"
        "fXpPorNivel = 2\nfXpPorNivelPasso = 0.05\nfXpFrioPorMinuto = 1.5\nfXpFrioTetoDia = 30\n"
        "fXpMontar = 4\nfTravaMontarHoras = 24\nfXpFogueira = 2\nfTravaFogueiraHoras = 3\nfXpDormir = 5\n");
    M::MapperParams mapper;
    Longwinter::Engine::Thermal::ThermalParams thermal;
    Longwinter::Apply::ConsequenceParams consequences;
    M::DebugFlags debug;
    Longwinter::Apply::VisualParams visual;
    const auto result = M::ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(result.rejected, 0);
    LW_CHECK(!mapper.csf_ligado);
    LW_CHECK(!mapper.pericia_aviso_nivel);
    LW_CHECK_EQ(mapper.pericia_nivel_inicial, 10);
    LW_CHECK_EQ(mapper.pericia_nivel_maximo, 90);
    LW_CHECK_EQ(mapper.pericia_niveis_por_ponto, 20);
    LW_CHECK_NEAR(mapper.pericia_xp_por_nivel, 2.0, 1e-6);
    LW_CHECK_NEAR(mapper.pericia_xp_passo, 0.05, 1e-6);
    LW_CHECK_NEAR(mapper.pericia_xp_frio_minuto, 1.5, 1e-6);
    LW_CHECK_NEAR(mapper.pericia_xp_frio_teto_dia, 30.0, 1e-6);
    LW_CHECK_NEAR(mapper.pericia_xp_montar, 4.0, 1e-6);
    LW_CHECK_NEAR(mapper.pericia_trava_montar_horas, 24.0, 1e-6);
    LW_CHECK_NEAR(mapper.pericia_xp_fogueira, 2.0, 1e-6);
    LW_CHECK_NEAR(mapper.pericia_trava_fogueira_horas, 3.0, 1e-6);
    LW_CHECK_NEAR(mapper.pericia_xp_dormir, 5.0, 1e-6);

    const auto bad = M::Ini::Parse("[CSF]\niNiveisPorPonto = 0\n");
    M::MapperParams kept;
    const auto refused = M::ApplyIni(bad, kept, thermal, consequences, debug, visual);
    LW_CHECK_EQ(refused.rejected, 1);
    LW_CHECK_EQ(kept.pericia_niveis_por_ponto, 25);
}

LW_TEST(Fase17_Defaults_TheModuleIsOn)
{
    const M::MapperParams m;
    LW_CHECK(m.csf_ligado); // D298: the FOMOD option decides, the log says why not
    LW_CHECK(m.pericia_aviso_nivel);
    LW_CHECK_EQ(m.pericia_nivel_inicial, 15);
    LW_CHECK_EQ(m.pericia_nivel_maximo, 100);
    LW_CHECK_EQ(m.pericia_niveis_por_ponto, 25);
    LW_CHECK_EQ(std::string(M::ToString(M::TreeOf(M::SkillSource::Cold))), std::string("Survival"));
    LW_CHECK_EQ(std::string(M::ToString(M::TreeOf(M::SkillSource::Sleep))), std::string("Camping"));
    LW_CHECK_EQ(std::string(M::ToString(M::SkillSource::Fire)), std::string("fire"));
}
