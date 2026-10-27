#include "Runtime/Reader.h"

#include "Mapper/HeatSeed.h"
#include "Mapper/WornArmor.h"
#include "Runtime/Camp.h"
#include "Runtime/Magic.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <unordered_set>

namespace Longwinter::Runtime
{
    namespace
    {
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

        // Fracao de neve de uma lista de tempos, ponderada pela chance.
        // Devolve false se a lista esta vazia ou sem chance nenhuma. A lista
        // entra por referencia NAO-const: o iterador const do BSSimpleList
        // da v6.7.1 nao compila (BSSimpleList.h:301, C2440).
        bool SnowShare(RE::BSSimpleList<RE::WeatherType*>& list, float& total_chance, float& snow_chance)
        {
            bool any = false;
            for (RE::WeatherType* entry : list) {
                if (!entry || !entry->weather) {
                    continue;
                }
                const float chance = static_cast<float>(entry->chance);
                total_chance += chance;
                if (entry->weather->data.flags.any(RE::TESWeather::WeatherDataFlag::kSnow)) {
                    snow_chance += chance;
                }
                any = true;
            }
            return any;
        }

        Mapper::ClothingPiece PieceOf(const RE::TESObjectARMO* armor)
        {
            const auto* biped = static_cast<const RE::BGSBipedObjectForm*>(armor);
            Mapper::ClothingPiece piece;
            piece.keyword_editor_ids = KeywordIds(static_cast<const RE::BGSKeywordForm*>(armor));
            piece.slot_mask = static_cast<std::uint32_t>(biped->GetSlotMask().underlying());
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

        const char* FileOf(const RE::TESForm* form)
        {
            if (!form) {
                return "?";
            }
            const RE::TESFile* file = form->GetFile(0);
            return file ? file->GetFilename().data() : "(runtime)";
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
            _seed[id] = entry.tier;
            ++resolved;
        }
        spdlog::info("HeatSeed: {} resolved, {} missing, of {} seed entries.", resolved, missing, Mapper::HeatSeed().size());
    }

    void Reader::ResolvePerks()
    {
        _perk_survival_tenacity = _perk_survival_sealing = _perk_survival_warm_sip = nullptr;
        _perk_camping_hearth = _perk_camping_rest = _perk_camping_conjure = nullptr;
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler) {
            spdlog::warn("CSF perks: TESDataHandler unavailable.");
            return;
        }
        static constexpr const char* kCsf = "Longwinter_CSF.esp";
        _perk_survival_tenacity = handler->LookupForm<RE::BGSPerk>(0x810, kCsf);
        _perk_survival_sealing = handler->LookupForm<RE::BGSPerk>(0x811, kCsf);
        _perk_survival_warm_sip = handler->LookupForm<RE::BGSPerk>(0x812, kCsf);
        _perk_camping_hearth = handler->LookupForm<RE::BGSPerk>(0x813, kCsf);
        _perk_camping_rest = handler->LookupForm<RE::BGSPerk>(0x814, kCsf);
        _perk_camping_conjure = handler->LookupForm<RE::BGSPerk>(0x815, kCsf);
        int resolved = 0;
        for (RE::BGSPerk* p : { _perk_survival_tenacity, _perk_survival_sealing, _perk_survival_warm_sip,
                                _perk_camping_hearth, _perk_camping_rest, _perk_camping_conjure }) {
            if (p) {
                ++resolved;
            }
        }
        if (resolved == 0) {
            spdlog::info("CSF perks: 0 resolved - Longwinter_CSF.esp not in the load order (expected when the module is off).");
        } else {
            spdlog::info("CSF perks: {} resolved of 6.", resolved);
        }
    }

    Reader::Share Reader::RegionSnowShare(RE::TESObjectCELL* cell)
    {
        const RE::FormID key = cell->GetFormID();
        if (const auto it = _region_share_cache.find(key); it != _region_share_cache.end()) {
            return it->second;
        }

        // D042: cada lista de tempo com o seu cabecalho RDAT; quem decide
        // entre prioridade e soma e o Mapper, que roda no banco.
        std::vector<Mapper::RegionWeatherList> lists;
        if (RE::TESRegionList* regions = cell->GetRegionList(false)) {
            for (RE::TESRegion* region : *regions) {
                if (!region || !region->dataList) {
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
                    SnowShare(weather->weatherTypes, list.total_chance, list.snow_chance);
                    lists.push_back(list);
                }
            }
        }
        const Share share = Mapper::CombineRegionWeather(lists);
        _region_share_cache[key] = share;
        return share;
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
        }

        if (RE::Sky* sky = RE::Sky::GetSingleton()) {
            if (sky->currentClimate) {
                float total = 0.0f;
                float snow = 0.0f;
                SnowShare(sky->currentClimate->weatherList, total, snow);
                if (total > 0.0f) {
                    out.has_climate_weather = true;
                    out.climate_snow_share = snow / total;
                }
            }
            if (const RE::TESWeather* weather = sky->currentWeather) {
                out.weather_snow = weather->data.flags.any(RE::TESWeather::WeatherDataFlag::kSnow);
                out.weather_rain = weather->data.flags.any(RE::TESWeather::WeatherDataFlag::kRainy);
                out.weather_pleasant = weather->data.flags.any(RE::TESWeather::WeatherDataFlag::kPleasant);
                out.weather_wind_speed = static_cast<float>(weather->data.windSpeed) / 255.0f;
            }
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

    void Reader::ReadClothing(RE::Actor* actor, std::vector<Mapper::ClothingPiece>& out)
    {
        // Uma peca que cobre varios slots volta uma vez por slot; guarda so
        // a primeira aparicao.
        std::unordered_set<const RE::TESObjectARMO*> seen;
        for (std::uint32_t bit = 0; bit < 32; ++bit) {
            const auto slot = static_cast<RE::BGSBipedObjectForm::BipedObjectSlot>(1u << bit);
            const RE::TESObjectARMO* armor = actor->GetWornArmor(slot);
            if (!armor || !seen.insert(armor).second) {
                continue;
            }

            out.push_back(PieceOf(armor));
        }
    }

    void Reader::ReadClothingOnce(RE::Actor* actor, std::vector<Mapper::ClothingPiece>& out)
    {
        // a_noInit = true: without it the read initialises the inventory of an
        // actor that has none yet - a write into the save, caused by a read.
        // Uninitialised, the map holds only the base container, nothing worn.
        const auto inventory = actor->GetInventory([](RE::TESBoundObject& object) { return object.IsArmor(); }, true);
        std::vector<const RE::TESObjectARMO*> armors;
        std::vector<Mapper::InventoryArmor> listed;
        armors.reserve(inventory.size());
        listed.reserve(inventory.size());
        // The map's order is the order the per-slot lookup walks.
        for (const auto& [item, data] : inventory) {
            const auto& [count, entry] = data;
            const auto* armor = item ? item->As<RE::TESObjectARMO>() : nullptr;
            if (!armor) {
                continue;
            }
            const auto* biped = static_cast<const RE::BGSBipedObjectForm*>(armor);
            armors.push_back(armor);
            listed.push_back({ static_cast<std::uint32_t>(biped->GetSlotMask().underlying()), count > 0 && entry && entry->IsWorn() });
        }
        for (const std::size_t index : Mapper::WornOnePass(listed)) {
            out.push_back(PieceOf(armors[index]));
        }
    }

    void Reader::ReadHeat(RE::Actor* actor, const Mapper::MapperParams& params, std::vector<Mapper::NearbyHeat>& out,
        std::vector<Mapper::NearbyShelter>& shelters, std::vector<Mapper::PlacedPiece>& camp_pieces,
        std::vector<Mapper::ConjuredPiece>& conjured, float& campfire_distance)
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
        if (!tes || (_seed.empty() && placed.empty())) {
            return;
        }
        // O raio do descanso e o do acampamento; o do calor e o de busca. Uma
        // varredura so, no maior dos dois, e cada lista filtra pelo seu - com
        // os dois em 15 m (o padrao), o calor e o abrigo leem o mesmo de antes.
        const float heat_radius = params.raio_busca_metros * Mapper::kUnitsPerMeter;
        const float radius = (std::max)(heat_radius, params.acampamento_raio_metros * Mapper::kUnitsPerMeter);
        const RE::FormID campfire = Camp::CampfireBase();
        const RE::NiPoint3 origin = actor->GetPosition();
        tes->ForEachReferenceInRange(actor, radius, [&](RE::TESObjectREFR* ref) {
            if (!ref || ref->IsDisabled()) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            const RE::TESBoundObject* base = ref->GetBaseObject();
            if (!base) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            const RE::FormID id = base->GetFormID();
            const float distance = origin.GetDistance(ref->GetPosition());
            if (const auto piece = placed.find(id); piece != placed.end()) {
                camp_pieces.push_back({ piece->second, distance });
            } else if (const auto spell = conjured_bases.find(id); spell != conjured_bases.end()) {
                conjured.push_back({ spell->second, distance });
            }
            if (campfire != 0 && id == campfire && (campfire_distance < 0.0f || distance < campfire_distance)) {
                campfire_distance = distance;
            }
            if (distance > heat_radius) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            const auto it = _seed.find(id);
            if (it != _seed.end()) {
                out.push_back({ it->second, distance });
            } else if (const auto tent = tents.find(id); tent != tents.end()) {
                shelters.push_back({ tent->second, distance });
            }
            return RE::BSContainer::ForEachResult::kContinue;
        });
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
                it != _seed.end() ? Mapper::ToString(it->second) : "-");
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

    // One body for both harvests, so the player and every other actor are
    // read the same way in everything but the clothing.
    template <bool kOnePassClothing>
    Mapper::Harvest Reader::HarvestWith(RE::Actor* actor, const Mapper::MapperParams& params)
    {
        Mapper::Harvest harvest;
        ReadCell(actor, harvest.cell);
        if constexpr (kOnePassClothing) {
            ReadClothingOnce(actor, harvest.clothing);
        } else {
            ReadClothing(actor, harvest.clothing);
        }
        ReadHeat(actor, params, harvest.heat, harvest.shelters, harvest.camp_pieces, harvest.conjured,
            harvest.campfire_distance_units);
        harvest.magic = Magic::ReadActive(actor);
        // Fase 8 (D136(a)): perks - so se o modulo CSF estiver ligado.
        if (params.csf_ligado) {
            if (_perk_survival_tenacity && actor->HasPerk(_perk_survival_tenacity)) {
                harvest.perk.insulation += params.perk_survival_tenacity;
            }
            if (_perk_survival_sealing && actor->HasPerk(_perk_survival_sealing)) {
                harvest.perk.sealing += params.perk_survival_sealing;
            }
            if (_perk_survival_warm_sip && actor->HasPerk(_perk_survival_warm_sip)) {
                harvest.perk.hot_drink += params.perk_survival_warm_sip;
            }
            if (_perk_camping_hearth && actor->HasPerk(_perk_camping_hearth)) {
                harvest.perk.insulation += params.perk_camping_hearth;
            }
            if (_perk_camping_rest && actor->HasPerk(_perk_camping_rest)) {
                harvest.perk.sealing += params.perk_camping_rest;
            }
            if (_perk_camping_conjure && actor->HasPerk(_perk_camping_conjure)) {
                harvest.perk.magic += params.perk_camping_conjure;
            }
        }

        if (RE::ActorState* state = actor->AsActorState()) {
            harvest.activity.sprinting = state->IsSprinting();
            harvest.activity.running = state->IsRunning();
            harvest.activity.swimming = state->IsSwimming();
            harvest.is_swimming = state->IsSwimming();
        }
        harvest.activity.in_combat = actor->IsInCombat();
        // --- Fase 10 Etapa C: agua pontual + saida interior (MINIMO) ---
        // Agua: TESObjectCELL::GetWaterHeight(pos,out) pontual. kHasWater flag
        // ja lido via ParentCell; IsSwimming acima e o fallback. Sem amostragem.
        // Saida: TESObjectDOOR + ExtraTeleport/DoorTeleportData (RE/E/ExtraTeleport.h)
        // filtrado por ForEachReferenceInRange + kTeleport (TESObjectCELL.h:202).
        // ADIADO: estrada (sem reader), sombra havok (sunny_day existente cobre).
        {
            if (RE::TESObjectCELL* cell = actor->GetParentCell()) {
                harvest.has_water_flag = cell->cellFlags.all(RE::TESObjectCELL::Flag::kHasWater);
                const RE::NiPoint3 pos = actor->GetPosition();
                float wh = 0.0f;
                if (cell->GetWaterHeight(pos, wh) && std::isfinite(wh)) {
                    harvest.water_height = wh;
                    // pontual: ha lamina sob os pes se agua >= pes (margem ~20cm)
                    harvest.near_water = (wh + 20.0f >= pos.z) || harvest.is_swimming;
                } else {
                    harvest.near_water = harvest.is_swimming;
                }
                // Saida interior: so se interior; varre REFRs proximos filtrando DOOR+kTeleport
                if (harvest.cell.interior) {
                    if (auto* tes = RE::TES::GetSingleton()) {
                        float best = -1.0f;
                        const float r = 30.0f * 70.0f; // 30 m fixo (MEDIDO B: 0.02-0.1 ms)
                        tes->ForEachReferenceInRange(actor, r, [&](RE::TESObjectREFR* ref) {
                            if (!ref) {
                                return RE::BSContainer::ForEachResult::kContinue;
                            }
                            RE::TESBoundObject* base = ref->GetBaseObject();
                            if (!base || base->GetFormType() != RE::FormType::Door) {
                                return RE::BSContainer::ForEachResult::kContinue;
                            }
                            if (!ref->extraList.HasType(RE::ExtraDataType::kTeleport)) {
                                return RE::BSContainer::ForEachResult::kContinue;
                            }
                            const float d = pos.GetDistance(ref->GetPosition()) / 70.0f;
                            if (best < 0.0f || d < best) {
                                best = d;
                            }
                            return RE::BSContainer::ForEachResult::kContinue;
                        });
                        if (best >= 0.0f) {
                            harvest.near_exit = true;
                            harvest.nearest_exit_distance_m = best;
                        }
                    }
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
