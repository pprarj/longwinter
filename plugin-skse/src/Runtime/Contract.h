#pragma once

// Contract.h
// Longwinter - Runtime
//
// The public Papyrus contract v1 (Longwinter.psc, D140 P6) served by the DLL:
// GetTemperature, GetStage, IsSheltered and GetCalibrationForActorClass are
// Native Global functions registered here. They read the board the last tick
// published; what each state maps to is the pure Mapper/Contract.
//
// The tick fills a pending board (player first, then every actor the NPC
// pass served) and commits it whole at the end of the tick. Papyrus reads the
// committed one under a lock, so a script never sees half a tick.

#include "Mapper/Contract.h"

#include <cstdint>

namespace Longwinter::Runtime::Contract
{
    // SKSEPluginLoad: hands the registration to SKSE. False only when the
    // Papyrus interface is missing; the getters then stay unbound.
    bool Register();

    // Main thread, inside the tick.
    void BeginTick();
    void Stage(std::uint32_t actor_id, const Mapper::ContractReading& reading);
    void CommitTick();

    // The committed reading of one actor, from any thread (the thermometer).
    Mapper::ContractReading Read(std::uint32_t actor_id);

    // A load or a new game: every actor reads neutral until the first tick.
    void Reset();
}
