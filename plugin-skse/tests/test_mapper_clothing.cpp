// test_mapper_clothing.cpp
// Fase 2, Etapa A - roupa -> isolamento/vedacao/volume. Os tres prefixos de
// material (M2), a peca sem keyword, e a degradacao em duas camadas.

#include "TestFramework.h"

#include "Mapper/Clothing.h"
#include "Mapper/Assemble.h"
#include "Mapper/WornArmor.h"

#include <cstdio>

using namespace Longwinter::Mapper;

namespace
{
    ClothingPiece Piece(std::vector<std::string> keywords, ArmorClass cls, std::uint32_t slots)
    {
        ClothingPiece piece;
        piece.keyword_editor_ids = std::move(keywords);
        piece.armor_class = cls;
        piece.slot_mask = slots;
        return piece;
    }
}

// M2: o marcador aparece em QUATRO grafias, e as quatro casam - uma consulta
// com "startswith ArmorMaterial" perdia DLC1/DLC2 e contava zero.
LW_TEST(Mapper_MaterialName_AllPrefixes)
{
    LW_CHECK(MaterialNameFromKeyword("ArmorMaterialHide").value() == "Hide");
    LW_CHECK(MaterialNameFromKeyword("DLC1ArmorMaterialHunter").value() == "Hunter");
    LW_CHECK(MaterialNameFromKeyword("DLC2ArmorMaterialStalhrimLight").value() == "StalhrimLight");
    LW_CHECK(MaterialNameFromKeyword("ccBGS_ArmorMaterialOrcishLight").value() == "OrcishLight");
    LW_CHECK(!MaterialNameFromKeyword("ArmorLight").has_value());
    LW_CHECK(!MaterialNameFromKeyword("ArmorMaterial").has_value());
    LW_CHECK(!MaterialNameFromKeyword("").has_value());
}

// Camada 1 pelos tres prefixos: cada um resolve por material, nao cai no tipo.
LW_TEST(Mapper_Clothing_ThreePrefixes_ResolveByMaterial)
{
    MapperParams params;
    for (const char* keyword : { "ArmorMaterialHide", "DLC1ArmorMaterialHunter", "DLC2ArmorMaterialStalhrimLight" }) {
        const auto totals = MapClothing({ Piece({ "ArmorLight", keyword }, ArmorClass::Light, Slot::kBody) }, params);
        LW_CHECK_EQ(totals.pieces_by_material, 1);
        LW_CHECK_EQ(totals.pieces_by_class, 0);
        const auto expected = LookupMaterial(*MaterialNameFromKeyword(keyword));
        LW_CHECK(expected.has_value());
        LW_CHECK_NEAR(totals.insulation, params.peso_corpo * expected->insulation, 1e-4);
    }
}

// A peca SEM keyword de material cai na camada 2 (o tipo que o registro
// declara) - e sem tipo, na 3 (neutra, zero).
LW_TEST(Mapper_Clothing_NoMaterialKeyword_DegradesInTwoLayers)
{
    MapperParams params;

    const auto by_class = MapClothing({ Piece({ "ClothingBody", "VendorItemClothing" }, ArmorClass::Clothing, Slot::kBody) }, params);
    LW_CHECK_EQ(by_class.pieces_by_class, 1);
    LW_CHECK_NEAR(by_class.insulation, params.peso_corpo * params.classe_roupa.insulation, 1e-4);

    const auto neutral = MapClothing({ Piece({}, ArmorClass::Unknown, Slot::kBody) }, params);
    LW_CHECK_EQ(neutral.pieces_neutral, 1);
    LW_CHECK_NEAR(neutral.insulation, 0.0, 1e-6);
    LW_CHECK_NEAR(neutral.sealing, 0.0, 1e-6);
}

// Material de mod fora da tabela: a familia pelo nome, antes de desistir.
LW_TEST(Mapper_Clothing_UnknownModMaterial_UsesFamily)
{
    const auto fur = LookupMaterial("WolfPelt");
    LW_CHECK(fur.has_value());
    const auto hide = LookupMaterial("Hide");
    LW_CHECK(fur->insulation >= hide->insulation - 5.0f); // familia de pelo
    LW_CHECK(!LookupMaterial("Xyzzy").has_value());
}

// Pele isola mais que metal - o criterio da tabela, nao um numero.
LW_TEST(Mapper_Clothing_FurInsulatesMoreThanMetal_MetalIsBulkier)
{
    const auto hide = LookupMaterial("Hide").value();
    const auto steel = LookupMaterial("Steel").value();
    LW_CHECK(hide.insulation > steel.insulation);
    LW_CHECK(steel.volume > hide.volume);
}

// Conjunto completo: as quatro zonas somam os pesos (1.0), entao o total e o
// valor do material. Joia nao cobre zona e nao pesa.
LW_TEST(Mapper_Clothing_FullSet_SumsToMaterialValue_JewelryIsNeutral)
{
    MapperParams params;
    const std::vector<ClothingPiece> set{
        Piece({ "ArmorMaterialHide" }, ArmorClass::Light, Slot::kBody),
        Piece({ "ArmorMaterialHide" }, ArmorClass::Light, Slot::kHead | Slot::kHair),
        Piece({ "ArmorMaterialHide" }, ArmorClass::Light, Slot::kHands),
        Piece({ "ArmorMaterialHide" }, ArmorClass::Light, Slot::kFeet),
        Piece({ "JewelryExpensive" }, ArmorClass::Clothing, 1u << 5), // amuleto
    };
    const auto totals = MapClothing(set, params);
    const auto hide = LookupMaterial("Hide").value();
    LW_CHECK_NEAR(totals.insulation, hide.insulation, 1e-3);
    LW_CHECK_NEAR(totals.sealing, hide.sealing, 1e-4);
    LW_CHECK_NEAR(totals.volume, hide.volume, 1e-3);
    LW_CHECK_EQ(totals.pieces_by_material, 4);
    LW_CHECK_EQ(totals.pieces_neutral, 1);
}

// Duas pecas na mesma zona nao somam: vale a que mais isola.
LW_TEST(Mapper_Clothing_SameZone_DoesNotStack)
{
    MapperParams params;
    const auto one = MapClothing({ Piece({ "ArmorMaterialHide" }, ArmorClass::Light, Slot::kBody) }, params);
    const auto two = MapClothing({
                                     Piece({ "ArmorMaterialIron" }, ArmorClass::Heavy, Slot::kBody),
                                     Piece({ "ArmorMaterialHide" }, ArmorClass::Light, Slot::kBody),
                                 },
        params);
    LW_CHECK_NEAR(two.insulation, one.insulation, 1e-4);
}

// Nada vestido: tudo zero, nada quebra.
LW_TEST(Mapper_Clothing_Naked_IsZero)
{
    MapperParams params;
    const auto totals = MapClothing({}, params);
    LW_CHECK_NEAR(totals.insulation, 0.0, 1e-6);
    LW_CHECK_NEAR(totals.sealing, 0.0, 1e-6);
    LW_CHECK_NEAR(totals.volume, 0.0, 1e-6);
}

// O .ini sobrescreve um material, e limpar volta ao padrao.
LW_TEST(Mapper_Clothing_MaterialOverride_ReplacesAndClears)
{
    const auto original = LookupMaterial("Hide").value();
    SetMaterialOverride("Hide", { 1.0f, 0.1f, 2.0f });
    LW_CHECK_NEAR(LookupMaterial("Hide")->insulation, 1.0, 1e-6);
    ClearMaterialOverrides();
    LW_CHECK_NEAR(LookupMaterial("Hide")->insulation, original.insulation, 1e-6);
}

LW_TEST(CloakLayer_IdentifiesAccessoriesWithoutAnEditorId)
{
    const auto cloak = Piece({ "ClothingNecklace" }, ArmorClass::Clothing, Slot::kCloakSlot);
    LW_CHECK(IsOuterCloak(cloak, "CloakCrow"));
    LW_CHECK(IsOuterCloak(cloak, "vol_FurCloak_WHITE"));
    LW_CHECK(IsOuterCloak(cloak, "LWCape_01"));
    LW_CHECK(IsOuterCloak(cloak, "LW_CAPE_01"));
    LW_CHECK(IsOuterCloak(cloak, {}, "clothes\\cloaksofskyrim\\Hjarvo_go.nif"));
    LW_CHECK(IsOuterCloak(cloak, {}, {}, "Meshes/Clothes/volsCloaks/Cape_gnd.NIF"));
    LW_CHECK(IsOuterCloak(cloak, "vol_Guard_Falkreath", "armor/AnotherMod/Cape_gnd.nif"));
    LW_CHECK(!IsOuterCloak(cloak, "ArmorStormcloakOfficer", "armor/Stormcloak/StormcloakGround.nif"));
    LW_CHECK(!IsOuterCloak(cloak, "vol_Guard_Falkreath", "clothes/volsCloaksBackup/Backpack.nif"));
    LW_CHECK(!IsOuterCloak(cloak, "EscapePack", "clothes/cape/Backpack.nif"));
    LW_CHECK(!IsOuterCloak(Piece({ "ArmorMaterialHide" }, ArmorClass::Clothing, Slot::kCloakSlot),
        "FurBackpack", "armor/FurBackpack.nif"));
    LW_CHECK(!IsOuterCloak(Piece({ "ClothingNecklace" }, ArmorClass::Clothing, 1u << 5), "ClothingNecklace"));
    LW_CHECK(IsOuterCloak(Piece({ "LongwinterCloak" }, ArmorClass::Clothing, 1u << 18)));
    LW_CHECK(!IsOuterCloak(Piece({ "LongwinterCloak" }, ArmorClass::Clothing, Slot::kBody | Slot::kCloakSlot),
        "LW_Cloak"));
    LW_CHECK(!IsOuterCloak(Piece({ "LongwinterCloak" }, ArmorClass::Clothing, 0), "LW_Cloak"));
}

LW_TEST(CloakLayer_PicksOneLayerAndPreservesCoverageAndVolume)
{
    const MapperParams params;
    const auto shirt = Piece({}, ArmorClass::Clothing, Slot::kBody);
    auto hide = Piece({ "ArmorMaterialHide" }, ArmorClass::Light, Slot::kCloakSlot);
    auto leather = Piece({ "ArmorMaterialLeather" }, ArmorClass::Light, Slot::kCloakSlot);
    hide.outer_cloak = IsOuterCloak(hide, "FurCloak");
    leather.outer_cloak = IsOuterCloak(leather, "LeatherCloak");
    const auto worn = WornOnePass({ { shirt.slot_mask, true }, { leather.slot_mask, true, true },
        { hide.slot_mask, true, true }, { hide.slot_mask, false, true } });
    LW_CHECK(worn == (std::vector<std::size_t>{ 0, 1, 2 }));
    const auto layer = MapClothing({ shirt, leather, hide }, params);
    LW_CHECK(layer.outer_cloak && layer.outer_cloak->piece_index == 2);
    LW_CHECK_NEAR(layer.insulation, 25.0f, 1e-5f);
    LW_CHECK_NEAR(layer.sealing, 0.18f, 1e-5f);
    LW_CHECK_NEAR(layer.volume, 5.0f, 1e-5f);
    const auto bare = MapClothing({ hide }, params);
    LW_CHECK_NEAR(bare.insulation, 16.0f, 1e-5f);
    LW_CHECK_NEAR(bare.sealing, 0.10f, 1e-5f);
    LW_CHECK_NEAR(bare.volume, 0.0f, 1e-5f);
    LW_CHECK(CoveredZones({ hide }) == CoveredZones({}));
    LW_CHECK(CoveredZones({ shirt, leather, hide }) == CoveredZones({ shirt }));
    hide.slot_mask |= Slot::kBody;
    hide.outer_cloak = IsOuterCloak(hide, "FurCloak");
    const auto legacy = MapClothing({ hide }, params);
    LW_CHECK(!legacy.outer_cloak);
    LW_CHECK_NEAR(legacy.insulation, 32.0f, 1e-5f);
    LW_CHECK_NEAR(legacy.sealing, 0.20f, 1e-5f);
    LW_CHECK_NEAR(legacy.volume, 20.0f, 1e-5f);
    std::printf("CLOAK cloth+hide: insulation=%.2f seal=%.3f volume=%.2f; bare+hide: %.2f %.3f %.2f\n",
        layer.insulation, layer.sealing, layer.volume, bare.insulation, bare.sealing, bare.volume);
}

LW_TEST(CloakLayer_RainUsesTheSameSealAndReportsItsContribution)
{
    const MapperParams params;
    const Longwinter::Engine::Thermal::ThermalParams thermal;
    Harvest harvest;
    harvest.race_editor_id = "NordRace";
    harvest.cell.cell_id = 1;
    harvest.cell.weather_rain = true;
    harvest.cell.weather_wind_speed = 0.4f;
    harvest.clothing.push_back(Piece({}, ArmorClass::Clothing, Slot::kBody));
    CellTemperatureState cells;
    const auto shirt = Assemble(harvest, {}, cells, 3.0f, params, thermal);
    auto cloak = Piece({ "ClothingNecklace" }, ArmorClass::Clothing, Slot::kCloakSlot);
    cloak.outer_cloak = IsOuterCloak(cloak, {}, "Clothes/volsCloaks/Cape_gnd.nif");
    harvest.clothing.push_back(cloak);
    const auto layered = Assemble(harvest, {}, cells, 3.0f, params, thermal);
    LW_CHECK(layered.clothing.outer_cloak.has_value());
    LW_CHECK_NEAR(layered.input.clothing_insulation, 13.5f, 1e-5f);
    LW_CHECK_NEAR(layered.input.clothing_sealing, 0.14f, 1e-5f);
    LW_CHECK_NEAR(layered.input.clothing_volume, shirt.input.clothing_volume, 1e-5f);
    LW_CHECK(shirt.wet.wetting > 0.0f);
    LW_CHECK(layered.wet.wetting < shirt.wet.wetting);
    LW_CHECK(layered.input.wetness < shirt.input.wetness);
    const auto& outer = layered.clothing.outer_cloak.value();
    LW_CHECK(Longwinter::Apply::PieceLine("Cape", outer.insulation, outer.sealing, {}, true) ==
        "Cape (outer layer): +5 warmth, +4% wind blocked");
    std::printf("CLOAK rain wetting=%.8f -> %.8f, wetness=%.8f -> %.8f after 3 s\n",
        shirt.wet.wetting, layered.wet.wetting, shirt.input.wetness, layered.input.wetness);

    auto custom = Piece({ "LongwinterCloak", "ArmorMaterialCustomCape" }, ArmorClass::Clothing, 1u << 18);
    custom.outer_cloak = IsOuterCloak(custom);
    SetMaterialOverride("CustomCape", { 40.0f, 0.60f, 100.0f });
    const auto override = MapClothing({ custom }, params);
    ClearMaterialOverrides();
    LW_CHECK_NEAR(override.insulation, 10.0f, 1e-5f);
    LW_CHECK_NEAR(override.sealing, 0.15f, 1e-5f);
    LW_CHECK_NEAR(override.volume, 0.0f, 1e-5f);
}
