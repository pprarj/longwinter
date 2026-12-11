#include "TestFramework.h"

#include "Mapper/Clothing.h"
#include "Mapper/Ini.h"

using namespace Longwinter::Mapper;

LW_TEST(ClothingOverrides_KeySurvivesLoadOrderAndIniEscapes)
{
    const auto light = MakeClothingKey("Layer [%#;=].ESP", 0x923, true).value();
    const auto key = EncodeClothingKey(light);
    LW_CHECK(key == "layer%20%5b%25%23%3b%3d%5d.esp|000923");
    LW_CHECK(DecodeClothingKey("LAYER%20%5B%25%23%3B%3D%5D.ESP|000923") == light);
    LW_CHECK(light == MakeClothingKey("layer [%#;=].esp", 0x923, true));
    LW_CHECK(!MakeClothingKey("Light.esp", 0xFE1BC923, true)); // runtime FormIDs cannot become keys
    LW_CHECK(!MakeClothingKey("Light.esp", 0x1000, true));
    LW_CHECK(MakeClothingKey("Full.esp", 0x12F923, false).has_value());
    LW_CHECK(!MakeClothingKey("Data/same.esp", 0x923));
    LW_CHECK(!DecodeClothingKey("%6cayer.esp|000923")); // one spelling for the same plugin
    LW_CHECK(!DecodeClothingKey("layer%zz.esp|000923"));
}

LW_TEST(ClothingOverrides_SharedAndInferredFallbacksAgreeWithTotals)
{
    MapperParams params;
    ClothingPiece armor;
    armor.name = "Coat";
    armor.slot_mask = Slot::kBody;
    armor.keyword_editor_ids = { "ArmorMaterialHide" };
    armor.armor_class = ArmorClass::Light;
    SetMaterialOverride("Hide", { 33.0f, 0.42f, 21.0f });
    const auto shared = ReadPiece(armor, params);
    armor.personal = ClothingOverride{ ClothingMaterial::Custom, ClothingCloak::Automatic, { 72.0f, 0.75f, 28.0f } };
    const auto personal = ReadPiece(armor, params);
    const auto mapped = MapClothing({armor}, params);
    armor.personal.reset();
    const auto restored = ReadPiece(armor, params);
    armor.keyword_editor_ids.clear();
    const auto fallback = ReadPiece(armor, params);
    ClearMaterialOverrides();
    LW_CHECK(shared.source == ClothingSource::SharedMaterial);
    LW_CHECK(personal.source == ClothingSource::Personal);
    LW_CHECK_NEAR(mapped.insulation, params.peso_corpo * personal.values.insulation, 1e-5);
    LW_CHECK_NEAR(mapped.sealing, params.peso_corpo * personal.values.sealing, 1e-5);
    LW_CHECK_NEAR(mapped.volume, params.peso_corpo * personal.values.volume, 1e-5);
    LW_CHECK_EQ(restored.values.insulation, 33.0f);
    LW_CHECK(restored.source == ClothingSource::SharedMaterial);
    LW_CHECK(fallback.source == ClothingSource::Inferred);
    LW_CHECK(fallback.values == params.classe_leve);
}

LW_TEST(ClothingOverrides_PresetsReuseBuiltinValues)
{
    LW_CHECK(ClothingPreset(ClothingMaterial::Cloth) == LookupMaterial("cloth").value());
    LW_CHECK(ClothingPreset(ClothingMaterial::Wool) == LookupMaterial("wool").value());
    LW_CHECK(ClothingPreset(ClothingMaterial::Fur) == LookupMaterial("Hide").value());
    const auto waxed = ClothingPreset(ClothingMaterial::WaxedCloth);
    LW_CHECK_EQ(waxed.insulation, ClothingPreset(ClothingMaterial::Cloth).insulation);
    LW_CHECK_EQ(waxed.sealing, LookupMaterial("Leather").value().sealing);
}

LW_TEST(ClothingOverrides_CloakLayersDoNotReplaceOrDuplicateTorsoCoverage)
{
    MapperParams params;
    ClothingPiece torso;
    torso.slot_mask = Slot::kBody;
    torso.armor_class = ArmorClass::Light;
    ClothingPiece accessory;
    accessory.slot_mask = 1u << 15;
    accessory.armor_class = ArmorClass::Clothing;
    const auto baseline = MapClothing({torso, accessory}, params);
    accessory.personal = ClothingOverride{ ClothingMaterial::Custom, ClothingCloak::Yes, { 62.0f, 0.8f, 25.0f } };
    torso.personal = ClothingOverride{ ClothingMaterial::Automatic, ClothingCloak::Yes, {} };
    const auto total = MapClothing({torso, accessory}, params);
    LW_CHECK(!UsesCloakLayer(torso));
    LW_CHECK(UsesCloakLayer(accessory));
    LW_CHECK(SelectWornClothing({torso, accessory}).size() == 2);
    LW_CHECK(total.outer_cloak.has_value());
    LW_CHECK_EQ(total.outer_cloak->piece_index, 1u);
    LW_CHECK_NEAR(total.insulation - baseline.insulation, 0.5f * params.peso_corpo * 62.0f, 1e-5);
    LW_CHECK_NEAR(total.volume - baseline.volume, 0.5f * params.peso_corpo * 25.0f, 1e-5);
    accessory.outer_cloak = true;
    accessory.personal->cloak = ClothingCloak::No;
    LW_CHECK(!MapClothing({torso, accessory}, params).outer_cloak);
}

LW_TEST(ClothingOverrides_PersonalEntriesRemainDistinctThroughReloadAndRestore)
{
    const auto first = MakeClothingKey("SameName.esp", 0x841).value();
    const auto second = MakeClothingKey("OtherName.esl", 0x841, true).value();
    const ClothingOverride personal{ ClothingMaterial::Wool, ClothingCloak::Automatic, {} };
    const ClothingOverride unavailable{ ClothingMaterial::WaxedCloth, ClothingCloak::No, {} };
    std::string text = "\xEF\xBB\xBF[General]\r\nManual = keep here\r\n";
    LW_CHECK(EditClothingOverride(text, first, personal));
    LW_CHECK(EditClothingOverride(text, second, unavailable));
    const auto reread = ReadClothingOverrides(Ini::Parse(text));
    LW_CHECK_EQ(reread.size(), 2u);
    LW_CHECK(reread.at(first) == personal);
    LW_CHECK(reread.at(second) == unavailable); // the parser has no dependency on a loaded plugin
    LW_CHECK(EditClothingOverride(text, first, std::nullopt));
    const auto restored = ReadClothingOverrides(Ini::Parse(text));
    LW_CHECK(!restored.contains(first));
    LW_CHECK(restored.at(second) == unavailable);
    LW_CHECK(text.starts_with("\xEF\xBB\xBF[General]\r\nManual = keep here\r\n"));
}

LW_TEST(ClothingOverrides_RemoveRespectsDuplicateKeysAndNeighborComments)
{
    const auto key = MakeClothingKey("one.esp", 0x842).value();
    std::string text = "[ClothingOverrides]\r\nONE.ESP|000842 = wool,automatic  ; leave this\r\n"
        "other.esp|000842 = fur,automatic\n[ClothingOverrides]\none.esp|000842 = cloth,no\n"
        "[Debug]\nbDumpTick=1\n";
    LW_CHECK(ReadClothingOverrides(Ini::Parse(text)).at(key).material == ClothingMaterial::Cloth);
    LW_CHECK(EditClothingOverride(text, key, std::nullopt));
    LW_CHECK(text.find("; leave this\r\nother.esp|000842 = fur,automatic\n") != std::string::npos);
    LW_CHECK(text.ends_with("[Debug]\nbDumpTick=1\n"));
    LW_CHECK_EQ(ReadClothingOverrides(Ini::Parse(text)).size(), 1u);
}

LW_TEST(ClothingOverrides_InvalidCustomDoesNotChangeFile)
{
    const auto key = MakeClothingKey("one.esp", 0x842).value();
    std::string text = "[Misc]\r\nFoo=Bar\r\n";
    const auto before = text;
    LW_CHECK(!EditClothingOverride(text, key, ClothingOverride{
        ClothingMaterial::Custom, ClothingCloak::Automatic, { 20.0f, 1.1f, 30.0f }
    }));
    LW_CHECK_EQ(text, before);
    LW_CHECK(ReadClothingOverrides(Ini::Parse("[ClothingOverrides]\none.esp|000842=custom,yes,nan,1,1\n")).empty());
}
