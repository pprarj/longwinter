#pragma once

// MagicCatalog.h
// Longwinter - Mapper (Fase 5, Etapa B)
//
// The spells of the plugin and the conjured shelters, as the generator wrote
// them (MagicCatalogData.inc, written with Longwinter_Core.esp by
// Dev/Python/lw_plugin.py in the private repository). The runtime resolves
// the local ids against the plugin and reads everything else from here.
//
// The conjured shelters have bases of their own, disjoint from the camp
// catalog (D099). Two readers look at them, and they must stay apart: the
// shelter the tick feels (the tent's grade and material) and the camp comfort
// of the greater one. Breaking camp is NOT one of them - it hands a kit back
// for what the camp catalog recognizes, and a conjured base there would print
// kits. A bench case fails if the two sets ever meet.

#include "Mapper/Camp.h"
#include "Mapper/Magic.h"

#include <cstdint>
#include <span>

namespace Longwinter::Mapper
{
    enum class MagicLine
    {
        Skin,    // Alteration, lasting: warmth against the cold
        Wind,    // Alteration, lasting: the cooling wind
        Soothe,  // Illusion, instant: lifts a cold body, the debt pays
        Drink,   // Alteration, instant: lowers a hot body
        Shelter, // Conjuration, instant: places a conjured shelter
        Ward,    // Alteration, lasting: rain and snow soak more slowly (D286)
        Dry      // Alteration, instant: the water off at once, paid in heat (D287)
    };

    const char* ToString(MagicLine line);

    struct MagicCatalogEntry
    {
        const char* editor_id;      // the spell's
        std::uint32_t effect_local; // MGEF
        std::uint32_t spell_local;  // SPEL
        std::uint32_t tome_local;   // BOOK
        MagicLine line;
        MagicTier tier; // Shelter: Adepto is the lesser, None (Master) the greater
    };

    struct ConjuredShelterEntry
    {
        ConjuredShelter kind;
        std::uint32_t tent_local; // STAT
        std::uint32_t bed_local;  // FURN, 0: no bed
        bool campfire;            // the vanilla campfire goes with it
        ShelterGrade grade;
        ShelterMaterial material;
        // The GLOBs that carry it over a save (0: none): the game hour it was
        // placed at, and the low 24 bits of each created reference.
        std::uint32_t glob_placed_at;
        std::uint32_t glob_tent;
        std::uint32_t glob_bed;
        std::uint32_t glob_fire;
    };

    std::span<const MagicCatalogEntry> MagicCatalog();
    std::span<const ConjuredShelterEntry> ConjuredShelterCatalog();

    const MagicCatalogEntry* FindMagicByEffect(std::uint32_t effect_local);
    const MagicCatalogEntry* FindMagicBySpell(std::uint32_t spell_local);
    const ConjuredShelterEntry* FindConjured(ConjuredShelter kind);

    // Which shelter a Shelter-line spell conjures.
    ConjuredShelter ShelterKindOf(const MagicCatalogEntry& entry);

    // The lasting lines, from the catalog entries of the effects active on the
    // actor. The highest tier of each line counts; instant lines are ignored,
    // and so is a null entry.
    void AddActiveMagic(ActiveMagic& active, const MagicCatalogEntry& entry);
    ActiveMagic ActiveMagicOf(std::span<const MagicCatalogEntry* const> active);

    // D292 (Fase 16): what the magic menu shows in MAG and TIME, written on
    // the effect of the spell from the .ini so the column is the number the
    // model uses. magnitude < 0: none (the column keeps its dash); duration
    // < 0: keep the record value. `timescale` turns the game hours of a
    // shelter into the real seconds an effect counts.
    struct ShownValues
    {
        float magnitude = -1.0f;
        int duration = -1;
    };
    ShownValues ShownValuesOf(const MagicCatalogEntry& entry, const MapperParams& params, float timescale);
}
