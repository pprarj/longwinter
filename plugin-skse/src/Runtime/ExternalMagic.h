#pragma once

#include "Mapper/ExternalMagic.h"

#include <unordered_map>

namespace Longwinter::Runtime::Magic
{
    using NativeMagicIndex = std::unordered_map<RE::FormID, const Mapper::MagicCatalogEntry*>;

    void ReadExternalCatalogs(RE::TESDataHandler& handler, const NativeMagicIndex& native_effects,
        const NativeMagicIndex& native_spells, Mapper::ExternalMagicCatalog& catalog);
}
