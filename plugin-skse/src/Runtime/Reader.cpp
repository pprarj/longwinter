#include "Runtime/Reader.h"

#include "Mapper/CampPluginIds.inc"
#include "Mapper/CampPlan.h"
#include "Mapper/Clothing.h"
#include "Mapper/HeatSeed.h"
#include "Mapper/Weather.h"
#include "Mapper/WornArmor.h"
#include "Runtime/Camp.h"
#include "Runtime/Config.h"
#include "Runtime/Magic.h"
#include "Runtime/NaturalHeat.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <string_view>

namespace Longwinter::Runtime
{
    namespace
    {
        // D192: snow and ice on the ground around `at` - the share of land
        // samples whose texture material is snow or ice: the spot itself and
        // two rings of eight (about a quarter cell and three quarters of a
        // cell out, inside the loaded grid). A sample with no land texture
        // (water, no land, a cell not loaded) does not count either way.
        void SampleGroundSnow(const RE::NiPoint3& at, Mapper::CellSnapshot& out)
        {
            const auto* tes = RE::TES::GetSingleton();
            if (!tes || !std::isfinite(at.x) || !std::isfinite(at.y)) {
                return;
            }
            constexpr float kRings[2] = { 1024.0f, 3072.0f };
            constexpr float kDiagonal = 0.70710678f;
            constexpr float kDirections[8][2] = { { 1.0f, 0.0f }, { kDiagonal, kDiagonal }, { 0.0f, 1.0f }, { -kDiagonal, kDiagonal },
                { -1.0f, 0.0f }, { -kDiagonal, -kDiagonal }, { 0.0f, -1.0f }, { kDiagonal, -kDiagonal } };
            int valid = 0;
            int snowy = 0;
            const auto sample = [&](float x, float y) {
                const RE::NiPoint3 point{ x, y, at.z };
                const RE::TESLandTexture* texture = tes->GetLandTexture(point);
                if (!texture || !texture->materialType) {
                    return;
                }
                ++valid;
                switch (texture->materialType->materialID) {
                case RE::MATERIAL_ID::kSnow:
                case RE::MATERIAL_ID::kSnowStairs:
                case RE::MATERIAL_ID::kIce:
                case RE::MATERIAL_ID::kIceForm:
                    ++snowy;
                    break;
                default:
                    break;
                }
            };
            sample(at.x, at.y);
            for (const float radius : kRings) {
                for (const auto& d : kDirections) {
                    sample(at.x + d[0] * radius, at.y + d[1] * radius);
                }
            }
            out.ground_samples = valid;
            if (valid > 0) {
                out.has_ground_snow = true;
                out.ground_snow = static_cast<float>(snowy) / static_cast<float>(valid);
            }
        }

        // D194: the open sea around `at`, over the same seventeen points as
        // the snowy ground. A point is sea when its land lies under the water
        // of its cell, and that water is the worldspace's own (no water type
        // of its own in the cell) at the worldspace's own height - a river,
        // a marsh or a lake carries its own water or height. A point with no
        // land height read (a cell not loaded) does not count either way.
        void SampleColdSea(const RE::NiPoint3& at, Mapper::CellSnapshot& out, const Mapper::NaturalHeatCatalog& natural_heat)
        {
            auto* tes = RE::TES::GetSingleton();
            if (!tes || !std::isfinite(at.x) || !std::isfinite(at.y)) {
                return;
            }
            constexpr float kRings[2] = { 1024.0f, 3072.0f };
            constexpr float kDiagonal = 0.70710678f;
            constexpr float kDirections[8][2] = { { 1.0f, 0.0f }, { kDiagonal, kDiagonal }, { 0.0f, 1.0f }, { -kDiagonal, kDiagonal },
                { -1.0f, 0.0f }, { -kDiagonal, -kDiagonal }, { 0.0f, -1.0f }, { kDiagonal, -kDiagonal } };
            int valid = 0;
            int sea = 0;
            const auto sample = [&](float x, float y) {
                RE::NiPoint3 point{ x, y, at.z };
                RE::TESObjectCELL* cell = tes->GetCell(point);
                if (!cell || !cell->IsExteriorCell()) {
                    return;
                }
                float land = 0.0f;
                if (!tes->GetLandHeight(point, land) || !std::isfinite(land)) {
                    return;
                }
                ++valid;
                const RE::TESWorldSpace* world = cell->GetRuntimeData().worldSpace;
                if (!world || !cell->cellFlags.all(RE::TESObjectCELL::Flag::kHasWater)) {
                    return;
                }
                float water = 0.0f;
                if (!cell->GetWaterHeight(point, water) || !std::isfinite(water)) {
                    return;
                }
                if (land >= water || std::fabs(water - world->GetDefaultWaterHeight()) > 1.0f) {
                    return;
                }
                const auto* own = cell->extraList.GetByType<RE::ExtraCellWaterType>();
                if (own && own->water && own->water != world->worldWater) {
                    return;
                }
                if (world->worldWater && natural_heat.IsLavaWater(world->worldWater->GetFormID())) {
                    return;
                }
                ++sea;
            };
            sample(at.x, at.y);
            for (const float radius : kRings) {
                for (const auto& d : kDirections) {
                    sample(at.x + d[0] * radius, at.y + d[1] * radius);
                }
            }
            out.sea_samples = valid;
            if (valid > 0) {
                out.has_sea = true;
                out.sea_share = static_cast<float>(sea) / static_cast<float>(valid);
            }
        }

        // D194: a model under Landscape\Ice\ (with or without the meshes\
        // prefix, either slash, any case).
        bool UnderIceFolder(const char* model)
        {
            if (!model) {
                return false;
            }
            const auto lower = [](char c) {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                return c == '/' ? '\\' : c;
            };
            const auto starts = [&](std::string_view path, std::string_view head) {
                if (path.size() < head.size()) {
                    return false;
                }
                for (std::size_t i = 0; i < head.size(); ++i) {
                    if (lower(path[i]) != head[i]) {
                        return false;
                    }
                }
                return true;
            };
            std::string_view path(model);
            if (starts(path, "meshes\\")) {
                path.remove_prefix(7);
            }
            return starts(path, "landscape\\ice\\");
        }

        std::vector<std::string> KeywordIds(const RE::BGSKeywordForm* form)
        {
            std::vector<std::string> ids;
            if (!form || !form->keywords) {
                return ids;
            }
            ids.reserve(form->numKeywords);
            for (std::uint32_t i = 0; i < form->numKeywords; ++i) {
                const RE::BGSKeyword* keyword = form->keywords[i];
                if (!keyword) {
                    continue;
                }
                const char* id = keyword->GetFormEditorID();
                if (id && *id) {
                    ids.emplace_back(id);
                }
            }
            return ids;
        }

        // Only region lists use live global weights. Climate fallback keeps
        // its fixed chances. BSSimpleList's const iterator in this CommonLib
        // revision does not compile for WeatherType pointers.
        void SnowShare(RE::BSSimpleList<RE::WeatherType*>& list, float& total_chance, float& snow_chance,
            RegionWeatherCacheEntry* region = nullptr, RE::FormID region_id = 0)
        {
            for (RE::WeatherType* entry : list) {
                if (!entry || !entry->weather) {
                    continue;
                }
                const float* global = region && entry->global ? &entry->global->value : nullptr;
                const float chance = Mapper::RegionWeatherWeight(entry->chance,
                    global ? std::optional{ *global } : std::nullopt);
                if (global) {
                    region->globals.push_back({ region_id, global, chance });
                }
                total_chance += chance;
                if (entry->weather->data.flags.any(RE::TESWeather::WeatherDataFlag::kSnow)) {
                    snow_chance += chance;
                }
            }
        }

        Mapper::ClothingPiece PieceOf(const RE::TESObjectARMO* armor)
        {
            const auto* biped = static_cast<const RE::BGSBipedObjectForm*>(armor);
            Mapper::ClothingPiece piece;
            piece.keyword_editor_ids = KeywordIds(static_cast<const RE::BGSKeywordForm*>(armor));
            piece.slot_mask = static_cast<std::uint32_t>(biped->GetSlotMask().underlying());
            if ((piece.slot_mask & Mapper::Slot::kCloakSlot) != 0 && Mapper::IsCloakAccessory(piece.slot_mask)) {
                const auto view = [](const char* value) -> std::string_view { return value ? value : ""; };
                const auto* models = static_cast<const RE::TESBipedModelForm*>(armor)->worldModels;
                piece.outer_cloak = Mapper::IsOuterCloak(piece, view(armor->GetFormEditorID()),
                    view(models[RE::TESBipedModelForm::Sexes::kMale].GetModel()),
                    view(models[RE::TESBipedModelForm::Sexes::kFemale].GetModel()));
            } else {
                piece.outer_cloak = Mapper::IsOuterCloak(piece);
            }
            if (const char* name = armor->GetName(); name && *name) {
                piece.name = name; // Fase 13 (D255): the Status page lists it
            }
            switch (biped->GetArmorType()) {
            case RE::BGSBipedObjectForm::ArmorType::kLightArmor:
                piece.armor_class = Mapper::ArmorClass::Light;
                break;
            case RE::BGSBipedObjectForm::ArmorType::kHeavyArmor:
                piece.armor_class = Mapper::ArmorClass::Heavy;
                break;
            case RE::BGSBipedObjectForm::ArmorType::kClothing:
                piece.armor_class = Mapper::ArmorClass::Clothing;
                break;
            default:
                piece.armor_class = Mapper::ArmorClass::Unknown;
                break;
            }
            return piece;
        }

        std::optional<Mapper::ClothingKey> ClothingKeyOf(const RE::TESObjectARMO* armor)
        {
            const auto* file = armor->GetFile(0);
            if (!file || (armor->GetFormID() >> 24) == 0xFF) {
                return std::nullopt;
            }
            return Mapper::MakeClothingKey(file->GetFilename(), armor->GetLocalFormID(), file->IsLight());
        }

        const RE::TESObjectARMO* FindClothing(const Mapper::ClothingKey& key)
        {
            auto* handler = RE::TESDataHandler::GetSingleton();
            const auto* file = handler ? handler->LookupModByName(key.plugin) : nullptr;
            if (!file || !Mapper::MakeClothingKey(file->GetFilename(), key.local_id, file->IsLight())) {
                return nullptr;
            }
            const auto* armor = handler->LookupForm<RE::TESObjectARMO>(key.local_id, file->GetFilename());
            return armor && ClothingKeyOf(armor) == key ? armor : nullptr;
        }

        const char* FileOf(const RE::TESForm* form)
        {
            if (!form) {
                return "?";
            }
            const RE::TESFile* file = form->GetFile(0);
            return file ? file->GetFilename().data() : "(runtime)";
        }

        // D179: one weather record as Mapper::ReadPrecipitation reads it.
        Mapper::WeatherSample SampleWeather(const RE::TESWeather* a_weather)
        {
            Mapper::WeatherSample s;
            if (!a_weather) {
                return s;
            }
            s.present = true;
            s.form_id = a_weather->GetFormID();
            s.flags = a_weather->data.flags.underlying();
            s.begin_fade_in = static_cast<float>(a_weather->data.precipitationBeginFadeIn) / 255.0f;
            s.end_fade_out = static_cast<float>(a_weather->data.precipitationEndFadeOut) / 255.0f;
            if (RE::BGSShaderParticleGeometryData* particles = a_weather->precipitationData) {
                using DataID = RE::BGSShaderParticleGeometryData::DataID;
                s.has_particles = true;
                if (particles->GetRuntimeData().data.size() > static_cast<std::uint32_t>(DataID::kParticleDensity)) {
                    s.particle_rain = particles->GetSettingValue(DataID::kParticleType).i ==
                                      static_cast<std::uint32_t>(RE::BGSShaderParticleGeometryData::ParticleType::kRain);
                    s.particle_density = particles->GetSettingValue(DataID::kParticleDensity).f;
                }
            }
            return s;
        }
    }

    Reader& Reader::Get()
    {
        static Reader instance;
        return instance;
    }

    void Reader::ResolveHeatSeed()
    {
        _seed.clear();
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler) {
            spdlog::error("HeatSeed: TESDataHandler unavailable - no heat source will be seen.");
            return;
        }

        int resolved = 0;
        int missing = 0;
        for (const auto& entry : Mapper::HeatSeed()) {
            const RE::FormID id = handler->LookupFormID(entry.local_form_id, entry.plugin);
            if (id == 0) {
                ++missing;
                spdlog::warn("HeatSeed: {:06X} {} ({}) not found in the load order.",
                    entry.local_form_id, entry.plugin, entry.editor_id);
                continue;
            }
            _seed[id] = { entry.tier, entry.warms_hands };
            ++resolved;
        }
        spdlog::info("HeatSeed: {} resolved, {} missing, of {} seed entries.", resolved, missing, Mapper::HeatSeed().size());
        // Fase 12 A (D238): our own lit campfire burns as the vanilla one it
        // copies does (Large); the unlit one is no heat source.
        if (const RE::FormID own = handler->LookupFormID(LW_CAMPFIRE_LIT, LW_CORE_PLUGIN_NAME); own != 0) {
            _seed[own] = { Mapper::HeatTier::Large, true };
            spdlog::info("HeatSeed: own lit campfire {:08X} as Large.", own);
        } else {
            spdlog::warn("HeatSeed: own lit campfire {:03X} not found in {}.", LW_CAMPFIRE_LIT, LW_CORE_PLUGIN_NAME);
        }
    }

    void Reader::ResolvePerks()
    {
        _perk_survival_tenacity = _perk_survival_sealing = _perk_survival_warm_sip = nullptr;
        _perk_camping_hearth = _perk_camping_rest = _perk_camping_conjure = nullptr;
        _perk_rainwise = _perk_trail_cook = _perk_dry_gear = _perk_seasoned_rest = nullptr;
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler) {
            spdlog::warn("CSF perks: TESDataHandler unavailable.");
            return;
        }
        static constexpr const char* kCsf = LW_CSF_PLUGIN_NAME;
        _perk_survival_tenacity = handler->LookupForm<RE::BGSPerk>(LW_PERK_SURVIVALTENACITY, kCsf);
        _perk_survival_sealing = handler->LookupForm<RE::BGSPerk>(LW_PERK_SURVIVALSEALING, kCsf);
        _perk_survival_warm_sip = handler->LookupForm<RE::BGSPerk>(LW_PERK_SURVIVALWARMSIP, kCsf);
        _perk_camping_hearth = handler->LookupForm<RE::BGSPerk>(LW_PERK_CAMPINGHEARTH, kCsf);
        _perk_camping_rest = handler->LookupForm<RE::BGSPerk>(LW_PERK_CAMPINGREST, kCsf);
        _perk_camping_conjure = handler->LookupForm<RE::BGSPerk>(LW_PERK_CAMPINGCONJURE, kCsf);
        _perk_rainwise = handler->LookupForm<RE::BGSPerk>(LW_PERK_SURVIVALRAINWISE, kCsf);
        _perk_trail_cook = handler->LookupForm<RE::BGSPerk>(LW_PERK_SURVIVALTRAILCOOK, kCsf);
        _perk_dry_gear = handler->LookupForm<RE::BGSPerk>(LW_PERK_CAMPINGDRYGEAR, kCsf);
        _perk_seasoned_rest = handler->LookupForm<RE::BGSPerk>(LW_PERK_CAMPINGSEASONEDREST, kCsf);
        struct Named
        {
            const char* name;
            std::uint32_t local;
            RE::BGSPerk* perk;
        };
        const Named all[] = {
            { "SurvivalTenacity", LW_PERK_SURVIVALTENACITY, _perk_survival_tenacity },
            { "SurvivalSealing", LW_PERK_SURVIVALSEALING, _perk_survival_sealing },
            { "SurvivalWarmSip", LW_PERK_SURVIVALWARMSIP, _perk_survival_warm_sip },
            { "CampingHearth", LW_PERK_CAMPINGHEARTH, _perk_camping_hearth },
            { "CampingRest", LW_PERK_CAMPINGREST, _perk_camping_rest },
            { "CampingConjure", LW_PERK_CAMPINGCONJURE, _perk_camping_conjure },
            { "Rainwise", LW_PERK_SURVIVALRAINWISE, _perk_rainwise },
            { "TrailCook", LW_PERK_SURVIVALTRAILCOOK, _perk_trail_cook },
            { "DryGear", LW_PERK_CAMPINGDRYGEAR, _perk_dry_gear },
            { "SeasonedRest", LW_PERK_CAMPINGSEASONEDREST, _perk_seasoned_rest },
        };
        int resolved = 0;
        for (const Named& p : all) {
            resolved += p.perk ? 1 : 0;
        }
        constexpr int total = static_cast<int>(std::size(all));
        if (resolved == 0) {
            spdlog::info("CSF perks: 0 resolved - {} not in the load order (expected when the module is off).", kCsf);
        } else if (resolved < total) {
            // The plugin is there but some perk is not: a stale or edited
            // plugin. Not the "module off" case, so it is a warning.
            for (const Named& p : all) {
                if (!p.perk) {
                    spdlog::warn("CSF perks: {} (0x{:03X}) missing in {}.", p.name, p.local, kCsf);
                }
            }
            spdlog::warn("CSF perks: {} resolved of {} - partial resolution, the missing ones never apply.", resolved, total);
        } else {
            spdlog::info("CSF perks: {} resolved of {}.", resolved, total);
        }
    }

    Reader::Share Reader::RegionSnowShare(RE::TESObjectCELL* cell)
    {
        const RE::FormID key = cell->GetFormID();
        const auto cached = _region_share_cache.find(key);
        std::optional<std::uint32_t> changed_region;
        if (cached != _region_share_cache.end()) {
            changed_region = cached->second.ChangedRegion();
            if (!changed_region) {
                return cached->second.share;
            }
        }

        RegionWeatherCacheEntry next;
        // D042: cada lista de tempo com o seu cabecalho RDAT; quem decide
        // entre prioridade e soma e o Mapper, que roda no banco.
        std::vector<Mapper::RegionWeatherList> lists;
        if (RE::TESRegionList* regions = cell->GetRegionList(false)) {
            for (RE::TESRegion* region : *regions) {
                if (!region) {
                    continue;
                }
                if (std::ranges::find(_volcanic_regions, region) != _volcanic_regions.end()) {
                    lists.push_back(Mapper::RegionWeatherList{ .volcanic = true });
                }
                if (!region->dataList) {
                    continue;
                }
                for (RE::TESRegionData* data : region->dataList->regionDataList) {
                    if (!data || data->GetType() != RE::TESRegionData::Type::kWeather) {
                        continue;
                    }
                    auto* weather = static_cast<RE::TESRegionDataWeather*>(data);
                    Mapper::RegionWeatherList list;
                    list.override_flag = data->dataHeader.flags.any(RE::TESRegionData::DataHeader::Flag::kOverride);
                    list.priority = data->dataHeader.priority;
                    SnowShare(weather->weatherTypes, list.total_chance, list.snow_chance, &next, region->GetFormID());
                    lists.push_back(list);
                }
            }
        }
        const Share share = Mapper::CombineRegionWeather(lists);
        if (changed_region && Config::Get().Debug().dump_tick) {
            const auto* calendar = RE::Calendar::GetSingleton();
            const int month = calendar ? static_cast<int>(calendar->GetMonth()) : -1;
            spdlog::info("REGION_WEATHER cell={:08X} region={:08X} month={} snow={:.6f}->{:.6f} has={}->{}",
                key, *changed_region, month, cached->second.share.snow, share.snow, cached->second.share.has, share.has);
        }
        next.share = share;
        _region_share_cache.insert_or_assign(key, std::move(next));
        return share;
    }

    void Reader::ResolveNaturalHeat()
    {
        _region_share_cache.clear();
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler) {
            return;
        }
        ReadNaturalHeatCatalog(*handler, _natural_heat);
        const auto& fires = _natural_heat.Fires();
        const auto before = _seed.size();
        _seed.insert(fires.begin(), fires.end());
        spdlog::info("NATURAL_HEAT fire bases added={} already known={}",
            _seed.size() - before, fires.size() - (_seed.size() - before));
        constexpr std::string_view master = "Skyrim.esm";
        _volcanic_regions = {handler->LookupForm<RE::TESRegion>(0x0C5854, master),
            handler->LookupForm<RE::TESRegion>(0x1046C7, master)};
        _volcanic_water = handler->LookupForm<RE::TESWaterForm>(0x0713C4, master);
        _hot_mines = {handler->LookupForm<RE::TESObjectCELL>(0x016200, master),
            handler->LookupForm<RE::TESObjectCELL>(0x0151F3, master),
            handler->LookupForm<RE::TESObjectCELL>(0x013901, master)};
        spdlog::info("Natural heat: volcanic regions {}/2, water {}/1, hot mine cells {}/3",
            std::ranges::count_if(_volcanic_regions, [](auto* region) { return region != nullptr; }),
            _volcanic_water ? 1 : 0,
            std::ranges::count_if(_hot_mines, [](auto* cell) { return cell && cell->IsInteriorCell(); }));
    }

    void Reader::ResolveIceBases()
    {
        _ice_bases.clear();
        _ice_cache.clear();
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler) {
            return;
        }
        for (RE::TESObjectSTAT* stat : handler->GetFormArray<RE::TESObjectSTAT>()) {
            if (stat && UnderIceFolder(stat->GetModel())) {
                _ice_bases.insert(stat->GetFormID());
            }
        }
        spdlog::info("ICE bases={} (statics under Landscape\\Ice\\)", _ice_bases.size());
    }

    void Reader::CountFloatingIce(RE::Actor* actor, const Mapper::MapperParams& params, Mapper::CellSnapshot& out)
    {
        auto* tes = RE::TES::GetSingleton();
        RE::TESObjectCELL* cell = actor ? actor->GetParentCell() : nullptr;
        if (!tes || !cell || !cell->IsExteriorCell()) {
            return;
        }
        out.has_floating_ice = true;
        out.floating_ice = 0;
        if (_ice_bases.empty()) {
            return;
        }
        const RE::NiPoint3 at = actor->GetPosition();
        const RE::TESWorldSpace* world = cell->GetRuntimeData().worldSpace;
        const auto square = [](float v) {
            return static_cast<std::uint64_t>(static_cast<std::uint32_t>(static_cast<std::int32_t>(std::floor(v / 1024.0f))) & 0xFFFFFu);
        };
        const std::uint64_t key = (static_cast<std::uint64_t>(world ? world->GetFormID() : 0u) << 40) | (square(at.x) << 20) | square(at.y);
        if (const auto it = _ice_cache.find(key); it != _ice_cache.end()) {
            out.floating_ice = it->second;
            return;
        }
        const float radius = (std::max)(0.0f, params.gelo_flutuante_raio_metros) * Mapper::kUnitsPerMeter;
        int count = 0;
        if (radius > 0.0f) {
            // D206: the count belongs to the square, not to where the actor
            // stood when it first entered it - counted from the square's
            // centre (the scan reaches half a diagonal further). Before, two
            // visits to one spot could read 20 or 22 pieces, and the place
            // stepped by 2.66 between ticks standing still.
            const float cx = (std::floor(at.x / 1024.0f) + 0.5f) * 1024.0f;
            const float cy = (std::floor(at.y / 1024.0f) + 0.5f) * 1024.0f;
            const float reach = radius + 1024.0f * 0.70710678f;
            const float r2 = radius * radius;
            tes->ForEachReferenceInRange(actor, reach, [&](RE::TESObjectREFR* ref) {
                if (!ref || ref->IsDisabled()) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const RE::TESBoundObject* base = ref->GetBaseObject();
                if (!base || !_ice_bases.contains(base->GetFormID())) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const RE::NiPoint3 p = ref->GetPosition();
                const float dx = p.x - cx;
                const float dy = p.y - cy;
                if (dx * dx + dy * dy <= r2) {
                    ++count;
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
        }
        if (_ice_cache.size() > 4096) {
            _ice_cache.clear();
        }
        _ice_cache[key] = count;
        out.floating_ice = count;
    }

    void Reader::ReadCell(RE::Actor* actor, Mapper::CellSnapshot& out)
    {
        RE::TESObjectCELL* cell = actor->GetParentCell();
        if (!cell) {
            return; // degenerado: fica o snapshot neutro
        }
        out.cell_id = cell->GetFormID();
        out.interior = cell->IsInteriorCell();

        if (out.interior) {
            out.hot_mine = std::ranges::find(_hot_mines, cell) != _hot_mines.end();
            // Cadeia de Location: a propria primeiro, depois as maes.
            int guard = 0;
            for (RE::BGSLocation* location = cell->GetLocation(); location && guard < 16; location = location->parentLoc, ++guard) {
                out.location_chain.push_back(KeywordIds(location));
            }
            if (RE::BGSLightingTemplate* lighting = cell->GetRuntimeData().lightingTemplate) {
                out.has_lighting_template = true;
                out.ambient_r = lighting->data.ambient.red;
                out.ambient_g = lighting->data.ambient.green;
                out.ambient_b = lighting->data.ambient.blue;
            }
        } else {
            const Share region = RegionSnowShare(cell);
            out.has_region_weather = region.has;
            out.region_snow_share = region.snow;
            out.region_override = region.from_override;
            out.volcanic_region = region.volcanic;
            if (cell->cellFlags.all(RE::TESObjectCELL::Flag::kHasWater)) {
                const auto* water = cell->extraList.GetByType<RE::ExtraCellWaterType>();
                if (water && water->water) {
                    out.water_type_id = water->water->GetFormID();
                    out.volcanic_water = region.volcanic && water->water == _volcanic_water;
                }
            }
            SampleGroundSnow(actor->GetPosition(), out);
            SampleColdSea(actor->GetPosition(), out, _natural_heat);
        }

        RE::Sky* sky = RE::Sky::GetSingleton();
        if (sky) {
            if (sky->currentClimate) {
                float total = 0.0f;
                float snow = 0.0f;
                SnowShare(sky->currentClimate->weatherList, total, snow);
                if (total > 0.0f) {
                    out.has_climate_weather = true;
                    out.climate_snow_share = snow / total;
                }
            }
            // D179: the classification flag alone missed every rain of the
            // 11-13 run; the particles and the transition count too.
            const auto current = SampleWeather(sky->currentWeather);
            const auto last = SampleWeather(sky->lastWeather);
            const float pct = sky->currentWeatherPct;
            const auto fall = Mapper::ReadPrecipitation(current, last, pct);
            out.weather_snow = fall.snow;
            out.weather_rain = fall.rain;
            out.weather_pleasant = fall.pleasant;
            out.weather_now = current;
            out.weather_last = last;
            out.weather_pct = std::isfinite(pct) ? pct : -1.0f;
            out.weather_fall = fall.source;
            if (const RE::TESWeather* weather = sky->currentWeather) {
                out.weather_wind_speed = static_cast<float>(weather->data.windSpeed) / 255.0f;
            }
        }

        if (!out.interior && _natural_heat.HasProfiles()) {
            std::vector<std::uint32_t> region_ids;
            auto* regions = _natural_heat.HasRegionProfiles() ? cell->GetRegionList(false) : nullptr;
            if (regions) {
                for (const auto* region : *regions) {
                    if (region) {
                        region_ids.push_back(region->GetFormID());
                    }
                }
            }
            const auto* world = cell->GetRuntimeData().worldSpace;
            const auto* climate = sky ? sky->currentClimate : nullptr;
            out.regional_warmth = _natural_heat.Profile(region_ids, world ? world->GetFormID() : 0,
                climate ? climate->GetFormID() : 0);
        }
        if (RE::Calendar* calendar = RE::Calendar::GetSingleton()) {
            const float hour = calendar->GetHour();
            out.game_hour = std::isfinite(hour) ? std::fmod(std::fmax(hour, 0.0f), 24.0f) : 12.0f;
        }
        // Y do mundo para agua geografica: Dawnstar/Winterhold sao +40k/+60k, Falkreath -15k
        if (auto* data = cell->GetCoordinates()) {
            out.world_y = data->worldY;
        } else if (RE::TESWorldSpace* ws = cell->GetRuntimeData().worldSpace) {
            // interior ou celula sem XCLC - deixa 0 (sul)
            (void)ws;
        }
    }

    void Reader::ReadClothing(RE::Actor* actor, std::vector<Mapper::ClothingPiece>& out, bool no_init)
    {
        auto worn = ReadWornClothing(actor, no_init);
        for (const std::size_t index : Mapper::SelectWornClothing(worn)) {
            out.push_back(std::move(worn[index]));
        }
    }

    bool Reader::ClothingAvailable(const Mapper::ClothingKey& key)
    {
        return FindClothing(key) != nullptr;
    }

    std::vector<Mapper::ClothingPiece> Reader::ReadWornClothing(RE::Actor* actor, bool no_init, bool for_editor)
    {
        // a_noInit = true: without it the read initialises the inventory of an
        // actor that has none yet - a write into the save, caused by a read.
        // Uninitialised, the map holds only the base container, nothing worn.
        const auto inventory = actor->GetInventory([](RE::TESBoundObject& object) { return object.IsArmor(); }, no_init);
        std::vector<Mapper::ClothingPiece> worn;
        const bool use_personal = actor == RE::PlayerCharacter::GetSingleton() &&
            (for_editor || !Config::Get().Clothing().empty());
        // The map's order is the order the per-slot lookup walks.
        for (const auto& [item, data] : inventory) {
            const auto& [count, entry] = data;
            const auto* armor = item ? item->As<RE::TESObjectARMO>() : nullptr;
            if (!armor || count <= 0 || !entry || !entry->IsWorn()) {
                continue;
            }
            worn.push_back(ReadClothingPiece(armor, use_personal));
        }
        return worn;
    }

    Mapper::ClothingPiece Reader::ReadClothingPiece(const RE::TESObjectARMO* armor, bool use_personal)
    {
        auto piece = PieceOf(armor);
        if (use_personal) {
            if (const auto key = ClothingKeyOf(armor); key && FindClothing(*key) == armor) {
                piece.key = key;
                const auto& profiles = Config::Get().Clothing();
                if (const auto profile = profiles.find(*key); profile != profiles.end()) {
                    piece.personal = profile->second;
                }
            }
        }
        return piece;
    }

    void Reader::ResolveExternalColdTents()
    {
        _external_cold_tents.clear();
        _external_fires.clear();
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler) {
            return;
        }
        struct Option
        {
            const char* path;
            std::string_view plugin;
            RE::FormType tent_type;
            RE::FormType fire_type;
            Mapper::ExternalCamp camp;
        };
        constexpr Option options[] = {
            { "Data/SKSE/Plugins/Longwinter/ColdTents/Campfire.txt", "Campfire.esm",
                RE::FormType::Static, RE::FormType::Activator, Mapper::ExternalCamp::Campfire },
            { "Data/SKSE/Plugins/Longwinter/ColdTents/Wayfarer.txt", "Wayfarer - A Convenient Camping Framework.esp",
                RE::FormType::Activator, RE::FormType::MovableStatic, Mapper::ExternalCamp::Wayfarer }
        };
        for (const auto& option : options) {
            std::ifstream catalogue(option.path);
            if (!catalogue) {
                continue;
            }
            const bool regular = handler->LookupLoadedModByName(option.plugin) != nullptr;
            const bool light = handler->LookupLoadedLightModByName(option.plugin) != nullptr;
            if (!regular && !light) {
                spdlog::info("COLD_TENT optional catalogue skipped: plugin {} not loaded", option.plugin);
                continue;
            }
            auto tents = Mapper::ReadExternalTents(catalogue, true);
            if (!tents) {
                spdlog::warn("COLD_TENT invalid catalogue: {}", option.path);
                continue;
            }
            std::size_t resolved = 0;
            for (auto& tent : *tents) {
                const auto* base = !light || tent.local_id <= 0xFFF
                    ? handler->LookupForm(tent.local_id, option.plugin) : nullptr;
                if (base && base->GetFormType() == option.tent_type && !base->IsDeleted()) {
                    resolved += _external_cold_tents.try_emplace(base->GetFormID(),
                        ExternalTentBase{ std::move(tent), option.plugin }).second;
                }
            }
            spdlog::info("COLD_TENT {} resolved {}/{} mounted shell bases", option.plugin, resolved, tents->size());
            const auto fire_bases = Mapper::ExternalFireBases(option.camp, resolved);
            std::size_t fires_resolved = 0;
            for (const auto& fire : fire_bases) {
                const auto* base = !light || fire.local_id <= 0xFFF
                    ? handler->LookupForm(fire.local_id, option.plugin) : nullptr;
                if (base && base->GetFormType() == option.fire_type && !base->IsDeleted()) {
                    fires_resolved += _external_fires.try_emplace(base->GetFormID(),
                        ExternalFireType{ option.camp, fire.tier }).second;
                }
            }
            if (!fire_bases.empty()) {
                spdlog::info("EXTERNAL_FIRE {} resolved {}/{} burning bases", option.plugin, fires_resolved, fire_bases.size());
            }
        }
    }

    Mapper::Shelter Reader::ReadExternalColdTent(RE::Actor* actor, bool exterior)
    {
        const ExternalTentBase* best = nullptr;
        RE::FormID best_ref = 0;
        if (exterior && !_external_cold_tents.empty()) {
            if (auto* tes = RE::TES::GetSingleton()) {
                const auto origin = actor->GetPosition();
                // Covers the measured meshes even if enlarged well beyond
                // the original 1x. Shares no sampling radius with heat sources.
                tes->ForEachReferenceInRange(actor, 1600.0f, [&](RE::TESObjectREFR* ref) {
                    constexpr auto advance = RE::BSContainer::ForEachResult::kContinue;
                    if (!ref) {
                        return advance;
                    }
                    const auto* base = ref->GetBaseObject();
                    const auto it = base ? _external_cold_tents.find(base->GetFormID()) : _external_cold_tents.end();
                    if (it == _external_cold_tents.end() ||
                        !Mapper::ExternalCampRefIsLive(ref->IsDynamicForm(), ref->Is3DLoaded(), ref->IsDisabled(),
                            ref->IsDeleted() || ref->IsMarkedForDeletion())) {
                        return advance;
                    }
                    const auto& item = it->second;
                    const auto& shelter = item.tent.shelter;
                    if (best && !Mapper::PreferExternalTent(shelter, best->tent.shelter) &&
                        (Mapper::PreferExternalTent(best->tent.shelter, shelter) || ref->GetFormID() >= best_ref)) {
                        return advance;
                    }
                    RE::NiMatrix3 local;
                    local.EulerAnglesToAxesZXY(ref->GetAngle());
                    const Mapper::TentAxes axes{ {
                        { local.entry[0][0], local.entry[0][1], local.entry[0][2] },
                        { local.entry[1][0], local.entry[1][1], local.entry[1][2] },
                        { local.entry[2][0], local.entry[2][1], local.entry[2][2] }
                    } };
                    const auto delta = origin - ref->GetPosition();
                    if (Mapper::InsideExternalTent(item.tent, { delta.x, delta.y, delta.z }, axes, ref->GetScale())) {
                        best = &item;
                        best_ref = ref->GetFormID();
                    }
                    return advance;
                });
            }
        }
        if (actor == RE::PlayerCharacter::GetSingleton() && _last_external_tent != best_ref) {
            if (_last_external_tent) {
                spdlog::info("COLD_TENT exit ref={:08X}", _last_external_tent);
            }
            if (best) {
                spdlog::info("COLD_TENT enter plugin={} base={:06X} ref={:08X}",
                    best->plugin, best->tent.local_id, best_ref);
            }
            _last_external_tent = best_ref;
        }
        return best ? best->tent.shelter : Mapper::Shelter{};
    }

    void Reader::ReadHeat(RE::Actor* actor, const Mapper::MapperParams& params, std::vector<Mapper::NearbyHeat>& out,
        std::vector<Mapper::NearbyHeat>& external_fires,
        std::vector<Mapper::NearbyShelter>& shelters, std::vector<Mapper::PlacedPiece>& camp_pieces,
        std::vector<Mapper::ConjuredPiece>& conjured, float& campfire_distance,
        std::optional<Mapper::GreaterCanvasHeat>& greater_canvas, bool& lesser_canvas,
        std::optional<Mapper::LavaSource>& lava)
    {
        // Uma varredura so para calor, abrigo e acampamento (Fases 3a e 3b): a
        // peca montada e achada pelo base form, que e do Longwinter_Core.esp -
        // tenda vanilla ou de bandido nunca casa. Sem semente de calor, o
        // abrigo ainda conta.
        auto* tes = RE::TES::GetSingleton();
        const auto& tents = Camp::TentBases();
        const auto& placed = Camp::PlacedLocals();
        // Fase 5: the conjured tents, by their own bases (D099). They also
        // shelter, through `tents`; this list is only for the rest (D101).
        const auto& conjured_bases = Camp::ConjuredBases();
        if (!tes) {
            return;
        }
        // O raio do descanso e o do acampamento; o do calor e o de busca. Uma
        // varredura so, no maior dos dois, e cada lista filtra pelo seu - com
        // os dois em 15 m (o padrao), o calor e o abrigo leem o mesmo de antes.
        const float heat_radius = params.raio_busca_metros * Mapper::kUnitsPerMeter;
        const bool lava_on = params.calor_lava > 0.0f;
        if (_seed.empty() && placed.empty() && _external_fires.empty() && !(lava_on && _natural_heat.HasLavaObjects())) {
            return;
        }
        const auto greater_field = Mapper::ConjuredBarrierOf(Mapper::ShelterGrade::Especial);
        const float field_search = std::hypot(greater_field.Radius(), greater_field.Height())
            + std::abs(Mapper::OwnTentArtCenterUnits({ Mapper::ShelterGrade::Especial, Mapper::ShelterMaterial::Encerada,
                Mapper::TentModel::Conjurado }));
        const float radius = (std::max)({ heat_radius, params.acampamento_raio_metros * Mapper::kUnitsPerMeter, field_search });
        const RE::FormID campfire = Camp::CampfireBase();
        const RE::FormID own_lit = Camp::OwnLitCampfireBase(); // Fase 12 A: our lit fire is a campfire too
        const auto* greater_fire = Camp::GreaterCampfire();
        const RE::NiPoint3 origin = actor->GetPosition();
        std::optional<RE::NiPoint3> lined_entrance;
        float lined_coverage = 0.0f;
        std::optional<std::size_t> greater_heat;
        std::vector<std::pair<RE::NiPoint3, std::size_t>> fires;
        std::vector<Mapper::ExternalFire> burning;
        tes->ForEachReferenceInRange(actor, radius, [&](RE::TESObjectREFR* ref) {
            if (!ref || ref->IsDisabled() || ref->IsDeleted() || ref->IsMarkedForDeletion()) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            const RE::TESBoundObject* base = ref->GetBaseObject();
            if (!base) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            const RE::FormID id = base->GetFormID();
            float distance = origin.GetDistance(ref->GetPosition());
            if (const auto own = tents.find(id); own != tents.end() && Mapper::OwnTentArtCenterUnits(own->second) != 0.0f) {
                // Fase 12 F (D349): the large own tent is measured from its camp
                // point, off the ref at its entrance.
                const RE::NiPoint3 at = ref->GetPosition();
                auto shell = own->second;
                shell.original_size = ref->GetScale() > 0.90f;
                const auto center = Mapper::TentCenterFromRef(at.x, at.y, ref->data.angle.z, shell, ref->data.angle.x);
                distance = origin.GetDistance(RE::NiPoint3(center.x, center.y, at.z));
            }
            if (const auto piece = placed.find(id); piece != placed.end()) {
                camp_pieces.push_back({ piece->second, distance });
            } else if (const auto spell = conjured_bases.find(id); spell != conjured_bases.end()) {
                conjured.push_back({ spell->second, distance });
                if (const auto tent = tents.find(id); tent != tents.end()) {
                    const auto at = ref->GetPosition();
                    const auto center = Mapper::TentCenterFromRef(at.x, at.y, ref->GetAngleZ(), tent->second, ref->GetAngleX());
                    const auto field = Camp::ConjuredFieldAt(spell->second, ref);
                    if (field && spell->second == Mapper::ConjuredShelter::Menor) {
                        const auto delta = origin - field->ground;
                        const float cs = std::cos(field->heading), sn = std::sin(field->heading);
                        if (Mapper::InsideLesserField(delta.x * cs - delta.y * sn, delta.x * sn + delta.y * cs, delta.z)) {
                            // The measured wall already validated this point.
                            const float radius = Mapper::ConjuredBarrierOf(tent->second.grade).Radius();
                            const auto shell_delta = origin - at;
                            lesser_canvas = Mapper::UnderLesserCanvas(shell_delta.x, shell_delta.y, shell_delta.z,
                                ref->GetAngleZ(), ref->GetScale());
                            shelters.push_back({ tent->second, (std::min)(std::hypot(delta.x, delta.y), radius) });
                        }
                    } else if (field && Mapper::WithinConjuredHeight(tent->second.grade, origin.z - field->ground.z)) {
                        shelters.push_back({ tent->second, std::hypot(origin.x - center.x, origin.y - center.y) });
                        if (spell->second == Mapper::ConjuredShelter::Maior) {
                            const float yaw = ref->GetAngleZ();
                            const float dx = origin.x - center.x;
                            const float dy = origin.y - center.y;
                            const float across = dx * std::cos(yaw) - dy * std::sin(yaw);
                            const float along = dx * std::sin(yaw) + dy * std::cos(yaw);
                            const float height = origin.z - field->ground.z;
                            greater_canvas = Mapper::GreaterCanvasHeat{ across, along, height,
                                Mapper::GreaterCanvasCoverage(across, along, height) };
                        }
                    }
                }
                return RE::BSContainer::ForEachResult::kContinue;
            }
            const bool fire = (campfire != 0 && id == campfire) || (own_lit != 0 && id == own_lit);
            if (fire && (campfire_distance < 0.0f || distance < campfire_distance)) {
                campfire_distance = distance;
            }
            if (distance > heat_radius) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            if (lava_on && _natural_heat.IsLavaObject(id) && ref->Is3DLoaded() &&
                !ref->IsDeleted() && !ref->IsMarkedForDeletion()) {
                Mapper::ConsiderLava(lava, id, distance, heat_radius);
                return RE::BSContainer::ForEachResult::kContinue;
            }
            if (const auto found = _external_fires.find(id); found != _external_fires.end()) {
                if (Mapper::ExternalCampRefIsLive(ref->IsDynamicForm(), ref->Is3DLoaded(), ref->IsDisabled(),
                    ref->IsDeleted() || ref->IsMarkedForDeletion())) {
                    const auto at = ref->GetPosition();
                    Mapper::AddExternalFire(burning, { found->second.camp, ref->GetFormID(), { at.x, at.y, at.z },
                        Mapper::NearbyHeat{ found->second.tier, distance } });
                }
                return RE::BSContainer::ForEachResult::kContinue;
            }
            const auto it = _seed.find(id);
            if (it != _seed.end()) {
                if (ref == greater_fire && fire) {
                    greater_heat = out.size();
                }
                if (own_lit != 0 && id == own_lit) {
                    fires.emplace_back(ref->GetPosition(), out.size());
                }
                auto& heat = out.emplace_back(Mapper::NearbyHeat{ it->second.tier, distance });
                heat.own_lit_fire = own_lit != 0 && id == own_lit && ref != greater_fire && ref->IsDynamicForm() &&
                    !ref->IsDeleted() && !ref->IsMarkedForDeletion();
                if (it->second.warms_hands && !ref->IsDeleted() && !ref->IsMarkedForDeletion()) {
                    heat.hand_warming_fire = Mapper::HandWarmingFire{ ref->GetFormID(), id, distance };
                }
            } else if (const auto tent = tents.find(id); tent != tents.end()) {
                auto shelter = tent->second;
                shelter.original_size = ref->GetScale() > 0.90f;
                if (shelter.model == Mapper::TentModel::Proprio && shelter.material == Mapper::ShelterMaterial::Forrada
                    && (shelter.grade == Mapper::ShelterGrade::Especial || shelter.grade == Mapper::ShelterGrade::Avancada)) {
                    const auto at = ref->GetPosition();
                    const float angle = ref->GetAngleZ() - Mapper::TentArtTurn(shelter.model);
                    const auto center = Mapper::TentCenterFromRef(at.x, at.y, ref->GetAngleZ(), shelter);
                    const float dx = origin.x - center.x;
                    const float dy = origin.y - center.y;
                    const float across = dx * std::cos(angle) - dy * std::sin(angle);
                    const float along = dx * std::sin(angle) + dy * std::cos(angle);
                    const float scale = shelter.original_size ? 1.0f : Mapper::OwnShellScale(shelter.grade);
                    const float coverage = Mapper::LinedCanvasCoverage(shelter.grade, across / scale, along / scale, origin.z - at.z);
                    if (shelter.grade == Mapper::ShelterGrade::Especial
                        && (std::abs(across) > 365.0f * scale || along < -325.0f * scale || along > 345.0f * scale || std::abs(origin.z - at.z) > 150.0f)) {
                        return RE::BSContainer::ForEachResult::kContinue;
                    }
                    if (coverage > lined_coverage) {
                        const auto local = placed.find(id);
                        const auto* entry = local != placed.end() ? Mapper::FindCampPlaced(local->second) : nullptr;
                        const float entrance = angle + (entry ? entry->entrance_degrees : 0.0f) * 0.01745329252f;
                        const auto front = Mapper::PlaceCampfire(entrance, shelter, params);
                        lined_entrance = RE::NiPoint3(center.x + front.dx, center.y + front.dy, at.z);
                        lined_coverage = coverage;
                    }
                    if (shelter.grade == Mapper::ShelterGrade::Especial) {
                        distance = (std::min)(distance, Mapper::ShelterRadiusMeters(shelter, params) * Mapper::kUnitsPerMeter);
                    }
                }
                shelters.push_back({ shelter, distance });
            }
            return RE::BSContainer::ForEachResult::kContinue;
        });
        external_fires.reserve(burning.size());
        for (const auto& fire : burning) {
            external_fires.push_back(fire.heat);
        }
        if (greater_canvas && greater_heat) {
            auto& heat = out[*greater_heat];
            greater_canvas->fire_units = heat.distance_units;
            greater_canvas->effective_units = Mapper::GreaterFireDistance(heat.distance_units, greater_canvas->cover);
            heat.distance_units = greater_canvas->effective_units;
        }
        if (lined_entrance && !(greater_canvas && greater_heat && greater_canvas->cover > 0.0f)) {
            const auto entrance_distance = [&lined_entrance](const auto& fire) {
                return fire.first.GetDistance(*lined_entrance);
            };
            const auto closest = std::ranges::min_element(fires, {}, entrance_distance);
            if (closest != fires.end() && entrance_distance(*closest) <= 2.0f * Mapper::kUnitsPerMeter) {
                auto& heat = out[closest->second];
                heat.distance_units = Mapper::LinedFireDistance(heat.distance_units, lined_coverage);
            }
        }
    }

    std::vector<RE::NiPoint3> Reader::HeatPositionsInCell(RE::TESObjectCELL* cell) const
    {
        std::vector<RE::NiPoint3> out;
        if (!cell) {
            return out;
        }
        const RE::FormID campfire = Camp::CampfireBase();
        cell->ForEachReference([&](RE::TESObjectREFR* ref) {
            if (!ref || ref->IsDisabled()) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            const RE::TESBoundObject* base = ref->GetBaseObject();
            if (!base) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            const RE::FormID id = base->GetFormID();
            if (_seed.contains(id) || (campfire != 0 && id == campfire)) {
                out.push_back(ref->GetPosition());
            }
            return RE::BSContainer::ForEachResult::kContinue;
        });
        return out;
    }

    void Reader::LogNearby(RE::Actor* actor, const Mapper::MapperParams& params)
    {
        auto* tes = RE::TES::GetSingleton();
        RE::TESObjectCELL* cell = actor->GetParentCell();
        if (!tes || !cell) {
            return;
        }
        const float radius = params.raio_busca_metros * Mapper::kUnitsPerMeter;
        const RE::NiPoint3 origin = actor->GetPosition();
        spdlog::info("NEARBY begin cell={:08X} radius_m={:.1f}", cell->GetFormID(), params.raio_busca_metros);
        int count = 0;
        tes->ForEachReferenceInRange(actor, radius, [&](RE::TESObjectREFR* ref) {
            if (!ref) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            const RE::TESBoundObject* base = ref->GetBaseObject();
            if (!base) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            const auto type = base->GetFormType();
            // So o que pode ser fonte de calor: movable/static, luz, ativador,
            // mobilia (forja, smelter) e o proprio Static.
            if (type != RE::FormType::Static && type != RE::FormType::MovableStatic && type != RE::FormType::Light
                && type != RE::FormType::Activator && type != RE::FormType::Furniture) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            const auto it = _seed.find(base->GetFormID());
            const char* editor_id = base->GetFormEditorID();
            spdlog::info("NEARBY ref={:08X} base={:08X} type={:02X} file={} edid={} dist_m={:.2f} disabled={:d} seed={}",
                ref->GetFormID(), base->GetFormID(), static_cast<std::uint32_t>(type), FileOf(base),
                (editor_id && *editor_id) ? editor_id : "-",
                origin.GetDistance(ref->GetPosition()) / Mapper::kUnitsPerMeter, ref->IsDisabled(),
                it != _seed.end() ? Mapper::ToString(it->second.tier) : "-");
            ++count;
            return RE::BSContainer::ForEachResult::kContinue;
        });
        spdlog::info("NEARBY end count={}", count);
    }

    Mapper::Harvest Reader::Harvest(RE::Actor* actor, const Mapper::MapperParams& params)
    {
        return HarvestWith<false>(actor, params);
    }

    Mapper::Harvest Reader::HarvestNpc(RE::Actor* actor, const Mapper::MapperParams& params)
    {
        return HarvestWith<true>(actor, params);
    }

    std::vector<std::string> Reader::RaceKeywordIds(RE::Actor* actor)
    {
        const RE::TESRace* race = actor ? actor->GetRace() : nullptr;
        return race ? KeywordIds(static_cast<const RE::BGSKeywordForm*>(race)) : std::vector<std::string>{};
    }

    template <bool kNoInventoryInit>
    Mapper::Harvest Reader::HarvestWith(RE::Actor* actor, const Mapper::MapperParams& params)
    {
        Mapper::Harvest harvest;
        harvest.is_player = actor == RE::PlayerCharacter::GetSingleton();
        ReadCell(actor, harvest.cell);
        if (!harvest.cell.interior) {
            CountFloatingIce(actor, params, harvest.cell);
        }
        ReadClothing(actor, harvest.clothing, kNoInventoryInit);
        if (params.calor_lava > 0.0f) {
            harvest.over_lava_water = SampleLavaWater(actor, _natural_heat,
                params.raio_busca_metros * Mapper::kUnitsPerMeter, harvest.lava);
        }
        ReadHeat(actor, params, harvest.heat, harvest.external_fires, harvest.shelters, harvest.camp_pieces, harvest.conjured,
            harvest.campfire_distance_units, harvest.greater_canvas, harvest.lesser_canvas, harvest.lava);
        if (!_external_cold_tents.empty()) {
            harvest.external_cold_tent = ReadExternalColdTent(actor, !harvest.cell.interior);
        }
        harvest.magic = Magic::ReadActive(actor, harvest.native_magic_recast);
        // Fase 8 (D136(a)): perks - so se o modulo CSF estiver ligado.
        if (params.csf_ligado) {
            if (_perk_survival_tenacity && actor->HasPerk(_perk_survival_tenacity)) {
                harvest.perk.tenacity = params.perk_survival_tenacity;
            }
            if (_perk_survival_sealing && actor->HasPerk(_perk_survival_sealing)) {
                harvest.perk.sealing = params.perk_survival_sealing;
            }
            if (_perk_survival_warm_sip && actor->HasPerk(_perk_survival_warm_sip)) {
                harvest.perk.warm_sip = params.perk_survival_warm_sip;
            }
            if (_perk_camping_hearth && actor->HasPerk(_perk_camping_hearth)) {
                harvest.perk.hearth = params.perk_camping_hearth;
            }
            if (_perk_camping_rest && actor->HasPerk(_perk_camping_rest)) {
                harvest.perk.rest = params.perk_camping_rest;
            }
            if (_perk_camping_conjure && actor->HasPerk(_perk_camping_conjure)) {
                harvest.perk.conjure = params.perk_camping_conjure;
            }
            if (harvest.is_player) {
                if (_perk_rainwise && actor->HasPerk(_perk_rainwise)) {
                    harvest.perk.rainwise = params.perk_rainwise;
                }
                if (_perk_trail_cook && actor->HasPerk(_perk_trail_cook)) {
                    harvest.perk.trail_cook = params.perk_trail_cook;
                }
                if (_perk_dry_gear && actor->HasPerk(_perk_dry_gear)) {
                    harvest.perk.dry_gear = params.perk_dry_gear;
                }
                if (_perk_seasoned_rest && actor->HasPerk(_perk_seasoned_rest)) {
                    harvest.perk.seasoned_rest = params.perk_seasoned_rest;
                }
            }
        }

        if (RE::ActorState* state = actor->AsActorState()) {
            harvest.activity.sprinting = state->IsSprinting();
            harvest.activity.running = state->IsRunning();
            harvest.activity.swimming = state->IsSwimming();
            harvest.is_swimming = state->IsSwimming();
        }
        harvest.activity.in_combat = actor->IsInCombat();
        // --- Fase 10 Etapa C: agua pontual ---
        // Agua: TESObjectCELL::GetWaterHeight(pos,out) pontual. kHasWater flag
        // ja lido via ParentCell; IsSwimming acima e o fallback. Sem amostragem.
        // A busca da porta de saida saiu: nada a consumia ate a 1.0 (D153).
        {
            if (RE::TESObjectCELL* cell = actor->GetParentCell()) {
                harvest.has_water_flag = cell->cellFlags.all(RE::TESObjectCELL::Flag::kHasWater);
                const RE::NiPoint3 pos = actor->GetPosition();
                harvest.pos_z = pos.z;
                float wh = 0.0f;
                if (cell->GetWaterHeight(pos, wh) && std::isfinite(wh)) {
                    harvest.water_height = wh;
                    // D184: the depth over the feet wets by band.
                    harvest.water_depth = (std::max)(0.0f, wh - pos.z);
                    // pontual: ha lamina sob os pes se a agua chega aos pes,
                    // com margem de 20 unidades (~0.29 m; 70 unidades = 1 m)
                    harvest.near_water = (wh + 20.0f >= pos.z) || harvest.is_swimming;
                } else {
                    harvest.near_water = harvest.is_swimming;
                }
            }
        }

        if (const RE::TESRace* race = actor->GetRace()) {
            const char* id = race->GetFormEditorID();
            harvest.race_editor_id = (id && *id) ? id : "";
            // Vampirismo comum pela keyword "Vampire" da raca (M7). Lida
            // pelo EditorID, sem Default Object: as racas vampiras vanilla
            // carregam a keyword, e isto nao precisa de simbolo novo.
            for (const std::string& keyword : KeywordIds(static_cast<const RE::BGSKeywordForm*>(race))) {
                if (keyword == "Vampire") {
                    harvest.has_vampire_keyword = true;
                    break;
                }
            }
        }
        return harvest;
    }
}
