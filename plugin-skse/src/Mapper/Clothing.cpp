#include "Mapper/Clothing.h"
#include "Mapper/WornArmor.h"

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
        // escala na decisao D015. Valores = {isolamento, vedacao,
        // volume}. O isolamento foi multiplicado por 64/90 na D040 (pele de
        // 90 para 64), com o ambiente frio subindo os mesmos 26: a ordem
        // relativa e a escada da D015 ficaram, e o excesso de calor de quem
        // se agasalha em lugar ameno caiu.
        struct MaterialRow
        {
            std::string_view name;
            MaterialValues values;
        };

        constexpr std::array kMaterials{
            // pele, pelo
            MaterialRow{ "Hide", { 64.0f, 0.40f, 40.0f } },
            MaterialRow{ "Stormcloak", { 55.0f, 0.40f, 35.0f } },
            MaterialRow{ "BearStormcloak", { 70.0f, 0.45f, 45.0f } },
            MaterialRow{ "Forsworn", { 33.0f, 0.20f, 25.0f } },
            MaterialRow{ "MS02Forsworn", { 33.0f, 0.20f, 25.0f } },
            MaterialRow{ "Dragonscale", { 55.0f, 0.50f, 40.0f } },
            // couro e leves
            MaterialRow{ "Leather", { 46.0f, 0.50f, 30.0f } },
            MaterialRow{ "Studded", { 46.0f, 0.45f, 35.0f } },
            MaterialRow{ "Hunter", { 51.0f, 0.50f, 30.0f } },
            MaterialRow{ "ThievesGuild", { 36.0f, 0.55f, 25.0f } },
            MaterialRow{ "ThievesGuildLeader", { 41.0f, 0.55f, 25.0f } },
            MaterialRow{ "Penitus", { 46.0f, 0.50f, 30.0f } },
            MaterialRow{ "ImperialLight", { 36.0f, 0.40f, 30.0f } },
            MaterialRow{ "ImperialStudded", { 41.0f, 0.45f, 35.0f } },
            MaterialRow{ "Scaled", { 41.0f, 0.45f, 40.0f } },
            MaterialRow{ "Elven", { 28.0f, 0.40f, 35.0f } },
            MaterialRow{ "ElvenGilded", { 28.0f, 0.40f, 35.0f } },
            MaterialRow{ "Glass", { 22.0f, 0.50f, 35.0f } },
            MaterialRow{ "Vampire", { 33.0f, 0.50f, 25.0f } },
            MaterialRow{ "MoragTong", { 28.0f, 0.45f, 25.0f } },
            MaterialRow{ "ChitinLight", { 28.0f, 0.50f, 35.0f } },
            MaterialRow{ "BonemoldLight", { 33.0f, 0.50f, 50.0f } },
            MaterialRow{ "StalhrimLight", { 36.0f, 0.60f, 40.0f } },
            MaterialRow{ "NordicLight", { 44.0f, 0.55f, 40.0f } },
            MaterialRow{ "OrcishLight", { 33.0f, 0.45f, 40.0f } },
            MaterialRow{ "Falmer", { 28.0f, 0.40f, 40.0f } },
            // pesadas
            MaterialRow{ "Iron", { 22.0f, 0.40f, 70.0f } },
            MaterialRow{ "IronBanded", { 26.0f, 0.45f, 75.0f } },
            MaterialRow{ "Steel", { 26.0f, 0.45f, 75.0f } },
            MaterialRow{ "SteelPlate", { 29.0f, 0.55f, 80.0f } },
            MaterialRow{ "ImperialHeavy", { 29.0f, 0.50f, 75.0f } },
            MaterialRow{ "Blades", { 36.0f, 0.50f, 55.0f } },
            MaterialRow{ "Orcish", { 29.0f, 0.50f, 80.0f } },
            MaterialRow{ "Dwarven", { 22.0f, 0.60f, 90.0f } },
            MaterialRow{ "Ebony", { 29.0f, 0.60f, 85.0f } },
            MaterialRow{ "Daedric", { 33.0f, 0.65f, 95.0f } },
            MaterialRow{ "Dragonplate", { 48.0f, 0.60f, 85.0f } },
            MaterialRow{ "Dawnguard", { 41.0f, 0.50f, 70.0f } },
            MaterialRow{ "FalmerHardened", { 33.0f, 0.45f, 55.0f } },
            MaterialRow{ "ChitinHeavy", { 31.0f, 0.55f, 55.0f } },
            MaterialRow{ "BonemoldHeavy", { 36.0f, 0.55f, 60.0f } },
            MaterialRow{ "StalhrimHeavy", { 41.0f, 0.60f, 75.0f } },
            MaterialRow{ "NordicHeavy", { 51.0f, 0.60f, 70.0f } },
        };

        // Material de mod que nao esta na tabela: a familia pelo nome.
        // A primeira que casar vence, por isso as mais especificas antes.
        struct FamilyRow
        {
            std::string_view needle;
            MaterialValues values;
        };

        constexpr std::array kFamilies{
            FamilyRow{ "fur", { 64.0f, 0.40f, 40.0f } },
            FamilyRow{ "pelt", { 64.0f, 0.40f, 40.0f } },
            FamilyRow{ "hide", { 64.0f, 0.40f, 40.0f } },
            FamilyRow{ "wool", { 55.0f, 0.30f, 30.0f } },
            FamilyRow{ "bear", { 70.0f, 0.45f, 45.0f } },
            FamilyRow{ "wolf", { 58.0f, 0.40f, 38.0f } },
            FamilyRow{ "leather", { 46.0f, 0.50f, 30.0f } },
            FamilyRow{ "cloth", { 18.0f, 0.20f, 10.0f } },
            FamilyRow{ "silk", { 15.0f, 0.15f, 8.0f } },
            FamilyRow{ "plate", { 29.0f, 0.55f, 80.0f } },
            FamilyRow{ "steel", { 26.0f, 0.45f, 75.0f } },
            FamilyRow{ "iron", { 22.0f, 0.40f, 70.0f } },
            FamilyRow{ "chain", { 22.0f, 0.30f, 60.0f } },
            FamilyRow{ "mail", { 22.0f, 0.30f, 60.0f } },
            FamilyRow{ "light", { 36.0f, 0.40f, 30.0f } },
            FamilyRow{ "heavy", { 26.0f, 0.45f, 75.0f } },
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

        std::optional<MaterialValues> BuiltinMaterial(std::string_view name)
        {
            for (const auto& row : kMaterials) {
                if (row.name == name) {
                    return row.values;
                }
            }
            const std::string lowered = Lower(name);
            for (const auto& row : kFamilies) {
                if (lowered.find(row.needle) != std::string::npos) {
                    return row.values;
                }
            }
            return std::nullopt;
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

        constexpr std::array kZones{ Zone::Head, Zone::Body, Zone::Hands, Zone::Feet };

        bool UpperAscii(char c) { return c >= 'A' && c <= 'Z'; }
        bool LowerAscii(char c) { return c >= 'a' && c <= 'z'; }
        bool AlphaAscii(char c) { return UpperAscii(c) || LowerAscii(c); }

        char FoldPathChar(char c)
        {
            if (c == '\\') {
                return '/';
            }
            return UpperAscii(c) ? static_cast<char>(c - 'A' + 'a') : c;
        }

        bool EqualFolded(std::string_view source, std::string_view lower)
        {
            return std::ranges::equal(source, lower, {}, FoldPathChar);
        }

        bool IsCloakWord(std::string_view word)
        {
            return EqualFolded(word, "cloak") || EqualFolded(word, "cape");
        }

        bool HasCloakToken(std::string_view text)
        {
            // Split at punctuation, digits and CamelCase boundaries, including
            // the last capital of an acronym (LWCloak). Stormcloak is one word.
            std::size_t begin = 0;
            for (std::size_t i = 0; i < text.size(); ++i) {
                if (!AlphaAscii(text[i])) {
                    if (IsCloakWord(text.substr(begin, i - begin))) {
                        return true;
                    }
                    begin = i + 1;
                } else if (i > begin && UpperAscii(text[i]) &&
                    (LowerAscii(text[i - 1]) || (i + 1 < text.size() && LowerAscii(text[i + 1])))) {
                    if (IsCloakWord(text.substr(begin, i - begin))) {
                        return true;
                    }
                    begin = i;
                }
            }
            return IsCloakWord(text.substr(begin));
        }

        bool IsCloakModel(std::string_view path)
        {
            const auto file_begin = path.find_last_of("/\\");
            const auto basename = file_begin == std::string_view::npos ? path : path.substr(file_begin + 1);
            if (basename.size() <= 4 || !EqualFolded(basename.substr(basename.size() - 4), ".nif")) {
                return false;
            }
            // These two ARMO world-model directories cover the measured sets
            // even where the runtime provides no EditorID for an armor form.
            if (EqualFolded(path.substr(0, 7), "meshes/")) {
                path.remove_prefix(7);
            }
            constexpr std::string_view cloaks = "clothes/cloaksofskyrim/";
            constexpr std::string_view capes = "clothes/volscloaks/";
            return EqualFolded(path.substr(0, cloaks.size()), cloaks) ||
                   EqualFolded(path.substr(0, capes.size()), capes) ||
                   HasCloakToken(basename.substr(0, basename.size() - 4));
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
            ClothingSource source = ClothingSource::Inferred;
        };

        Resolved ResolvePiece(const ClothingPiece& piece, const MapperParams& params)
        {
            if (piece.personal && piece.personal->material != ClothingMaterial::Automatic) {
                const auto material = piece.personal->material;
                return { material == ClothingMaterial::Custom ? piece.personal->custom : ClothingPreset(material),
                    Layer::Material, ClothingSource::Personal };
            }
            for (const auto& keyword : piece.keyword_editor_ids) {
                const auto name = MaterialNameFromKeyword(keyword);
                if (!name) {
                    continue;
                }
                if (const auto found = Overrides().find(*name); found != Overrides().end()) {
                    return { found->second, Layer::Material, ClothingSource::SharedMaterial };
                }
                if (const auto values = BuiltinMaterial(*name)) {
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
        return BuiltinMaterial(material_name);
    }

    MaterialValues ClothingPreset(ClothingMaterial material)
    {
        switch (material) {
        case ClothingMaterial::Cloth: return BuiltinMaterial("cloth").value();
        case ClothingMaterial::Wool: return BuiltinMaterial("wool").value();
        case ClothingMaterial::Fur: return BuiltinMaterial("Hide").value();
        case ClothingMaterial::WaxedCloth: {
            auto values = BuiltinMaterial("cloth").value();
            values.sealing = BuiltinMaterial("Leather")->sealing;
            return values;
        }
        default: return {};
        }
    }

    void SetMaterialOverride(std::string_view material_name, const MaterialValues& values)
    {
        Overrides()[std::string(material_name)] = values;
    }

    void ClearMaterialOverrides()
    {
        Overrides().clear();
    }

    bool IsCloakAccessory(std::uint32_t slots)
    {
        return slots != 0 && std::ranges::none_of(kZones, [slots](Zone zone) {
            return (slots & ZoneMask(zone)) != 0;
        });
    }

    bool IsOuterCloak(const ClothingPiece& piece, std::string_view editor_id,
        std::string_view male_world_model, std::string_view female_world_model)
    {
        if (!IsCloakAccessory(piece.slot_mask)) {
            return false;
        }
        if (std::ranges::find(piece.keyword_editor_ids, "LongwinterCloak") != piece.keyword_editor_ids.end()) {
            return true;
        }
        return (piece.slot_mask & Slot::kCloakSlot) != 0 &&
            (HasCloakToken(editor_id) || IsCloakModel(male_world_model) || IsCloakModel(female_world_model));
    }

    bool UsesCloakLayer(const ClothingPiece& piece)
    {
        if (piece.personal && piece.personal->cloak != ClothingCloak::Automatic) {
            return piece.personal->cloak == ClothingCloak::Yes && IsCloakAccessory(piece.slot_mask);
        }
        return piece.outer_cloak;
    }

    std::vector<std::size_t> SelectWornClothing(const std::vector<ClothingPiece>& worn)
    {
        std::vector<InventoryArmor> listed;
        listed.reserve(worn.size());
        for (const auto& piece : worn) {
            listed.push_back({ piece.slot_mask, true, UsesCloakLayer(piece) });
        }
        return WornOnePass(listed);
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
        float torso_sealing = 0.0f;
        for (const Zone zone : kZones) {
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
            if (zone == Zone::Body) {
                torso_sealing = values.sealing;
            }
        }

        std::optional<std::size_t> cloak;
        for (std::size_t i = 0; i < pieces.size(); ++i) {
            if (!UsesCloakLayer(pieces[i]) || covers_any[i] || pieces[i].slot_mask == 0) {
                continue;
            }
            const auto& values = resolved[i].values;
            if (!cloak || values.insulation > resolved[*cloak].values.insulation ||
                (values.insulation == resolved[*cloak].values.insulation && values.sealing > resolved[*cloak].values.sealing)) {
                cloak = i;
            }
        }
        if (cloak) {
            const auto& values = resolved[*cloak].values;
            const float weight = 0.5f * params.peso_corpo;
            const float insulation = weight * values.insulation;
            const float sealing = weight * (1.0f - std::clamp(torso_sealing, 0.0f, 1.0f)) * values.sealing;
            totals.insulation += insulation;
            totals.sealing += sealing;
            if (pieces[*cloak].personal && pieces[*cloak].personal->material != ClothingMaterial::Automatic) {
                totals.volume += weight * values.volume;
            }
            totals.outer_cloak = CloakContribution{ *cloak, insulation, sealing };
            covers_any[*cloak] = true; // diagnostic counts include the selected layer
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

    std::array<bool, 4> CoveredZones(const std::vector<ClothingPiece>& pieces)
    {
        std::array<bool, 4> out{};
        for (std::size_t i = 0; i < 4; ++i) {
            for (const auto& piece : pieces) {
                if ((piece.slot_mask & ZoneMask(kZones[i])) != 0) {
                    out[i] = true;
                    break;
                }
            }
        }
        return out;
    }

    PieceReading ReadPiece(const ClothingPiece& piece, const MapperParams& params)
    {
        PieceReading out;
        const auto resolved = ResolvePiece(piece, params);
        out.values = resolved.values;
        out.source = piece.personal ? ClothingSource::Personal : resolved.source;
        for (const Zone zone : kZones) {
            if ((piece.slot_mask & ZoneMask(zone)) != 0) {
                out.covers = true;
            }
        }
        return out;
    }

    bool CanHangClothing(const ClothingPiece& piece, const MapperParams& params)
    {
        if (UsesCloakLayer(piece)) {
            return true;
        }
        const auto reading = ReadPiece(piece, params);
        return reading.covers && (piece.armor_class == ArmorClass::Heavy ||
            reading.values.insulation >= ClothingPreset(ClothingMaterial::Wool).insulation);
    }
}
