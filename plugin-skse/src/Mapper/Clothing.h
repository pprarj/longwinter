#pragma once

// Clothing.h
// Longwinter - Mapper (Fase 2)
//
// Roupa -> isolamento, vedacao, volume. O isolamento se DERIVA da keyword de
// material, nao se cura peca a peca: uma tabela de materiais + uma tabela de
// familias para material desconhecido, e o que nao casa degrada em duas
// camadas (tipo de armadura, depois neutro). N-6.

#include "Mapper/MapperParams.h"
#include "Mapper/MapperTypes.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Longwinter::Mapper
{
    // O nome do material depois do marcador "ArmorMaterial", nos tres
    // prefixos que o jogo usa (M2): ArmorMaterial*, DLC1ArmorMaterial*,
    // DLC2ArmorMaterial* - e o ccBGS_ArmorMaterial* do Update.esm, que casa
    // pela mesma regra. nullopt se a keyword nao e de material.
    std::optional<std::string_view> MaterialNameFromKeyword(std::string_view editor_id);

    // Camada 1: o material pelo nome (tabela exata, depois familia por
    // substring). nullopt = material desconhecido.
    std::optional<MaterialValues> LookupMaterial(std::string_view material_name);

    // Sobrescreve (ou acrescenta) um material da tabela - e a porta do .ini.
    void SetMaterialOverride(std::string_view material_name, const MaterialValues& values);
    void ClearMaterialOverrides();

    bool IsCloakAccessory(std::uint32_t slots);
    bool IsOuterCloak(const ClothingPiece& piece, std::string_view editor_id = {},
        std::string_view male_world_model = {}, std::string_view female_world_model = {});
    bool UsesCloakLayer(const ClothingPiece& piece);
    MaterialValues ClothingPreset(ClothingMaterial material);
    std::vector<std::size_t> SelectWornClothing(const std::vector<ClothingPiece>& worn);

    // O conjunto vestido inteiro.
    ClothingTotals MapClothing(const std::vector<ClothingPiece>& pieces, const MapperParams& params);

    // Fase 13 (D255): one piece as the Status page lists it - the values the
    // set above resolves it to (material, then class, then neutral), and
    // whether it covers a zone at all (a ring does not, and adds nothing).
    enum class ClothingSource { Inferred, SharedMaterial, Personal };
    struct PieceReading
    {
        MaterialValues values;
        bool covers = false;
        ClothingSource source = ClothingSource::Inferred;
    };
    PieceReading ReadPiece(const ClothingPiece& piece, const MapperParams& params);
    bool CanHangClothing(const ClothingPiece& piece, const MapperParams& params);

    // D257: which of head, body, hands and feet some piece covers (any piece
    // in the zone's slots), in that order - the bare parts frostbite reaches.
    std::array<bool, 4> CoveredZones(const std::vector<ClothingPiece>& pieces);
}
