// test_mapper_magic_catalog.cpp
// Longwinter - Fase 5, Etapa B: the generated magic catalog, and the wall
// between the conjured shelters and the camp catalog.
//
// The catalog is the generated one (MagicCatalogData.inc), so these cases
// also check what Dev/Python/lw_plugin.py wrote. The wall is D099: breaking
// camp hands a kit back for every piece the camp catalog recognizes, so a
// conjured base recognized there prints kits. Since D101 a second reader -
// the camp comfort - looks at the conjured tents, and it has to do it through
// its own list. The cases below fail if the two sets ever meet.

#include "TestFramework.h"

#include "Mapper/CampPlan.h"
#include "Mapper/MagicCatalog.h"
#include "Mapper/Rest.h"

#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace Longwinter::Mapper;

namespace
{
    constexpr float kUnits = kUnitsPerMeter;

    int Count(MagicLine line, MagicTier tier)
    {
        int n = 0;
        for (const auto& entry : MagicCatalog()) {
            n += (entry.line == line && entry.tier == tier) ? 1 : 0;
        }
        return n;
    }

    const MagicCatalogEntry& Spell(const char* editor_id)
    {
        for (const auto& entry : MagicCatalog()) {
            if (std::string_view(entry.editor_id) == editor_id) {
                return entry;
            }
        }
        throw std::runtime_error(std::string("not in the catalog: ") + editor_id);
    }
}

// Five lines, and each tier once: three of skin, wind and relief, one drink,
// the two shelters. A generator that drops or doubles a row fails here.
LW_TEST(Mapper_MagicCatalog_Shape)
{
    // Fase 16 (D286, D287): Rainward and Steam Dry, one each.
    LW_CHECK_EQ(MagicCatalog().size(), static_cast<std::size_t>(14));
    LW_CHECK_EQ(Count(MagicLine::Ward, MagicTier::Aprendiz), 1);
    LW_CHECK_EQ(Count(MagicLine::Dry, MagicTier::Novato), 1);
    for (MagicLine line : { MagicLine::Skin, MagicLine::Wind, MagicLine::Soothe }) {
        for (MagicTier tier : { MagicTier::Novato, MagicTier::Aprendiz, MagicTier::Adepto }) {
            LW_CHECK_EQ(Count(line, tier), 1);
        }
    }
    LW_CHECK_EQ(Count(MagicLine::Drink, MagicTier::Aprendiz), 1);
    LW_CHECK_EQ(Count(MagicLine::Shelter, MagicTier::Adepto), 1);
    LW_CHECK_EQ(Count(MagicLine::Shelter, MagicTier::None), 1);

    LW_CHECK(ShelterKindOf(Spell("LW_SpellShelterMenor")) == ConjuredShelter::Menor);
    LW_CHECK(ShelterKindOf(Spell("LW_SpellShelterMaior")) == ConjuredShelter::Maior);
    LW_CHECK_EQ(ConjuredShelterCatalog().size(), static_cast<std::size_t>(2));
}

// Every local id of the plugin is one record: the spells, the conjured bases
// and their GLOBs never share an id with each other or with the camp catalog,
// and every id is in the ESPFE's range.
LW_TEST(Mapper_MagicCatalog_IdsAreUnique)
{
    std::set<std::uint32_t> ids;
    std::size_t expected = 0;
    const auto add = [&](std::uint32_t id) {
        LW_CHECK(id >= 0x800 && id <= 0xFFF);
        ids.insert(id);
        ++expected;
    };
    for (const auto& entry : MagicCatalog()) {
        add(entry.effect_local);
        add(entry.spell_local);
        add(entry.tome_local);
    }
    for (const auto& entry : ConjuredShelterCatalog()) {
        add(entry.tent_local);
        add(entry.glob_placed_at);
        add(entry.glob_tent);
        if (entry.bed_local != 0) {
            add(entry.bed_local);
            add(entry.glob_bed);
        }
        if (entry.campfire) {
            add(entry.glob_fire);
        }
    }
    for (const auto& entry : CampCatalog()) {
        add(entry.kit_local);
        add(entry.placed_local);
    }
    LW_CHECK_EQ(ids.size(), expected);
}

// THE WALL (D099), from the camp side: no conjured base is a piece of the
// camp catalog. Pointing the spell at a catalog tent - the "simplification"
// the gate warned about - fails here.
LW_TEST(Mapper_MagicCatalog_ConjuredBasesAreNotCampPieces)
{
    for (const auto& conjured : ConjuredShelterCatalog()) {
        for (const std::uint32_t base : { conjured.tent_local, conjured.bed_local }) {
            if (base == 0) {
                continue;
            }
            LW_CHECK(FindCampPlaced(base) == nullptr);
            LW_CHECK(FindCampKit(base) == nullptr);
            for (const auto& camp : CampCatalog()) {
                LW_CHECK(camp.placed_local != base);
                LW_CHECK(camp.kit_local != base);
            }
        }
    }
}

// THE WALL, from the exploit's side: even handed to breaking camp as if it
// had been found by base, a conjured tent is recognized by nothing, and
// nothing goes back to the player.
LW_TEST(Mapper_MagicCatalog_BreakingCampReturnsNoKitForAConjuredTent)
{
    const MapperParams params;
    std::vector<PlacedPiece> placed;
    for (const auto& conjured : ConjuredShelterCatalog()) {
        placed.push_back({ conjured.tent_local, 1.0f * kUnits });
        if (conjured.bed_local != 0) {
            placed.push_back({ conjured.bed_local, 1.0f * kUnits });
        }
    }
    const StrikePlan plan = PlanStrike(placed, params);
    LW_CHECK(plan.back_to_player.empty());
    LW_CHECK(!CampTentNearby(placed, params));
}

// THE WALL, from the comfort's side (D101): the greater camp rests like a camp,
// and it gets there through its OWN list. The same tent smuggled in as a
// camp piece gives nothing - so if the comfort ever worked, it is the list
// that did it, and the camp catalog stays without it.
LW_TEST(Mapper_MagicCatalog_GreaterCampRestsThroughItsOwnList)
{
    const MapperParams params;
    const auto* greater = FindConjured(ConjuredShelter::Maior);
    LW_CHECK(greater != nullptr);

    const CampComfort camp = ResolveCampComfort({}, { { ConjuredShelter::Maior, 2.0f * kUnits } }, true, params);
    LW_CHECK(camp.in_camp);
    LW_CHECK_EQ(camp.pieces, 1);
    LW_CHECK(camp.campfire);
    LW_CHECK_NEAR(camp.comfort, params.magia_conforto_maior + params.conforto_fogueira, 1e-6f);

    const CampComfort smuggled = ResolveCampComfort({ { greater->tent_local, 2.0f * kUnits } }, true, params);
    LW_CHECK(!smuggled.in_camp);
    LW_CHECK_EQ(smuggled.comfort, 0.0f);
}

// The lesser shelter has no bed and does not rest (Q47); the greater one out
// of the camp radius does not either; two greater ones count once; and next to
// a built camp the greater one adds to it.
LW_TEST(Mapper_MagicCatalog_ConjuredComfortEdges)
{
    const MapperParams params;
    const float radius = params.acampamento_raio_metros * kUnits;

    const CampComfort lesser = ResolveCampComfort({}, { { ConjuredShelter::Menor, 1.0f * kUnits } }, true, params);
    LW_CHECK(!lesser.in_camp);
    LW_CHECK_EQ(lesser.comfort, 0.0f);

    const CampComfort far = ResolveCampComfort({}, { { ConjuredShelter::Maior, radius * 1.01f } }, true, params);
    LW_CHECK(!far.in_camp);

    const CampComfort twice = ResolveCampComfort({},
        { { ConjuredShelter::Maior, 1.0f * kUnits }, { ConjuredShelter::Maior, 2.0f * kUnits } }, false, params);
    LW_CHECK_NEAR(twice.comfort, params.magia_conforto_maior, 1e-6f);

    const CampCatalogEntry& tent = CampCatalog()[0];
    LW_CHECK(tent.kind == CampPieceKind::Tent);
    const CampComfort built = ResolveCampComfort({ { tent.placed_local, 1.0f * kUnits } },
        { { ConjuredShelter::Maior, 1.0f * kUnits } }, false, params);
    LW_CHECK_NEAR(built.comfort, tent.comfort + params.magia_conforto_maior, 1e-6f);
    LW_CHECK_EQ(built.pieces, 2);

    // The .ini cannot turn the comfort negative.
    MapperParams broken;
    broken.magia_conforto_maior = -5.0f;
    const CampComfort clamped = ResolveCampComfort({}, { { ConjuredShelter::Maior, 1.0f * kUnits } }, false, broken);
    LW_CHECK(clamped.in_camp);
    LW_CHECK_EQ(clamped.comfort, 0.0f);
}

// The conjured shelters shelter by their grade and material, like a tent.
LW_TEST(Mapper_MagicCatalog_ConjuredShelterValues)
{
    const auto* lesser = FindConjured(ConjuredShelter::Menor);
    const auto* greater = FindConjured(ConjuredShelter::Maior);
    LW_CHECK(lesser && greater);
    LW_CHECK(lesser->grade == ShelterGrade::Avancada);
    LW_CHECK(greater->grade == ShelterGrade::Especial);
    LW_CHECK(lesser->material == ShelterMaterial::Encerada);
    LW_CHECK(greater->material == ShelterMaterial::Encerada);
    LW_CHECK_EQ(lesser->bed_local, 0u);
    LW_CHECK(!lesser->campfire);
    LW_CHECK(greater->bed_local != 0u);
    LW_CHECK(greater->campfire);
}

// The lasting lines, from the active effects: the highest tier of each line,
// the instant lines ignored, and a stray null skipped.
LW_TEST(Mapper_MagicCatalog_ActiveMagicOf)
{
    const std::vector<const MagicCatalogEntry*> none;
    const ActiveMagic empty = ActiveMagicOf(none);
    LW_CHECK(empty.skin == MagicTier::None);
    LW_CHECK(empty.cooling == MagicTier::None);

    const std::vector<const MagicCatalogEntry*> active{
        &Spell("LW_SpellSkinAdept"), &Spell("LW_SpellSkinNovice"), nullptr, &Spell("LW_SpellWindApprentice"),
        &Spell("LW_SpellSootheAdept"), &Spell("LW_SpellDrink"), &Spell("LW_SpellShelterMaior")
    };
    const ActiveMagic magic = ActiveMagicOf(active);
    LW_CHECK(magic.skin == MagicTier::Adepto);
    LW_CHECK(magic.cooling == MagicTier::Aprendiz);

    for (const auto& entry : MagicCatalog()) {
        LW_CHECK(FindMagicByEffect(entry.effect_local) == &entry);
        LW_CHECK(FindMagicBySpell(entry.spell_local) == &entry);
    }
    LW_CHECK(FindMagicByEffect(0x7FF) == nullptr);
}
