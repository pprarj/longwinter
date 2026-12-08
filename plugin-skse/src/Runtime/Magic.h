#pragma once

// Magic.h
// Longwinter - Runtime (Fase 5, Etapa B)
//
// The spells, on the engine side. Every effect of ours is a MARKER - Script
// archetype, no value modifier (G6, MF-BUG-002) - and this module is what
// turns the marker into something:
//
//  - the lasting lines (skin, wind) are read off the actor's active effects
//    every tick, and fill Harvest::magic; Mapper::ComputeMagicHeat does the
//    rest (D097);
//  - the instant ones are seen when their effect reaches the player
//    (TESMagicEffectApplyEvent - not the spell cast event, which a scripted
//    cast was measured not to raise, D107; a log-only cast sink stays beside
//    it as the witness). Relief and the cold drink are queued and
//    applied by the tick to the carried state, the way the frostbite cure is
//    (D098); a shelter spell hands over to Camp::ConjureShelter (D099).

#include "Mapper/MagicCatalog.h"

#include <vector>

namespace Longwinter::Runtime::Magic
{
    void ReconcileShelterEffects(const char* source);
    // kDataLoaded: resolve every effect and spell of the catalog in
    // Longwinter_Core.esp, and register the effect apply and spell cast sinks.
    void Initialize();

    // kPostLoadGame / kNewGame: drop relief queued before the load.
    void Reset();

    // The lasting lines active on the actor: the highest tier of each line.
    // Dispelled and inactive effects do not count.
    Mapper::ActiveMagic ReadActive(RE::Actor* actor, Mapper::RecastXp& native_recast);

    // The instant relief the player cast since the last tick, in cast order.
    // Consumes it.
    std::vector<const Mapper::MagicCatalogEntry*> TakeRelief();

    // D288 (Fase 16): the fire hits the player took since the last call
    // (effects with the vanilla MagicDamageFire keyword), counted by the
    // effect sink and spent by the tick.
    int TakeFireHits();

    // D292 (Fase 16): writes what the magic menu shows (MAG, TIME) on the
    // effect of each spell of ours, from the .ini; logs only what changed.
    void SyncShown(const Mapper::MapperParams& params);

    // D314: the Soothe effects give Illusion experience (`on`) or not - the
    // skill usage multiplier of their effects, back to the plugin's value when
    // on. Logs only a change.
    void SetSootheXp(bool on);

    // Conserto rodada 10 C (D346): the lasting lines' multiplier, per line,
    // from what is active on the player. Reset gives every line back.
    void SetRecastXp(const Mapper::RecastXp& xp, const char* source);
}
