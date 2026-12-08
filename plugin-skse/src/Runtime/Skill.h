#pragma once

// Skill.h
// Longwinter - Runtime (Fase 17, D294-D299)
//
// The Survival and Camping skills rise by playing. The pure Mapper/Skill
// decides how much experience an event pays and what it does to the level;
// this side reads and writes the Custom Skills Framework globals in
// Longwinter_CSF.esp (level, ratio, perk points, the anti-repeat locks), and
// gives the two lesser powers that open each skill's menu. Every event logs
// one SKILL line: source, experience, tree, level, or the refusal.
//
// Without the framework DLL or without Longwinter_CSF.esp, or with [CSF]
// bLigado = 0, nothing here touches the game, and the log says why once.

#include "Mapper/Skill.h"

#include <optional>

namespace Longwinter::Runtime::Skill
{
    // kDataLoaded: resolves the plugin forms, detects CustomSkills.dll and
    // registers the TESSpellCastEvent sink of the two menu powers.
    void Initialize();

    // A load or a new game: the start level and the powers are re-checked on
    // the next tick.
    void Reset(const char* reason);

    // Every player tick. `cold` is this tick's exposure; `slept` the end of a
    // sleep applied this tick, `in_tent` whether a tent of ours stands in the
    // camp radius; `hours_now` the game clock (GetHoursPassed).
    void OnTick(const Mapper::ColdExposure& cold, bool slept, bool in_tent, float hours_now);

    // A camp mounted / a campfire of ours lit, at `hours_now`.
    void OnMount(float hours_now);
    void OnFire(float hours_now);

    // Conserto rodada 9 A (D308): the skill menu powers from the camp wheel.
    bool PowerHeld(Mapper::SkillTree tree);
    void OpenMenuFromWheel(Mapper::SkillTree tree);

    // Game thread: publish the same unspent points the skill menu spends.
    std::optional<int> AvailablePoints(Mapper::SkillTree tree);
}
