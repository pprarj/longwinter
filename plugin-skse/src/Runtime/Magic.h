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
//  - the instant ones are seen in the spell cast event. Relief and the cold
//    drink are queued and applied by the tick to the carried state, the way
//    the frostbite cure is (D098); a shelter spell hands over to
//    Camp::ConjureShelter (D099).

#include "Mapper/MagicCatalog.h"

#include <vector>

namespace Longwinter::Runtime::Magic
{
    // kDataLoaded: resolve every effect and spell of the catalog in
    // Longwinter_Core.esp, and register the spell cast sink.
    void Initialize();

    // kPostLoadGame / kNewGame: drop relief queued before the load.
    void Reset();

    // The lasting lines active on the actor: the highest tier of each line.
    // Dispelled and inactive effects do not count.
    Mapper::ActiveMagic ReadActive(RE::Actor* actor);

    // The instant relief the player cast since the last tick, in cast order.
    // Consumes it.
    std::vector<const Mapper::MagicCatalogEntry*> TakeRelief();
}
