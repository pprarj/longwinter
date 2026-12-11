#include "Runtime/Skill.h"

#include "Mapper/CampPluginIds.inc"
#include "Runtime/Config.h"
#include "Runtime/Intro.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace Longwinter::Runtime::Skill
{
    namespace
    {
        constexpr std::size_t kTrees = 2;

        struct TreeForms
        {
            RE::TESGlobal* level = nullptr;
            RE::TESGlobal* ratio = nullptr;
            RE::TESGlobal* points = nullptr;
            RE::TESGlobal* legendary = nullptr;
            RE::TESGlobal* levelup = nullptr;
            std::array<RE::BGSPerk*, Mapper::kPerksPerTree> perks{};
            RE::SpellItem* power = nullptr;
            const char* skill_id = "";
        };

        struct State
        {
            std::array<TreeForms, kTrees> trees;
            std::array<RE::TESGlobal*, Mapper::kStandardPerkRequirements.size()> requirements{};
            RE::TESGlobal* lock_mount = nullptr;
            RE::TESGlobal* lock_fire = nullptr;
            RE::TESGlobal* lock_sleep_day = nullptr;
            RE::TESGlobal* cold_day = nullptr;
            RE::TESGlobal* cold_today = nullptr;
            bool resolved = false;         // every form above found
            bool framework = false;        // CustomSkills.dll loaded
            const char* missing = nullptr; // why the module cannot run, from Initialize
            const char* told = nullptr;    // the off reason last logged
            bool told_once = false;
            bool checked = false;          // start level and powers checked since the load
            bool powers_given = false;
            int cold_logged_minute = -1;
        };

        State& S()
        {
            static State state;
            return state;
        }

        TreeForms& Tree(Mapper::SkillTree tree) { return S().trees[static_cast<std::size_t>(tree)]; }

        float Read(const RE::TESGlobal* g, float fallback) { return g ? g->value : fallback; }

        void Write(RE::TESGlobal* g, float v)
        {
            if (g && std::isfinite(v)) {
                g->value = v;
            }
        }

        // Why the skills do not run right now, or nullptr.
        const char* OffReason()
        {
            const auto& s = S();
            if (!Config::Get().Mapper().csf_ligado) {
                return "ini_off";
            }
            if (s.missing) {
                return s.missing;
            }
            if (!s.framework) {
                return "no_framework_dll";
            }
            return nullptr;
        }

        bool Ready()
        {
            auto& s = S();
            const char* why = OffReason();
            if (!s.told_once || why != s.told) {
                s.told_once = true;
                s.told = why;
                if (why) {
                    spdlog::info("SKILL off reason={} - the rest of Longwinter runs; the Survival and Camping skills do not rise.", why);
                } else {
                    spdlog::info("SKILL on framework=1 plugin={}", LW_CSF_PLUGIN_NAME);
                }
            }
            return why == nullptr;
        }

        int OwnedPerks(const TreeForms& t)
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            int owned = 0;
            for (auto* perk : t.perks) {
                owned += (player && perk && player->HasPerk(perk)) ? 1 : 0;
            }
            return owned;
        }

        Mapper::SkillLevel Level(const TreeForms& t)
        {
            return Mapper::ReadSkill(Read(t.level, 0.0f), Read(t.ratio, 0.0f), Read(t.points, 0.0f), Config::Get().Mapper());
        }

        void RefreshRequirements()
        {
            constexpr auto& requirements = Mapper::kStandardPerkRequirements;
            const auto& params = Config::Get().Mapper();
            for (std::size_t i = 0; i < requirements.size(); ++i) {
                Write(S().requirements[i], static_cast<float>(Mapper::PerkRequiredLevel(requirements[i].level, params)));
            }
        }

        // Pays `grant` into the tree of `source`. The SKILL line goes to the
        // log when `log` is set or a level was gained.
        void Pay(Mapper::SkillSource source, const Mapper::SkillGrant& grant, float hours_now, bool log = true)
        {
            const Mapper::SkillTree tree = Mapper::TreeOf(source);
            if (grant.refused) {
                if (log) {
                    spdlog::info("SKILL source={} tree={} xp=0 refused={} at_hours={:.3f}", Mapper::ToString(source),
                        Mapper::ToString(tree), grant.refused, hours_now);
                }
                return;
            }
            auto& t = Tree(tree);
            const auto& params = Config::Get().Mapper();
            const int owned = OwnedPerks(t);
            const Mapper::SkillAdvance a = Mapper::AdvanceSkill(Level(t), grant.xp, owned, params);
            Write(t.level, static_cast<float>(a.after.level));
            Write(t.ratio, a.after.ratio);
            Write(t.points, static_cast<float>(a.after.points));
            if (a.levels > 0 && params.pericia_aviso_nivel) {
                Write(t.levelup, static_cast<float>(a.after.level));
            }
            if (a.after.points > a.before.points) {
                Intro::Note(Apply::IntroEvent::SkillPoint, "skill"); // Fase 18
            }
            if (!log && a.levels == 0) {
                return;
            }
            spdlog::info("SKILL source={} tree={} xp={:.3f} level={}->{} ratio={:.3f} points={}->{} granted={} held={} owned={} at_max={:d} at_hours={:.3f}",
                Mapper::ToString(source), Mapper::ToString(tree), a.xp, a.before.level, a.after.level, a.after.ratio,
                a.before.points, a.after.points, a.points_granted, a.points_held, owned, a.at_max, hours_now);
        }

        Mapper::SkillLocks ReadLocks()
        {
            const auto& s = S();
            Mapper::SkillLocks locks;
            locks.mount_hours = Read(s.lock_mount, locks.mount_hours);
            locks.fire_hours = Read(s.lock_fire, locks.fire_hours);
            locks.sleep_day = static_cast<int>(std::floor(Read(s.lock_sleep_day, -1.0f)));
            locks.cold_day = static_cast<int>(std::floor(Read(s.cold_day, -1.0f)));
            locks.cold_today = Read(s.cold_today, 0.0f);
            return locks;
        }

        void WriteLocks(const Mapper::SkillLocks& locks)
        {
            auto& s = S();
            Write(s.lock_mount, locks.mount_hours);
            Write(s.lock_fire, locks.fire_hours);
            Write(s.lock_sleep_day, static_cast<float>(locks.sleep_day));
            Write(s.cold_day, static_cast<float>(locks.cold_day));
            Write(s.cold_today, locks.cold_today);
        }

        // CustomSkills.OpenCustomSkillMenu(string asSkillId) global native,
        // from the framework's CustomSkills.psc; the id is the JSON's name.
        void OpenMenu(Mapper::SkillTree tree)
        {
            RefreshRequirements();
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            const char* id = Tree(tree).skill_id;
            if (!vm) {
                spdlog::warn("SKILL menu tree={} skipped: no VM.", Mapper::ToString(tree));
                return;
            }
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
            auto* args = RE::MakeFunctionArguments(RE::BSFixedString(id));
            const bool queued = vm->DispatchStaticCall("CustomSkills", "OpenCustomSkillMenu", args, callback);
            spdlog::info("SKILL menu tree={} id={} queued={:d}", Mapper::ToString(tree), id, queued);
        }

        class CastSink final : public RE::BSTEventSink<RE::TESSpellCastEvent>
        {
        public:
            static CastSink* GetSingleton()
            {
                static CastSink sink;
                return &sink;
            }

            RE::BSEventNotifyControl ProcessEvent(const RE::TESSpellCastEvent* a_event,
                RE::BSTEventSource<RE::TESSpellCastEvent>*) override
            {
                if (!a_event || !a_event->object || a_event->object.get() != RE::PlayerCharacter::GetSingleton()) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                for (std::size_t i = 0; i < kTrees; ++i) {
                    const auto* power = S().trees[i].power;
                    if (power && a_event->spell == power->GetFormID()) {
                        const auto tree = static_cast<Mapper::SkillTree>(i);
                        if (const auto* tasks = SKSE::GetTaskInterface()) {
                            tasks->AddTask([tree]() { OpenMenu(tree); });
                        }
                    }
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        // The powers follow the switch; a fresh save lifts the level globals
        // (0 in the plugin) to the starting level so the menu shows it.
        void Check(bool ready)
        {
            auto& s = S();
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!player) {
                return;
            }
            for (auto& t : s.trees) {
                if (!t.power) {
                    continue;
                }
                const bool had = player->HasSpell(t.power);
                if (ready && !had) {
                    player->AddSpell(t.power);
                } else if (!ready && had) {
                    player->RemoveSpell(t.power);
                }
            }
            if (ready != s.powers_given || !s.checked) {
                spdlog::info("SKILL powers {} survival={:08X} camping={:08X}", ready ? "given" : "taken",
                    s.trees[0].power ? s.trees[0].power->GetFormID() : 0u, s.trees[1].power ? s.trees[1].power->GetFormID() : 0u);
            }
            s.powers_given = ready;
            s.checked = true;
            if (!ready) {
                return;
            }
            RefreshRequirements();
            for (std::size_t i = 0; i < kTrees; ++i) {
                auto& t = s.trees[i];
                Mapper::SkillLevel now = Level(t);
                if (Read(t.level, 0.0f) != static_cast<float>(now.level)) {
                    spdlog::info("SKILL start tree={} level={}->{}", Mapper::ToString(static_cast<Mapper::SkillTree>(i)),
                        Read(t.level, 0.0f), now.level);
                    Write(t.level, static_cast<float>(now.level));
                    Write(t.ratio, now.ratio);
                }
                const int owned = OwnedPerks(t);
                if (Mapper::RecoverLevel100Point(now, owned, Config::Get().Mapper())) {
                    Write(t.points, static_cast<float>(now.points));
                    spdlog::info("SKILL restored level 100 point tree={} points={} owned={}",
                        Mapper::ToString(static_cast<Mapper::SkillTree>(i)), now.points, owned);
                }
            }
            const Mapper::SkillLevel sv = Level(s.trees[0]);
            const Mapper::SkillLevel cp = Level(s.trees[1]);
            spdlog::info("SKILL state survival={} ratio={:.3f} points={} owned={} camping={} ratio={:.3f} points={} owned={}",
                sv.level, sv.ratio, sv.points, OwnedPerks(s.trees[0]), cp.level, cp.ratio, cp.points, OwnedPerks(s.trees[1]));
        }
    }

    void Initialize()
    {
        auto& s = S();
        s.framework = REX::W32::GetModuleHandleW(L"CustomSkills.dll") != nullptr;
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler || !handler->LookupModByName(LW_CSF_PLUGIN_NAME)) {
            s.missing = "no_plugin";
            spdlog::info("SKILL init plugin={} loaded=0 framework={:d}", LW_CSF_PLUGIN_NAME, s.framework);
            return;
        }
        constexpr const char* kCsf = LW_CSF_PLUGIN_NAME;
        const auto glob = [&](RE::FormID id) { return handler->LookupForm<RE::TESGlobal>(id, kCsf); };
        const auto perk = [&](RE::FormID id) { return handler->LookupForm<RE::BGSPerk>(id, kCsf); };
        for (std::size_t i = 0; i < s.requirements.size(); ++i) {
            s.requirements[i] = glob(Mapper::kStandardPerkRequirements[i].global);
        }
        s.trees[0] = { glob(LW_GLOB_CSF_SURVIVAL_LEVEL), glob(LW_GLOB_CSF_SURVIVAL_PROGRESS), glob(LW_GLOB_CSF_SURVIVAL_PERKPOINTS),
            glob(LW_GLOB_CSF_SURVIVAL_LEGENDARY), glob(LW_GLOB_CSF_SURVIVAL_SHOWLEVELUP),
            { perk(LW_PERK_SURVIVALTENACITY), perk(LW_PERK_SURVIVALSEALING), perk(LW_PERK_SURVIVALWARMSIP),
                perk(LW_PERK_SURVIVALRAINWISE), perk(LW_PERK_SURVIVALTRAILCOOK) },
            handler->LookupForm<RE::SpellItem>(LW_CSF_POWER_SURVIVAL, kCsf), LW_CSF_SKILL_SURVIVAL };
        s.trees[1] = { glob(LW_GLOB_CSF_CAMPING_LEVEL), glob(LW_GLOB_CSF_CAMPING_PROGRESS), glob(LW_GLOB_CSF_CAMPING_PERKPOINTS),
            glob(LW_GLOB_CSF_CAMPING_LEGENDARY), glob(LW_GLOB_CSF_CAMPING_SHOWLEVELUP),
            { perk(LW_PERK_CAMPINGHEARTH), perk(LW_PERK_CAMPINGREST), perk(LW_PERK_CAMPINGCONJURE),
                perk(LW_PERK_CAMPINGDRYGEAR), perk(LW_PERK_CAMPINGSEASONEDREST) },
            handler->LookupForm<RE::SpellItem>(LW_CSF_POWER_CAMPING, kCsf), LW_CSF_SKILL_CAMPING };
        s.lock_mount = glob(LW_GLOB_CSF_LOCK_MOUNT);
        s.lock_fire = glob(LW_GLOB_CSF_LOCK_FIRE);
        s.lock_sleep_day = glob(LW_GLOB_CSF_LOCK_SLEEP_DAY);
        s.cold_day = glob(LW_GLOB_CSF_COLD_DAY);
        s.cold_today = glob(LW_GLOB_CSF_COLD_TODAY);
        int found = 0;
        int total = 0;
        const auto count = [&](const void* p) {
            ++total;
            found += p ? 1 : 0;
        };
        for (const auto& t : s.trees) {
            count(t.level);
            count(t.ratio);
            count(t.points);
            count(t.legendary);
            count(t.levelup);
            count(t.power);
            for (auto* p : t.perks) {
                count(p);
            }
        }
        count(s.lock_mount);
        count(s.lock_fire);
        count(s.lock_sleep_day);
        count(s.cold_day);
        count(s.cold_today);
        s.resolved = found == total;
        if (!s.resolved) {
            s.missing = "stale_plugin";
        }
        spdlog::info("SKILL init plugin={} loaded=1 forms={}/{} framework={:d}", kCsf, found, total, s.framework);
        if (s.resolved) {
            if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
                events->AddEventSink<RE::TESSpellCastEvent>(CastSink::GetSingleton());
            }
        }
    }

    void Reset(const char* reason)
    {
        auto& s = S();
        s.checked = false;
        s.told_once = false;
        s.cold_logged_minute = -1;
        spdlog::info("SKILL reset ({})", reason);
    }

    std::optional<int> AvailablePoints(Mapper::SkillTree tree)
    {
        if (!S().resolved || OffReason()) {
            return std::nullopt;
        }
        return Level(Tree(tree)).points;
    }

    void OnTick(const Mapper::ColdExposure& cold, bool slept, bool in_tent, float hours_now)
    {
        auto& s = S();
        const bool ready = Ready();
        if (!s.checked || ready != s.powers_given) {
            if (s.resolved) {
                Check(ready);
            } else {
                s.checked = true;
                s.powers_given = ready;
            }
        }
        if (!ready || !std::isfinite(hours_now)) {
            return;
        }
        const auto& params = Config::Get().Mapper();
        Mapper::SkillLocks locks = ReadLocks();
        // The cold pays every tick; the line is logged once per counted real
        // minute and on every level, the refusal never (it is most ticks).
        const Mapper::SkillGrant g = Mapper::GrantCold(locks, cold, hours_now, params);
        if (!g.refused) {
            WriteLocks(locks);
            const int minute = static_cast<int>(std::floor(locks.cold_today / (std::max)(0.001f, params.pericia_xp_frio_minuto)));
            const bool log = minute != s.cold_logged_minute;
            s.cold_logged_minute = minute;
            Pay(Mapper::SkillSource::Cold, g, hours_now, log);
            if (log) {
                spdlog::info("SKILL cold today={:.3f} cap={:.1f} day={} stage={} env={:.2f}", locks.cold_today,
                    params.pericia_xp_frio_teto_dia, locks.cold_day, static_cast<int>(cold.stage), cold.environment);
            }
        }
        if (slept) {
            Mapper::SkillLocks sleep_locks = ReadLocks();
            const Mapper::SkillGrant sg = Mapper::GrantSleep(sleep_locks, hours_now, in_tent, params);
            WriteLocks(sleep_locks);
            Pay(Mapper::SkillSource::Sleep, sg, hours_now);
        }
    }

    void OnMount(float hours_now)
    {
        if (!Ready() || !std::isfinite(hours_now)) {
            return;
        }
        Mapper::SkillLocks locks = ReadLocks();
        const Mapper::SkillGrant g = Mapper::GrantMount(locks, hours_now, Config::Get().Mapper());
        WriteLocks(locks);
        Pay(Mapper::SkillSource::Mount, g, hours_now);
    }

    void OnFire(float hours_now)
    {
        if (!Ready() || !std::isfinite(hours_now)) {
            return;
        }
        Mapper::SkillLocks locks = ReadLocks();
        const Mapper::SkillGrant g = Mapper::GrantFire(locks, hours_now, Config::Get().Mapper());
        WriteLocks(locks);
        Pay(Mapper::SkillSource::Fire, g, hours_now);
    }

    bool PowerHeld(Mapper::SkillTree tree)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* power = Tree(tree).power;
        return player && power && player->HasSpell(power);
    }

    void OpenMenuFromWheel(Mapper::SkillTree tree)
    {
        OpenMenu(tree); // D308: what the power does when cast
    }
}
