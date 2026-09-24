#include "Mapper/Clothing.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <map>

namespace Longwinter::Mapper
{
    namespace
    {
        // Padroes por material, nomes do proprio jogo (o sufixo da keyword).
        // Criterio, e nao curadoria peca a peca: pele e la isolam mais;
        // couro isola e veda medio; metal conduz o frio e pesa. Origem e
        // escala em Docs\DECISIONS.md D015. Valores = {isolamento, vedacao,
        // volume}.
        struct MaterialRow
        {
            std::string_view name;
            MaterialValues values;
        };

        constexpr std::array kMaterials{
            // pele, pelo
            MaterialRow{ "Hide", { 90.0f, 0.40f, 40.0f } },
            MaterialRow{ "Stormcloak", { 77.0f, 0.40f, 35.0f } },
            MaterialRow{ "BearStormcloak", { 98.0f, 0.45f, 45.0f } },
            MaterialRow{ "Forsworn", { 46.0f, 0.20f, 25.0f } },
            MaterialRow{ "MS02Forsworn", { 46.0f, 0.20f, 25.0f } },
            MaterialRow{ "Dragonscale", { 77.0f, 0.50f, 40.0f } },
            // couro e leves
            MaterialRow{ "Leather", { 64.0f, 0.50f, 30.0f } },
            MaterialRow{ "Studded", { 64.0f, 0.45f, 35.0f } },
            MaterialRow{ "Hunter", { 72.0f, 0.50f, 30.0f } },
            MaterialRow{ "ThievesGuild", { 51.0f, 0.55f, 25.0f } },
            MaterialRow{ "ThievesGuildLeader", { 57.0f, 0.55f, 25.0f } },
            MaterialRow{ "Penitus", { 64.0f, 0.50f, 30.0f } },
            MaterialRow{ "ImperialLight", { 51.0f, 0.40f, 30.0f } },
            MaterialRow{ "ImperialStudded", { 57.0f, 0.45f, 35.0f } },
            MaterialRow{ "Scaled", { 57.0f, 0.45f, 40.0f } },
            MaterialRow{ "Elven", { 39.0f, 0.40f, 35.0f } },
            MaterialRow{ "ElvenGilded", { 39.0f, 0.40f, 35.0f } },
            MaterialRow{ "Glass", { 31.0f, 0.50f, 35.0f } },
            MaterialRow{ "Vampire", { 46.0f, 0.50f, 25.0f } },
            MaterialRow{ "MoragTong", { 39.0f, 0.45f, 25.0f } },
            MaterialRow{ "ChitinLight", { 39.0f, 0.50f, 35.0f } },
            MaterialRow{ "BonemoldLight", { 46.0f, 0.50f, 50.0f } },
            MaterialRow{ "StalhrimLight", { 51.0f, 0.60f, 40.0f } },
            MaterialRow{ "NordicLight", { 62.0f, 0.55f, 40.0f } },
            MaterialRow{ "OrcishLight", { 46.0f, 0.45f, 40.0f } },
            MaterialRow{ "Falmer", { 39.0f, 0.40f, 40.0f } },
            // pesadas
            MaterialRow{ "Iron", { 31.0f, 0.40f, 70.0f } },
            MaterialRow{ "IronBanded", { 36.0f, 0.45f, 75.0f } },
            MaterialRow{ "Steel", { 36.0f, 0.45f, 75.0f } },
            MaterialRow{ "SteelPlate", { 41.0f, 0.55f, 80.0f } },
            MaterialRow{ "ImperialHeavy", { 41.0f, 0.50f, 75.0f } },
            MaterialRow{ "Blades", { 51.0f, 0.50f, 55.0f } },
            MaterialRow{ "Orcish", { 41.0f, 0.50f, 80.0f } },
            MaterialRow{ "Dwarven", { 31.0f, 0.60f, 90.0f } },
            MaterialRow{ "Ebony", { 41.0f, 0.60f, 85.0f } },
            MaterialRow{ "Daedric", { 46.0f, 0.65f, 95.0f } },
            MaterialRow{ "Dragonplate", { 67.0f, 0.60f, 85.0f } },
            MaterialRow{ "Dawnguard", { 57.0f, 0.50f, 70.0f } },
            MaterialRow{ "FalmerHardened", { 46.0f, 0.45f, 55.0f } },
            MaterialRow{ "ChitinHeavy", { 44.0f, 0.55f, 55.0f } },
            MaterialRow{ "BonemoldHeavy", { 51.0f, 0.55f, 60.0f } },
            MaterialRow{ "StalhrimHeavy", { 57.0f, 0.60f, 75.0f } },
            MaterialRow{ "NordicHeavy", { 72.0f, 0.60f, 70.0f } },
        };

        // Material de mod que nao esta na tabela: a familia pelo nome.
        // A primeira que casar vence, por isso as mais especificas antes.
        struct FamilyRow
        {
            std::string_view needle;
            MaterialValues values;
        };

        constexpr std::array kFamilies{
            FamilyRow{ "fur", { 90.0f, 0.40f, 40.0f } },
            FamilyRow{ "pelt", { 90.0f, 0.40f, 40.0f } },
            FamilyRow{ "hide", { 90.0f, 0.40f, 40.0f } },
            FamilyRow{ "wool", { 77.0f, 0.30f, 30.0f } },
            FamilyRow{ "bear", { 98.0f, 0.45f, 45.0f } },
            FamilyRow{ "wolf", { 82.0f, 0.40f, 38.0f } },
            FamilyRow{ "leather", { 64.0f, 0.50f, 30.0f } },
            FamilyRow{ "cloth", { 26.0f, 0.20f, 10.0f } },
            FamilyRow{ "silk", { 21.0f, 0.15f, 8.0f } },
            FamilyRow{ "plate", { 41.0f, 0.55f, 80.0f } },
            FamilyRow{ "steel", { 36.0f, 0.45f, 75.0f } },
            FamilyRow{ "iron", { 31.0f, 0.40f, 70.0f } },
            FamilyRow{ "chain", { 31.0f, 0.30f, 60.0f } },
            FamilyRow{ "mail", { 31.0f, 0.30f, 60.0f } },
            FamilyRow{ "light", { 51.0f, 0.40f, 30.0f } },
            FamilyRow{ "heavy", { 36.0f, 0.45f, 75.0f } },
        };

        constexpr std::string_view kMarker = "ArmorMaterial";

        std::map<std::string, MaterialValues, std::less<>>& Overrides()
        {
            static std::map<std::string, MaterialValues, std::less<>> overrides;
            return overrides;
        }

        std::string Lower(std::string_view text)
        {
            std::string out(text);
            std::transform(out.begin(), out.end(), out.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return out;
        }

        enum class Zone
        {
            Head,
            Body,
            Hands,
            Feet
        };

        std::uint32_t ZoneMask(Zone zone)
        {
            switch (zone) {
            case Zone::Head:
                return Slot::kHead | Slot::kHair;
            case Zone::Body:
                return Slot::kBody;
            case Zone::Hands:
                return Slot::kHands | Slot::kForearms;
            case Zone::Feet:
                return Slot::kFeet | Slot::kCalves;
            }
            return 0;
        }

        float ZoneWeight(Zone zone, const MapperParams& params)
        {
            switch (zone) {
            case Zone::Head:
                return params.peso_cabeca;
            case Zone::Body:
                return params.peso_corpo;
            case Zone::Hands:
                return params.peso_maos;
            case Zone::Feet:
                return params.peso_pes;
            }
            return 0.0f;
        }

        enum class Layer
        {
            Material,
            Class,
            Neutral
        };

        struct Resolved
        {
            MaterialValues values;
            Layer layer = Layer::Neutral;
        };

        Resolved ResolvePiece(const ClothingPiece& piece, const MapperParams& params)
        {
            for (const auto& keyword : piece.keyword_editor_ids) {
                const auto name = MaterialNameFromKeyword(keyword);
                if (!name) {
                    continue;
                }
                if (const auto values = LookupMaterial(*name)) {
                    return { *values, Layer::Material };
                }
            }
            switch (piece.armor_class) {
            case ArmorClass::Clothing:
                return { params.classe_roupa, Layer::Class };
            case ArmorClass::Light:
                return { params.classe_leve, Layer::Class };
            case ArmorClass::Heavy:
                return { params.classe_pesada, Layer::Class };
            case ArmorClass::Unknown:
                break;
            }
            return { MaterialValues{}, Layer::Neutral };
        }
    }

    std::optional<std::string_view> MaterialNameFromKeyword(std::string_view editor_id)
    {
        const auto pos = editor_id.find(kMarker);
        if (pos == std::string_view::npos) {
            return std::nullopt;
        }
        const auto name = editor_id.substr(pos + kMarker.size());
        if (name.empty()) {
            return std::nullopt;
        }
        return name;
    }

    std::optional<MaterialValues> LookupMaterial(std::string_view material_name)
    {
        const auto& overrides = Overrides();
        if (const auto it = overrides.find(material_name); it != overrides.end()) {
            return it->second;
        }
        for (const auto& row : kMaterials) {
            if (row.name == material_name) {
                return row.values;
            }
        }
        const std::string lowered = Lower(material_name);
        for (const auto& row : kFamilies) {
            if (lowered.find(row.needle) != std::string::npos) {
                return row.values;
            }
        }
        return std::nullopt;
    }

    void SetMaterialOverride(std::string_view material_name, const MaterialValues& values)
    {
        Overrides()[std::string(material_name)] = values;
    }

    void ClearMaterialOverrides()
    {
        Overrides().clear();
    }

    ClothingTotals MapClothing(const std::vector<ClothingPiece>& pieces, const MapperParams& params)
    {
        ClothingTotals totals;

        std::vector<Resolved> resolved;
        resolved.reserve(pieces.size());
        for (const auto& piece : pieces) {
            resolved.push_back(ResolvePiece(piece, params));
        }

        // Cada zona e coberta por UMA peca - a que mais isola entre as que
        // a cobrem. Duas pecas no mesmo slot nao somam isolamento: o jogo
        // nao deixa vestir, e mod de camada que deixa nao deve dobrar.
        std::vector<bool> covers_any(pieces.size(), false);
        for (const Zone zone : { Zone::Head, Zone::Body, Zone::Hands, Zone::Feet }) {
            const std::uint32_t mask = ZoneMask(zone);
            int best = -1;
            for (std::size_t i = 0; i < pieces.size(); ++i) {
                if ((pieces[i].slot_mask & mask) == 0) {
                    continue;
                }
                covers_any[i] = true;
                if (best < 0 || resolved[i].values.insulation > resolved[static_cast<std::size_t>(best)].values.insulation) {
                    best = static_cast<int>(i);
                }
            }
            if (best < 0) {
                continue;
            }
            const float weight = ZoneWeight(zone, params);
            const auto& values = resolved[static_cast<std::size_t>(best)].values;
            totals.insulation += weight * values.insulation;
            totals.sealing += weight * values.sealing;
            totals.volume += weight * values.volume;
        }

        for (std::size_t i = 0; i < pieces.size(); ++i) {
            if (!covers_any[i]) {
                ++totals.pieces_neutral; // joia, anel: nao cobre zona nenhuma
                continue;
            }
            switch (resolved[i].layer) {
            case Layer::Material:
                ++totals.pieces_by_material;
                break;
            case Layer::Class:
                ++totals.pieces_by_class;
                break;
            case Layer::Neutral:
                ++totals.pieces_neutral;
                break;
            }
        }

        totals.sealing = std::clamp(totals.sealing, 0.0f, 1.0f);
        return totals;
    }
}
