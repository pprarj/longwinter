// test_mapper_clothing.cpp
// Fase 2, Etapa A - roupa -> isolamento/vedacao/volume. Os tres prefixos de
// material (M2), a peca sem keyword, e a degradacao em duas camadas.

#include "TestFramework.h"

#include "Mapper/Clothing.h"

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
