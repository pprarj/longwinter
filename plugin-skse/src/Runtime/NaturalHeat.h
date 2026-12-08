#pragma once

#include "Mapper/NaturalHeat.h"

namespace Longwinter::Runtime
{
    void ReadNaturalHeatCatalog(RE::TESDataHandler& handler, Mapper::NaturalHeatCatalog& catalog);
    bool SampleLavaWater(RE::Actor* actor, const Mapper::NaturalHeatCatalog& catalog,
        float radius, std::optional<Mapper::LavaSource>& nearest);
}
