#pragma once

// Npcs.h
// Longwinter - Runtime
//
// The cold for every actor other than the player, run from the player's
// tick: once every ~3 s the tick walks the engine's high-process list, and
// each person in it goes through the same harvest, mapper and core as the
// player, with its own table of consequences.
//
// Nothing hooks the NPC's own update: the cost stays tied to the tick's
// cadence, high process comes with the list, and no second vtable is
// touched. The price is that the NPC's time step is the player's tick.

#include "Mapper/CellClimate.h"

#include <cstdint>

namespace RE { class Actor; }

namespace Longwinter::Runtime::Npcs
{
    // One pass, after the player's own tick, inside the same cell window.
    void Update(float delta_seconds, std::uint64_t tick, Mapper::CellTemperatureState& cells);
    void UpdateFalls(float frame_delta);
    bool IsColdDown(const RE::Actor* actor);

    // A load or a new game: the actors carry whatever the save kept, and
    // this module remembers none of it.
    void Reset();
}
