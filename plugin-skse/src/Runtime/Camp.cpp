#include "Runtime/Camp.h"

#include "Mapper/CampPlan.h"
#include "Runtime/Config.h"
#include "Runtime/Reader.h"
#include "Runtime/Tick.h"

#include <array>
#include <cmath>
#include <format>
#include <limits>
#include <optional>
#include <unordered_set>
#include <vector>

namespace Longwinter::Runtime::Camp
{
    namespace
    {
#include "Mapper/CampPluginIds.inc"

        // Vanilla, Skyrim.esm: a lenha que o jogador ja conhece, e a fogueira
        // que a semente de calor ja reconhece como Large - posta assim, ela
        // aquece sem nada novo (HeatSeed.cpp).
        constexpr RE::FormID kFirewood01 = 0x06F993;
        constexpr RE::FormID kCampfireLandBurning = 0x035F47;

        struct Forms
        {
            bool ready = false;
            std::unordered_map<std::uint32_t, RE::TESBoundObject*> kit_by_local;
            std::unordered_map<std::uint32_t, RE::TESBoundObject*> placed_by_local;
            std::unordered_map<RE::FormID, std::uint32_t> kit_local_by_id;
            std::unordered_map<RE::FormID, std::uint32_t> placed_local_by_id;
            std::unordered_map<RE::FormID, Mapper::Shelter> tent_bases;
            RE::TESBoundObject* firewood = nullptr;
            RE::TESBoundObject* campfire = nullptr;
            RE::SpellItem* power_pitch = nullptr;
            RE::SpellItem* power_break = nullptr;
            std::string last_order;
            bool order_primed = false;

            // Fase 5: the conjured shelters, by kind (the index is the kind).
            struct Conjured
            {
                const Mapper::ConjuredShelterEntry* entry = nullptr;
                RE::TESBoundObject* tent = nullptr;
                RE::TESBoundObject* bed = nullptr;
                RE::TESGlobal* placed_at = nullptr;
                RE::TESGlobal* tent_ref = nullptr;
                RE::TESGlobal* bed_ref = nullptr;
                RE::TESGlobal* fire_ref = nullptr;
                bool ready = false;
            };
            std::array<Conjured, 2> conjured{};
            std::unordered_map<RE::FormID, Mapper::ConjuredShelter> conjured_bases;

            // Fase 10G (D155): the blueprint's ghost bases and colors.
            std::unordered_map<Mapper::ShelterGrade, RE::TESBoundObject*> ghost_tent;
            std::unordered_map<Mapper::StationKind, RE::TESBoundObject*> ghost_station;
            RE::TESBoundObject* ghost_campfire = nullptr;
            std::unordered_set<RE::FormID> ghost_bases;
            RE::TESEffectShader* shader_valid = nullptr;
            RE::TESEffectShader* shader_invalid = nullptr;
            bool ghosts_ready = false;

            // Fase 10G etapa C: the tent's bedroll (D173), the lesson (D175),
            // and the pitched tent's bases, which activation opens (D174).
            RE::TESBoundObject* camp_bed = nullptr;
            RE::TESGlobal* camp_taught = nullptr;
            std::unordered_set<RE::FormID> tent_activators;
        };

        // Fase 10G etapa C (D172): a kit used while the inventory pauses the
        // game waits here for the game to run; the lesson (D175) too.
        struct KitUse
        {
            std::uint32_t pending = 0;
            std::string source;
            bool teach_pending = false;
        };

        KitUse& KU()
        {
            static KitUse state;
            return state;
        }

        Forms& F()
        {
            static Forms forms;
            return forms;
        }

        std::string Describe(const std::vector<Mapper::MaterialScore>& scores)
        {
            if (scores.empty()) {
                return "-";
            }
            std::string out;
            for (const auto& score : scores) {
                if (!out.empty()) {
                    out += ',';
                }
                out += std::format("{}:{:.2f}", Mapper::ToString(score.material), score.score);
            }
            return out;
        }

        // Os recrutados perto; o jogador e o holder 0.
        std::vector<RE::Actor*> Group(RE::PlayerCharacter* player, const Mapper::MapperParams& params)
        {
            std::vector<RE::Actor*> group{ player };
            auto* lists = RE::ProcessLists::GetSingleton();
            if (!lists) {
                return group;
            }
            const RE::NiPoint3 origin = player->GetPosition();
            lists->ForEachHighActor([&](RE::Actor* actor) {
                if (!actor || actor == player || actor->IsDead()) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                Mapper::GroupMember member;
                member.recruited = actor->IsPlayerTeammate();
                member.distance_units = origin.GetDistance(actor->GetPosition());
                if (Mapper::CountsForGroupSweep(member, params)) {
                    group.push_back(actor);
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
            return group;
        }

        struct Placed
        {
            std::vector<Mapper::PlacedPiece> pieces;
            std::vector<RE::TESObjectREFR*> refs;
        };

        // O que e nosso e esta montado no raio de levantar, pelo base form.
        Placed ScanPlaced(RE::PlayerCharacter* player, const Mapper::MapperParams& params)
        {
            Placed out;
            auto* tes = RE::TES::GetSingleton();
            if (!tes) {
                return out;
            }
            const auto& forms = F();
            const RE::NiPoint3 origin = player->GetPosition();
            tes->ForEachReferenceInRange(player, params.acampamento_raio_metros * Mapper::kUnitsPerMeter, [&](RE::TESObjectREFR* ref) {
                if (!ref || ref->IsDisabled()) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const RE::TESBoundObject* base = ref->GetBaseObject();
                if (!base) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const auto it = forms.placed_local_by_id.find(base->GetFormID());
                if (it != forms.placed_local_by_id.end()) {
                    out.pieces.push_back({ it->second, origin.GetDistance(ref->GetPosition()) });
                    out.refs.push_back(ref);
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
            return out;
        }

        // Poe `base` no deslocamento pedido, no chao do terreno quando ha
        // terreno (TES::GetLandHeight), na altura do jogador quando nao ha.
        RE::TESObjectREFR* Place(RE::PlayerCharacter* player, RE::TESBoundObject* base, const Mapper::Placement& at, bool persist)
        {
            if (!base) {
                return nullptr;
            }
            const RE::NiPointer<RE::TESObjectREFR> ref = player->PlaceObjectAtMe(base, persist);
            if (!ref) {
                return nullptr;
            }
            RE::NiPoint3 position = player->GetPosition();
            position.x += at.dx;
            position.y += at.dy;
            if (auto* tes = RE::TES::GetSingleton()) {
                float land = 0.0f;
                if (tes->GetLandHeight(position, land) && std::isfinite(land)) {
                    position.z = land;
                }
            }
            ref->SetPosition(position);
            ref->SetAngle(RE::NiPoint3(0.0f, 0.0f, at.angle_z));
            ref->Update3DPosition(true);
            return ref.get();
        }

        void Notify(const char* text)
        {
            RE::SendHUDMessage::ShowHUDMessage(text);
        }

        // Puts `base` at a laid piece: its world x/y and angle, on the land
        // height there, or at the player's height where there is none.
        RE::TESObjectREFR* PlaceAt(RE::PlayerCharacter* player, RE::TESBoundObject* base, const Mapper::LaidPiece& at, bool persist)
        {
            if (!base) {
                return nullptr;
            }
            const RE::NiPointer<RE::TESObjectREFR> ref = player->PlaceObjectAtMe(base, persist);
            if (!ref) {
                return nullptr;
            }
            RE::NiPoint3 position = player->GetPosition();
            position.x = at.x;
            position.y = at.y;
            if (auto* tes = RE::TES::GetSingleton()) {
                float land = 0.0f;
                if (tes->GetLandHeight(position, land) && std::isfinite(land)) {
                    position.z = land;
                }
            }
            ref->SetPosition(position);
            ref->SetAngle(RE::NiPoint3(0.0f, 0.0f, at.angle_z));
            ref->Update3DPosition(true);
            return ref.get();
        }

        // --- Mount: gather and execute, split (Fase 10G, D155) ---
        //
        // Gather reads the group, the inventories and the camp nearby and asks
        // the pure plan; Execute places a plan at an anchor and only then takes
        // the kits and the firewood. The blueprint gathers twice - once to show
        // the ghost, once more on confirm, from the inventory as it is THEN -
        // and nothing leaves a pack before Execute.

        struct Gathered
        {
            std::vector<RE::Actor*> group;
            Mapper::MountRequest request;
            Mapper::MountPlan plan;
        };

        Gathered Gather(RE::PlayerCharacter* player, std::uint32_t chosen_kit = 0)
        {
            const auto& forms = F();
            const auto& mapper = Config::Get().Mapper();
            const auto& thermal = Config::Get().Thermal();
            Gathered g;
            g.group = Group(player, mapper);
            const auto placed = ScanPlaced(player, mapper);

            const RE::TESObjectCELL* cell = player->GetParentCell();
            g.request.interior = !cell || cell->IsInteriorCell();
            g.request.camp_nearby = Mapper::CampTentNearby(placed.pieces, mapper);
            g.request.chosen_kit = chosen_kit;
            for (int holder = 0; holder < static_cast<int>(g.group.size()); ++holder) {
                const auto counts = g.group[holder]->GetInventoryCounts([&](RE::TESBoundObject& object) {
                    return &object == forms.firewood || forms.kit_local_by_id.contains(object.GetFormID());
                });
                for (const auto& [object, count] : counts) {
                    if (count <= 0) {
                        continue;
                    }
                    if (object == forms.firewood) {
                        g.request.firewood.push_back({ holder, count });
                    } else if (const auto it = forms.kit_local_by_id.find(object->GetFormID()); it != forms.kit_local_by_id.end()) {
                        g.request.kits.push_back({ it->second, holder, count });
                    }
                }
            }

            // O material pelo modelo (D037): o encanamento inteiro com cada
            // candidato, a partir do estado termico de agora.
            const Mapper::Harvest harvest = Reader::Get().Harvest(player, mapper);
            const Mapper::ActorThermalState state = Tick::PlayerState();
            const Mapper::CellTemperatureState cells = Tick::CellsSnapshot();
            g.plan = Mapper::PlanMount(g.request, mapper, [&](const Mapper::Shelter& shelter, bool with_campfire) {
                return Mapper::ScoreShelterByModel(shelter, with_campfire, harvest, state, cells, mapper, thermal);
            });
            return g;
        }

        const char* KitName(std::uint32_t kit_local)
        {
            const auto* entry = kit_local ? Mapper::FindCampKit(kit_local) : nullptr;
            return entry ? entry->editor_id : "-";
        }

        // How many of one kit the player carries (the give-up check reads it).
        int PlayerKitCount(RE::PlayerCharacter* player, std::uint32_t kit_local)
        {
            const auto& forms = F();
            const auto it = forms.kit_by_local.find(kit_local);
            if (!player || it == forms.kit_by_local.end() || !it->second) {
                return 0;
            }
            RE::TESBoundObject* kit = it->second;
            const auto counts = player->GetInventoryCounts([kit](RE::TESBoundObject& object) { return &object == kit; });
            const auto found = counts.find(kit);
            return found == counts.end() ? 0 : found->second;
        }

        // Our bedrolls (D173) within `radius_m` of `center`, nearest first.
        std::vector<RE::TESObjectREFR*> BedsNear(RE::TESObjectREFR* center, float radius_m)
        {
            std::vector<std::pair<float, RE::TESObjectREFR*>> found;
            auto* tes = RE::TES::GetSingleton();
            const RE::TESBoundObject* bed = F().camp_bed;
            if (!tes || !center || !bed) {
                return {};
            }
            const RE::NiPoint3 origin = center->GetPosition();
            tes->ForEachReferenceInRange(center, radius_m * Mapper::kUnitsPerMeter, [&](RE::TESObjectREFR* ref) {
                if (ref && !ref->IsDisabled() && !ref->IsMarkedForDeletion() && ref->GetBaseObject() == bed) {
                    found.emplace_back(origin.GetDistance(ref->GetPosition()), ref);
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
            std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            std::vector<RE::TESObjectREFR*> out;
            for (const auto& [distance, ref] : found) {
                out.push_back(ref);
            }
            return out;
        }

        void LogAndNotifyRefusal(const Gathered& g, const char* what, const char* source)
        {
            spdlog::info("{} refused source={} reason={} group={} kits={} firewood_holders={}", what, source,
                Mapper::ToString(g.plan.refusal), g.group.size(), g.request.kits.size(), g.request.firewood.size());
            Notify(g.plan.refusal == Mapper::MountRefusal::AlreadyCamped ? "You have already made camp here."
                   : g.plan.refusal == Mapper::MountRefusal::Interior    ? "You cannot make camp indoors."
                                                                         : "You have nothing to make camp with.");
        }

        void Execute(RE::PlayerCharacter* player, const Gathered& g, const Mapper::SiteAnchor& anchor, const char* source)
        {
            const auto& forms = F();
            const auto& mapper = Config::Get().Mapper();
            const auto& plan = g.plan;
            const auto laid = Mapper::LayoutCamp(anchor, plan, mapper);

            std::string tent_id = "-";
            int tent_holder = -1;
            RE::FormID bed_id = 0;
            int firewood_used = 0;
            bool campfire = false;
            int stations = 0;
            std::string station_ids;
            for (const auto& piece : laid) {
                if (piece.role == Mapper::LaidRole::Tent && plan.tent) {
                    const auto& entry = *plan.tent->entry;
                    if (PlaceAt(player, forms.placed_by_local.at(entry.placed_local), piece, true)) {
                        g.group[plan.tent->holder]->RemoveItem(forms.kit_by_local.at(entry.kit_local), 1,
                            RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                        tent_id = entry.editor_id;
                        tent_holder = plan.tent->holder;
                        // The bedroll inside (D173): persistent, as the tent -
                        // breaking camp finds it again by its base.
                        if (const auto bed = Mapper::LayoutBed(anchor, plan, mapper); bed && forms.camp_bed) {
                            if (RE::TESObjectREFR* ref = PlaceAt(player, forms.camp_bed, *bed, true)) {
                                bed_id = ref->GetFormID();
                            }
                        }
                    }
                } else if (piece.role == Mapper::LaidRole::Campfire) {
                    if (PlaceAt(player, forms.campfire, piece, false)) {
                        for (const auto& take : plan.firewood_takes) {
                            g.group[take.holder]->RemoveItem(forms.firewood, take.count, RE::ITEM_REMOVE_REASON::kRemove,
                                nullptr, nullptr);
                            firewood_used += take.count;
                        }
                        campfire = true;
                    }
                } else if (piece.role == Mapper::LaidRole::Station) {
                    const auto& take = plan.stations[static_cast<std::size_t>(piece.index)];
                    const auto& entry = *take.entry;
                    // A permanente persiste: levantar precisa acha-la de novo. A
                    // descartavel fica no chao, e nao ha motivo para pesar no save.
                    if (PlaceAt(player, forms.placed_by_local.at(entry.placed_local), piece, entry.permanent)) {
                        g.group[take.holder]->RemoveItem(forms.kit_by_local.at(entry.kit_local), 1,
                            RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                        ++stations;
                        station_ids += (station_ids.empty() ? "" : ",") + std::string(entry.editor_id);
                    }
                }
            }

            std::string taken;
            for (const auto& take : Mapper::KitsTakenOnInstall(plan)) {
                taken += std::format("{}{}x{}@{}", taken.empty() ? "" : ",", KitName(take.kit_local), take.count, take.holder);
            }
            spdlog::info("CAMP mount source={} tent={} holder={} bed={:08X} materials={} campfire={:d} firewood={} stations={} [{}] chosen={} chosen_used={:d} taken=[{}] group={} heading={:.3f} anchor=({:.1f},{:.1f})",
                source, tent_id, tent_holder, bed_id, Describe(plan.material_scores), campfire, firewood_used, stations,
                station_ids.empty() ? "-" : station_ids, KitName(g.request.chosen_kit), plan.chosen_used,
                taken.empty() ? "-" : taken, g.group.size(), anchor.heading, anchor.x, anchor.y);
            Notify("You make camp.");
        }

        // --- The blueprint (Fase 10G, D155) ---

        // Vanilla Skyrim.esm effect shaders: the blue and the red ghost membrane.
        constexpr RE::FormID kGhostShaderValid = 0x03B6CB;   // GhostFXShader
        constexpr RE::FormID kGhostShaderInvalid = 0x0FE68C; // GhostRedFXShader
        // The site is surveyed ten times a second, not every frame: each
        // survey is five land reads and five rays per piece.
        constexpr float kSurveyIntervalSeconds = 0.1f;
        // The obstacle ray starts this far above the ground: what is taller
        // (a tree's crown) is caught by its trunk, lower down.
        constexpr float kObstacleRayTopMeters = 3.0f;
        constexpr float kRadiansPerDegree = 0.0174532925f;
        // A ghost a save carried is swept within this radius on load.
        constexpr float kSweepRadiusMeters = 100.0f;

        struct Ghost
        {
            RE::ObjectRefHandle handle;
            bool collision_off = false;
            int color = -1; // 0 valid, 1 invalid
        };

        struct BlueprintState
        {
            bool active = false;
            bool confirming = false;
            bool fixed = false; // the harness gave the anchor
            Mapper::SiteAnchor fixed_anchor;
            float turn = 0.0f;
            Mapper::MountPlan plan;
            std::vector<Ghost> ghosts;
            Mapper::SiteAnchor anchor;
            RE::TESWorldSpace* world = nullptr;
            RE::TESObjectCELL* cell = nullptr;
            Mapper::SiteVerdict verdict;
            bool verdict_known = false;
            float since_survey = 0.0f;
            bool turn_left = false;
            bool turn_right = false;
            bool sweep_pending = false;
            std::string source;
            std::uint32_t chosen_kit = 0; // Fase 10G etapa C: the kit used, 0 = the power
        };

        BlueprintState& BP()
        {
            static BlueprintState state;
            return state;
        }

        const char* RefusalText(Mapper::SiteRefusal refusal)
        {
            switch (refusal) {
            case Mapper::SiteRefusal::Interior: return "You cannot make camp indoors.";
            case Mapper::SiteRefusal::Combat: return "You cannot make camp in combat.";
            case Mapper::SiteRefusal::TooFar: return "That spot is too far away.";
            case Mapper::SiteRefusal::NoGround: return "There is no ground to camp on there.";
            case Mapper::SiteRefusal::Water: return "That spot is under water.";
            case Mapper::SiteRefusal::Obstacle: return "Something is in the way.";
            case Mapper::SiteRefusal::Slope: return "The ground there is too steep.";
            default: return "You cannot make camp there.";
            }
        }

        RE::TESBoundObject* GhostBase(const Mapper::MountPlan& plan, const Mapper::LaidPiece& piece)
        {
            const auto& forms = F();
            if (piece.role == Mapper::LaidRole::Tent && plan.tent && plan.tent->entry) {
                const auto it = forms.ghost_tent.find(plan.tent->entry->grade);
                return it == forms.ghost_tent.end() ? nullptr : it->second;
            }
            if (piece.role == Mapper::LaidRole::Campfire) {
                return forms.ghost_campfire;
            }
            if (piece.role == Mapper::LaidRole::Station && piece.index >= 0
                && static_cast<std::size_t>(piece.index) < plan.stations.size() && plan.stations[piece.index].entry) {
                const auto it = forms.ghost_station.find(plan.stations[piece.index].entry->station);
                return it == forms.ghost_station.end() ? nullptr : it->second;
            }
            return nullptr;
        }

        Mapper::SiteAnchor CurrentAnchor(RE::PlayerCharacter* player)
        {
            const auto& b = BP();
            if (b.fixed) {
                return { b.fixed_anchor.x, b.fixed_anchor.y, b.fixed_anchor.heading + b.turn };
            }
            const RE::NiPoint3 at = player->GetPosition();
            return Mapper::BlueprintAnchor(at.x, at.y, player->GetAngleZ(), b.turn, b.plan, Config::Get().Mapper());
        }

        // How far above the ground a downward ray first hits something, in
        // meters (0 = it reached the ground, or there is no physics world).
        float ObstacleAboveMeters(RE::TESObjectCELL* cell, float x, float y, float ground_z)
        {
            RE::bhkWorld* world = cell ? cell->GetbhkWorld() : nullptr;
            if (!world) {
                return 0.0f;
            }
            const float scale = RE::bhkWorld::GetWorldScale();
            const float top = ground_z + kObstacleRayTopMeters * Mapper::kUnitsPerMeter;
            const float bottom = ground_z - 10.0f;
            RE::bhkPickData pick;
            pick.rayInput.from = RE::hkVector4(x * scale, y * scale, top * scale, 0.0f);
            pick.rayInput.to = RE::hkVector4(x * scale, y * scale, bottom * scale, 0.0f);
            pick.rayInput.filterInfo.SetCollisionLayer(RE::COL_LAYER::kLOS);
            {
                RE::BSReadLockGuard lock(world->worldLock);
                world->PickObject(pick);
            }
            if (!pick.rayOutput.HasHit()) {
                return 0.0f;
            }
            const float hit_z = top + pick.rayOutput.hitFraction * (bottom - top);
            return (std::max)(0.0f, hit_z - ground_z) / Mapper::kUnitsPerMeter;
        }

        Mapper::SiteSurvey Survey(RE::PlayerCharacter* player, const std::vector<Mapper::LaidPiece>& laid,
            const Mapper::SiteAnchor& anchor)
        {
            Mapper::SiteSurvey survey;
            RE::TESObjectCELL* cell = player->GetParentCell();
            survey.interior = !cell || cell->IsInteriorCell();
            survey.in_combat = player->IsInCombat();
            const RE::NiPoint3 at = player->GetPosition();
            survey.distance_to_player_m = std::hypot(anchor.x - at.x, anchor.y - at.y) / Mapper::kUnitsPerMeter;
            if (cell && !survey.interior) {
                float water = 0.0f;
                if (cell->GetWaterHeight(RE::NiPoint3(anchor.x, anchor.y, at.z), water) && std::isfinite(water)) {
                    survey.has_water = true;
                    survey.water_z = water;
                }
            }
            auto* tes = RE::TES::GetSingleton();
            for (const auto& piece : laid) {
                Mapper::PieceSurvey ps;
                ps.role = piece.role;
                ps.footprint_m = piece.footprint_m;
                const auto points = Mapper::FootprintSamples(piece);
                for (std::size_t i = 0; i < points.size(); ++i) {
                    float land = 0.0f;
                    if (tes && tes->GetLandHeight(RE::NiPoint3(points[i].x, points[i].y, at.z), land) && std::isfinite(land)) {
                        ps.samples[i].has_ground = true;
                        ps.samples[i].ground_z = land;
                        ps.samples[i].obstacle_above_m = ObstacleAboveMeters(cell, points[i].x, points[i].y, land);
                    }
                }
                survey.pieces.push_back(ps);
            }
            return survey;
        }

        // Surveys and judges; logs one line per change of verdict.
        void Judge(RE::PlayerCharacter* player, const std::vector<Mapper::LaidPiece>& laid)
        {
            auto& b = BP();
            const Mapper::SiteVerdict verdict = Mapper::ValidateSite(Survey(player, laid, b.anchor), Config::Get().Mapper());
            const bool changed = !b.verdict_known || verdict.refusal != b.verdict.refusal || verdict.piece != b.verdict.piece;
            b.verdict = verdict;
            b.verdict_known = true;
            if (!changed) {
                return;
            }
            if (verdict.Valid()) {
                spdlog::info("BLUEPRINT site valid anchor=({:.1f},{:.1f}) heading={:.3f}", b.anchor.x, b.anchor.y, b.anchor.heading);
            } else {
                const char* role = verdict.piece >= 0 && static_cast<std::size_t>(verdict.piece) < laid.size()
                    ? Mapper::ToString(laid[verdict.piece].role) : "site";
                spdlog::info("BLUEPRINT site refused reason={} piece={} role={} measured={:.2f} anchor=({:.1f},{:.1f})",
                    Mapper::ToString(verdict.refusal), verdict.piece, role, verdict.measured, b.anchor.x, b.anchor.y);
            }
        }

        void StopShaders(RE::TESObjectREFR* ref)
        {
            auto* lists = RE::ProcessLists::GetSingleton();
            if (!lists || !ref) {
                return;
            }
            lists->ForEachShaderEffect([ref](RE::ShaderReferenceEffect* effect) {
                if (effect && effect->target.get().get() == ref) {
                    effect->finished = true;
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
        }

        void DeleteGhosts()
        {
            auto& b = BP();
            for (auto& ghost : b.ghosts) {
                if (const auto ref = ghost.handle.get()) {
                    StopShaders(ref.get());
                    ref->Disable();
                    ref->SetDelete(true);
                }
            }
            b.ghosts.clear();
        }

        void SpawnGhosts(RE::PlayerCharacter* player)
        {
            auto& b = BP();
            const auto laid = Mapper::LayoutCamp(CurrentAnchor(player), b.plan, Config::Get().Mapper());
            for (const auto& piece : laid) {
                Ghost ghost;
                if (RE::TESBoundObject* base = GhostBase(b.plan, piece)) {
                    if (const RE::NiPointer<RE::TESObjectREFR> ref = player->PlaceObjectAtMe(base, false)) {
                        ghost.handle = ref->CreateRefHandle();
                    }
                }
                b.ghosts.push_back(ghost); // empty handle keeps the index aligned with the layout
            }
        }

        void MoveGhosts(RE::PlayerCharacter* player, const std::vector<Mapper::LaidPiece>& laid)
        {
            auto& b = BP();
            auto* tes = RE::TES::GetSingleton();
            const float player_z = player->GetPosition().z;
            for (std::size_t i = 0; i < laid.size() && i < b.ghosts.size(); ++i) {
                const auto ref = b.ghosts[i].handle.get();
                if (!ref) {
                    continue;
                }
                RE::NiPoint3 position(laid[i].x, laid[i].y, player_z);
                float land = 0.0f;
                if (tes && tes->GetLandHeight(position, land) && std::isfinite(land)) {
                    position.z = land;
                }
                ref->SetPosition(position);
                ref->SetAngle(RE::NiPoint3(0.0f, 0.0f, laid[i].angle_z));
                ref->Update3DPosition(true);
            }
        }

        // Collision off and the color on, once the 3D is there; the color
        // again whenever the verdict flips.
        void StyleGhosts(int color)
        {
            const auto& forms = F();
            for (auto& ghost : BP().ghosts) {
                const auto ref = ghost.handle.get();
                if (!ref || !ref->Is3DLoaded()) {
                    continue;
                }
                if (!ghost.collision_off) {
                    ref->SetCollision(false);
                    ghost.collision_off = true;
                }
                if (ghost.color != color) {
                    StopShaders(ref.get());
                    if (RE::TESEffectShader* shader = color == 0 ? forms.shader_valid : forms.shader_invalid) {
                        ref->ApplyEffectShader(shader, -1.0f);
                    }
                    ghost.color = color;
                }
            }
        }

        void EndMode(const std::string& reason)
        {
            auto& b = BP();
            if (!b.active) {
                return;
            }
            const std::size_t count = b.ghosts.size();
            DeleteGhosts();
            b.active = false;
            b.confirming = false;
            b.turn_left = false;
            b.turn_right = false;
            if (b.chosen_kit && reason != "install") {
                // Giving up takes nothing (D172): the count is the proof.
                spdlog::info("BLUEPRINT end reason={} source={} ghosts={} kit={} kit_count={} (nothing taken)", reason,
                    b.source, count, KitName(b.chosen_kit), PlayerKitCount(RE::PlayerCharacter::GetSingleton(), b.chosen_kit));
                return;
            }
            spdlog::info("BLUEPRINT end reason={} source={} ghosts={}", reason, b.source, count);
        }

        void Enter(RE::PlayerCharacter* player, const char* source, std::optional<Mapper::SiteAnchor> fixed,
            std::uint32_t chosen_kit = 0)
        {
            if (BP().active) {
                EndMode("restart");
            }
            if (!F().ghosts_ready) {
                spdlog::warn("BLUEPRINT refused source={} reason=ghost_forms_missing", source);
                Notify("You cannot make camp now.");
                return;
            }
            if (player->IsInCombat()) {
                spdlog::info("BLUEPRINT refused source={} reason=combat", source);
                Notify("You cannot make camp in combat.");
                return;
            }
            if (const auto* state = player->AsActorState(); state && state->IsWeaponDrawn()) {
                spdlog::info("BLUEPRINT refused source={} reason=weapon_drawn", source);
                Notify("Sheathe your weapon to make camp.");
                return;
            }
            const Gathered g = Gather(player, chosen_kit);
            if (g.plan.refusal != Mapper::MountRefusal::None) {
                LogAndNotifyRefusal(g, "BLUEPRINT", source);
                return;
            }
            auto& b = BP();
            b = BlueprintState{};
            b.active = true;
            b.source = source;
            b.chosen_kit = chosen_kit;
            b.plan = g.plan;
            b.fixed = fixed.has_value();
            if (fixed) {
                b.fixed_anchor = *fixed;
            }
            b.world = player->GetWorldspace();
            b.cell = player->GetParentCell();
            b.anchor = CurrentAnchor(player);
            SpawnGhosts(player);
            spdlog::info("BLUEPRINT enter source={} tent={} campfire={:d} stations={} ghosts={} fixed={:d} kit={} kit_used={:d} anchor=({:.1f},{:.1f}) heading={:.3f}",
                source, b.plan.tent && b.plan.tent->entry ? b.plan.tent->entry->editor_id : "-", b.plan.campfire,
                b.plan.stations.size(), b.ghosts.size(), b.fixed, KitName(chosen_kit), b.plan.chosen_used, b.anchor.x,
                b.anchor.y, b.anchor.heading);
            if (!b.fixed) {
                Notify("Choose where to make camp.");
            }
        }

        // Builds the camp at the blueprint's anchor, from the inventory as it
        // is now. The ghost goes first; the site is checked again with the
        // fresh plan, since a kit dropped meanwhile changes the layout.
        void Install(RE::PlayerCharacter* player, const char* source)
        {
            auto& b = BP();
            const Mapper::SiteAnchor anchor = b.anchor;
            const std::uint32_t chosen_kit = b.chosen_kit;
            EndMode("install");
            const Gathered g = Gather(player, chosen_kit);
            if (g.plan.refusal != Mapper::MountRefusal::None) {
                LogAndNotifyRefusal(g, "BLUEPRINT install", source);
                return;
            }
            const auto laid = Mapper::LayoutCamp(anchor, g.plan, Config::Get().Mapper());
            const auto verdict = Mapper::ValidateSite(Survey(player, laid, anchor), Config::Get().Mapper());
            if (!verdict.Valid()) {
                spdlog::info("BLUEPRINT install refused source={} reason={} piece={} measured={:.2f}", source,
                    Mapper::ToString(verdict.refusal), verdict.piece, verdict.measured);
                Notify(RefusalText(verdict.refusal));
                return;
            }
            Execute(player, g, anchor, source);
        }

        void OnBoxAnswer(int button)
        {
            auto& b = BP();
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!b.active || !b.confirming || !player) {
                spdlog::info("BLUEPRINT box answer button={} ignored (mode gone)", button);
                return;
            }
            b.confirming = false;
            spdlog::info("BLUEPRINT box answer button={} ({})", button, button == 0 ? "install" : "give_up");
            if (button == 0) {
                Install(player, "key");
            } else {
                EndMode("give_up");
            }
        }

        class BoxCallback final : public RE::IMessageBoxCallback
        {
        public:
            void Run(std::uint8_t a_button) override
            {
                const int button = a_button;
                if (const auto* tasks = SKSE::GetTaskInterface()) {
                    tasks->AddTask([button]() { OnBoxAnswer(button); });
                }
            }
        };

        // E: on a valid spot, asks; on an invalid one, says why. The harness
        // (`ask` false) installs without the box, which it cannot answer.
        void Confirm(RE::PlayerCharacter* player, const char* source, bool ask)
        {
            auto& b = BP();
            if (!b.active || b.confirming) {
                spdlog::info("BLUEPRINT confirm ignored source={} active={:d} confirming={:d}", source, b.active, b.confirming);
                return;
            }
            b.anchor = CurrentAnchor(player);
            const auto laid = Mapper::LayoutCamp(b.anchor, b.plan, Config::Get().Mapper());
            Judge(player, laid);
            if (!b.verdict.Valid()) {
                spdlog::info("BLUEPRINT confirm refused source={} reason={} piece={} measured={:.2f}", source,
                    Mapper::ToString(b.verdict.refusal), b.verdict.piece, b.verdict.measured);
                Notify(RefusalText(b.verdict.refusal));
                return;
            }
            if (!ask) {
                spdlog::info("BLUEPRINT confirm source={} box=skipped", source);
                Install(player, source);
                return;
            }
            RE::BSString text("Make camp here?");
            RE::BSTArray<RE::BSString> buttons;
            buttons.push_back(RE::BSString("Make camp"));
            buttons.push_back(RE::BSString("Give up"));
            const RE::BSTSmartPointer<RE::IMessageBoxCallback> callback{ new BoxCallback() };
            b.confirming = true;
            if (!RE::MessageBoxMenu::Create(text, callback, 0, 25, 4, buttons)) {
                b.confirming = false;
                spdlog::warn("BLUEPRINT confirm box failed source={}", source);
                return;
            }
            spdlog::info("BLUEPRINT confirm asked source={}", source);
        }

        void PostTask(std::function<void()> task)
        {
            if (const auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask(std::move(task));
            }
        }

        // --- Fase 10G etapa C: the kit used, the tent's menu, the lesson ---

        void MountAt(RE::PlayerCharacter* player, const char* source, std::uint32_t chosen_kit);

        // A kit used (D172): from the inventory (the equip event), or the
        // harness. Paused by a menu, it waits for the game to run.
        void UseKit(RE::PlayerCharacter* player, std::uint32_t kit_local, const char* source)
        {
            auto* ui = RE::UI::GetSingleton();
            const bool paused = ui && ui->GameIsPaused();
            const auto action = Mapper::DecideKitUse(kit_local, paused, Config::Get().Mapper().blueprint_ligado);
            spdlog::info("CAMP kit used source={} kit={} paused={:d} action={}", source, KitName(kit_local), paused,
                Mapper::ToString(action));
            switch (action) {
            case Mapper::KitUseAction::Wait:
                KU().pending = kit_local;
                KU().source = source;
                break;
            case Mapper::KitUseAction::Blueprint:
                Enter(player, "kit", std::nullopt, kit_local);
                break;
            case Mapper::KitUseAction::MountNow:
                MountAt(player, "kit", kit_local);
                break;
            case Mapper::KitUseAction::Ignore:
                break;
            }
        }

        class LessonCallback final : public RE::IMessageBoxCallback
        {
        public:
            void Run(std::uint8_t) override {}
        };

        void ShowLesson(const char* source)
        {
            auto& forms = F();
            KU().teach_pending = false;
            if (!forms.camp_taught || !Mapper::ShouldTeachCamp(forms.camp_taught->value >= 1.0f, true)) {
                return;
            }
            RE::BSString text(
                "Camping\n\n"
                "To make camp, use a camping kit from your inventory, or the Pitch Camp power. "
                "Choose the spot and confirm.\n\n"
                "To break camp, activate your tent and choose Break camp, or use the Break Camp power. "
                "The kits come back to you.");
            RE::BSTArray<RE::BSString> buttons;
            buttons.push_back(RE::BSString("OK"));
            const RE::BSTSmartPointer<RE::IMessageBoxCallback> callback{ new LessonCallback() };
            if (!RE::MessageBoxMenu::Create(text, callback, 0, 25, 4, buttons)) {
                spdlog::warn("CAMP lesson box failed source={}", source);
                return;
            }
            forms.camp_taught->value = 1.0f;
            spdlog::info("CAMP lesson shown source={} (once per save)", source);
        }

        // The tent's menu (D174): sleep, break camp, leave.
        void OnTentAnswer(Mapper::TentChoice choice, RE::ObjectRefHandle tent_handle, const char* source)
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            const auto tent = tent_handle.get();
            spdlog::info("CAMP tent answer source={} choice={} tent={:08X}", source, Mapper::ToString(choice),
                tent ? tent->GetFormID() : 0);
            if (!player || !tent) {
                return;
            }
            switch (choice) {
            case Mapper::TentChoice::Sleep:
            {
                const auto beds = BedsNear(tent.get(), Config::Get().Mapper().acampamento_raio_metros);
                if (beds.empty()) {
                    spdlog::info("CAMP tent sleep refused source={} reason=no_bedroll", source);
                    Notify("There is no bedroll in this tent.");
                    return;
                }
                const bool ok = beds.front()->ActivateRef(player, 0, nullptr, 0, false);
                spdlog::info("CAMP tent sleep source={} bed={:08X} activated={:d}", source, beds.front()->GetFormID(), ok);
                return;
            }
            case Mapper::TentChoice::Strike:
                Strike(player, "tent");
                return;
            case Mapper::TentChoice::Leave:
                return;
            }
        }

        class TentBoxCallback final : public RE::IMessageBoxCallback
        {
        public:
            explicit TentBoxCallback(RE::ObjectRefHandle a_tent) :
                tent_(a_tent) {}

            void Run(std::uint8_t a_button) override
            {
                const int button = a_button;
                const RE::ObjectRefHandle tent = tent_;
                if (const auto* tasks = SKSE::GetTaskInterface()) {
                    tasks->AddTask([button, tent]() { OnTentAnswer(Mapper::TentChoiceFromButton(button), tent, "box"); });
                }
            }

        private:
            RE::ObjectRefHandle tent_;
        };

        void OpenTentMenu(RE::ObjectRefHandle tent_handle)
        {
            const auto tent = tent_handle.get();
            if (!tent) {
                return;
            }
            RE::BSString text("Your tent.");
            RE::BSTArray<RE::BSString> buttons;
            buttons.push_back(RE::BSString("Sleep"));
            buttons.push_back(RE::BSString("Break camp"));
            buttons.push_back(RE::BSString("Leave"));
            const RE::BSTSmartPointer<RE::IMessageBoxCallback> callback{ new TentBoxCallback(tent_handle) };
            if (!RE::MessageBoxMenu::Create(text, callback, 0, 25, 4, buttons)) {
                spdlog::warn("CAMP tent menu failed tent={:08X}", tent->GetFormID());
                return;
            }
            spdlog::info("CAMP tent menu tent={:08X}", tent->GetFormID());
        }

        // The nearest pitched tent of ours within the camp radius (the harness).
        RE::TESObjectREFR* NearestTent(RE::PlayerCharacter* player)
        {
            const auto& forms = F();
            auto* tes = RE::TES::GetSingleton();
            if (!tes || !player) {
                return nullptr;
            }
            RE::TESObjectREFR* best = nullptr;
            float best_distance = 0.0f;
            const RE::NiPoint3 origin = player->GetPosition();
            tes->ForEachReferenceInRange(player, Config::Get().Mapper().acampamento_raio_metros * Mapper::kUnitsPerMeter,
                [&](RE::TESObjectREFR* ref) {
                    const RE::TESBoundObject* base = ref && !ref->IsDisabled() ? ref->GetBaseObject() : nullptr;
                    if (base && forms.tent_activators.contains(base->GetFormID())) {
                        const float distance = origin.GetDistance(ref->GetPosition());
                        if (!best || distance < best_distance) {
                            best = ref;
                            best_distance = distance;
                        }
                    }
                    return RE::BSContainer::ForEachResult::kContinue;
                });
            return best;
        }

        // Keys of the blueprint. The sink only flags and posts; everything
        // that touches the world runs on the game thread.
        struct BlueprintInputSink final : RE::BSTEventSink<RE::InputEvent*>
        {
            RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event, RE::BSTEventSource<RE::InputEvent*>*) override
            {
                auto& b = BP();
                if (!a_event || !b.active || b.confirming) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                const auto& mapper = Config::Get().Mapper();
                for (auto* e = *a_event; e; e = e->next) {
                    if (e->eventType != RE::INPUT_EVENT_TYPE::kButton) {
                        continue;
                    }
                    auto* button = e->AsButtonEvent();
                    if (!button || button->device != RE::INPUT_DEVICE::kKeyboard) {
                        continue;
                    }
                    const auto code = static_cast<int>(button->GetIDCode());
                    if (code == 0) {
                        continue;
                    }
                    const bool down = button->IsDown();
                    const bool up = button->IsUp();
                    if (code == mapper.blueprint_tecla_girar_esquerda) {
                        b.turn_left = down ? true : up ? false : b.turn_left;
                    }
                    if (code == mapper.blueprint_tecla_girar_direita) {
                        b.turn_right = down ? true : up ? false : b.turn_right;
                    }
                    if (down && code == mapper.blueprint_tecla_confirmar) {
                        PostTask([]() {
                            if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                                Confirm(player, "key", true);
                            }
                        });
                    }
                    if (down && code == mapper.blueprint_tecla_cancelar) {
                        PostTask([]() {
                            if (BP().active) {
                                EndMode("cancel_key");
                                Notify("You give up on making camp.");
                            }
                        });
                    }
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        } g_input_sink;
        bool g_input_sink_registered = false;

        // A menu that pauses the game or takes the cursor ends the mode -
        // except the confirmation box itself.
        struct BlueprintMenuSink final : RE::BSTEventSink<RE::MenuOpenCloseEvent>
        {
            RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
            {
                const auto& b = BP();
                if (!a_event || !b.active) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                const std::string name(a_event->menuName.c_str());
                if (b.confirming) {
                    if (!a_event->opening && name == RE::MessageBoxMenu::MENU_NAME) {
                        // After the answer's task: a box closed with no answer ends the mode.
                        PostTask([]() {
                            if (BP().active && BP().confirming) {
                                BP().confirming = false;
                                EndMode("box_closed");
                            }
                        });
                    }
                    return RE::BSEventNotifyControl::kContinue;
                }
                if (!a_event->opening) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                auto* ui = RE::UI::GetSingleton();
                const auto menu = ui ? ui->GetMenu(name) : nullptr;
                if (menu && (menu->PausesGame() || menu->UsesCursor())) {
                    PostTask([name]() { EndMode("menu:" + name); });
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        } g_menu_sink;

        void SweepGhosts(RE::PlayerCharacter* player)
        {
            auto& b = BP();
            b.sweep_pending = false;
            auto* tes = RE::TES::GetSingleton();
            const auto& forms = F();
            if (!tes || forms.ghost_bases.empty()) {
                return;
            }
            int swept = 0;
            tes->ForEachReferenceInRange(player, kSweepRadiusMeters * Mapper::kUnitsPerMeter, [&](RE::TESObjectREFR* ref) {
                const RE::TESBoundObject* base = ref ? ref->GetBaseObject() : nullptr;
                if (base && forms.ghost_bases.contains(base->GetFormID()) && !ref->IsMarkedForDeletion()) {
                    ref->Disable();
                    ref->SetDelete(true);
                    ++swept;
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
            spdlog::info("BLUEPRINT sweep on load ghosts={}", swept);
        }

        std::vector<std::string> SplitOrder(const std::string& order)
        {
            std::vector<std::string> parts;
            std::size_t from = 0;
            while (true) {
                const auto slash = order.find('/', from);
                parts.push_back(order.substr(from, slash == std::string::npos ? std::string::npos : slash - from));
                if (slash == std::string::npos) {
                    return parts;
                }
                from = slash + 1;
            }
        }

        // So do canal do harness (D043): "kit/N/<EditorID>" da UM kit do
        // catalogo ao jogador. O jogador nao tem este caminho - kit se compra
        // ou se fabrica. Existe porque o FormID de runtime de um ESPFE depende
        // da posicao dele na ordem de carga, e um cenario com FExxx escrito a
        // mao quebra calado quando outro plugin leve entra antes. O id de
        // runtime sai no log, que e a medicao.
        std::uint32_t GiveKit(RE::PlayerCharacter* player, const std::string& order)
        {
            const auto& forms = F();
            const auto slash = order.rfind('/');
            const std::string_view wanted = slash == std::string::npos ? std::string_view{} : std::string_view(order).substr(slash + 1);
            for (const auto& entry : Mapper::CampCatalog()) {
                if (wanted != entry.editor_id) {
                    continue;
                }
                const auto it = forms.kit_by_local.find(entry.kit_local);
                if (!player || it == forms.kit_by_local.end() || !it->second) {
                    break;
                }
                player->AddObjectToContainer(it->second, nullptr, 1, nullptr);
                spdlog::info("CAMP kit given editor_id={} form={:08X}", entry.editor_id, it->second->GetFormID());
                return entry.kit_local;
            }
            spdlog::warn("CAMP kit refused order='{}' reason=unknown_or_unresolved", order);
            return 0;
        }

        Forms::Conjured& ConjuredOf(Mapper::ConjuredShelter kind)
        {
            return F().conjured[static_cast<std::size_t>(kind)];
        }

        // A created reference is 0xFF000000 plus 24 bits, and the GLOB keeps
        // the 24 bits: a float has a 24-bit mantissa, so every integer up to
        // 2^24 passes through it EXACTLY. Do not change the format to
        // something that looks safer - it is exact, and a GLOB is what the
        // save carries without a co-save (D071, D079).
        constexpr RE::FormID kCreatedRefPrefix = 0xFF000000;

        float StoreRef(const RE::TESObjectREFR* ref)
        {
            if (!ref || (ref->GetFormID() & 0xFF000000) != kCreatedRefPrefix) {
                return 0.0f;
            }
            return static_cast<float>(ref->GetFormID() & 0x00FFFFFF);
        }

        RE::TESObjectREFR* LoadRef(const RE::TESGlobal* global)
        {
            if (!global || !std::isfinite(global->value) || global->value < 1.0f || global->value > 16777215.0f) {
                return nullptr;
            }
            const auto low = static_cast<RE::FormID>(global->value);
            return RE::TESForm::LookupByID<RE::TESObjectREFR>(kCreatedRefPrefix | low);
        }

        void SetGlobal(RE::TESGlobal* global, float value)
        {
            if (global) {
                global->value = value;
            }
        }

        float HoursPassed()
        {
            const RE::Calendar* calendar = RE::Calendar::GetSingleton();
            return calendar ? calendar->GetHoursPassed() : std::numeric_limits<float>::quiet_NaN();
        }

        // Deletes what the GLOBs point at, and clears them. Returns how many
        // references it found.
        int RemoveConjured(Mapper::ConjuredShelter kind, const char* reason)
        {
            auto& c = ConjuredOf(kind);
            if (!c.ready) {
                return 0;
            }
            int removed = 0;
            for (RE::TESGlobal* global : { c.tent_ref, c.bed_ref, c.fire_ref }) {
                if (RE::TESObjectREFR* ref = LoadRef(global)) {
                    ref->Disable();
                    ref->SetDelete(true);
                    ++removed;
                }
                SetGlobal(global, 0.0f);
            }
            SetGlobal(c.placed_at, 0.0f);
            spdlog::info("MAGIC shelter removed kind={} reason={} refs={}", Mapper::ToString(kind), reason, removed);
            return removed;
        }
    }

    const std::unordered_map<RE::FormID, Mapper::Shelter>& TentBases()
    {
        return F().tent_bases;
    }

    const std::unordered_map<RE::FormID, std::uint32_t>& PlacedLocals()
    {
        return F().placed_local_by_id;
    }

    RE::FormID CampfireBase()
    {
        const auto* campfire = F().campfire;
        return campfire ? campfire->GetFormID() : 0;
    }

    const std::unordered_map<RE::FormID, Mapper::ConjuredShelter>& ConjuredBases()
    {
        return F().conjured_bases;
    }

    void ConjureShelter(RE::PlayerCharacter* player, Mapper::ConjuredShelter kind, const char* source)
    {
        auto& c = ConjuredOf(kind);
        if (!player || !c.ready || !F().campfire) {
            spdlog::info("MAGIC shelter refused kind={} source={} reason=forms_missing", Mapper::ToString(kind), source);
            return;
        }
        const RE::TESObjectCELL* cell = player->GetParentCell();
        if (!cell || cell->IsInteriorCell()) {
            spdlog::info("MAGIC shelter refused kind={} source={} reason=interior", Mapper::ToString(kind), source);
            Notify("You cannot conjure a shelter indoors.");
            return;
        }
        const float now = HoursPassed();
        if (!std::isfinite(now)) {
            spdlog::info("MAGIC shelter refused kind={} source={} reason=no_calendar", Mapper::ToString(kind), source);
            return;
        }
        // One of each kind at a time: casting again moves it here.
        RemoveConjured(kind, "recast");

        const auto& mapper = Config::Get().Mapper();
        const float heading = player->GetAngleZ();
        const Mapper::Shelter shelter{ c.entry->grade, c.entry->material };
        // Persistent, all of them: the deadline can fall with the player far
        // away, and the GLOB finds the reference by id only if it persists.
        RE::TESObjectREFR* tent = Place(player, c.tent, Mapper::PlaceTent(heading), true);
        if (!tent) {
            spdlog::warn("MAGIC shelter refused kind={} source={} reason=place_failed", Mapper::ToString(kind), source);
            return;
        }
        RE::TESObjectREFR* bed = c.bed ? Place(player, c.bed, Mapper::PlaceBed(heading, shelter, mapper), true) : nullptr;
        RE::TESObjectREFR* fire = c.entry->campfire
            ? Place(player, F().campfire, Mapper::PlaceCampfire(heading, shelter, mapper), true) : nullptr;

        SetGlobal(c.tent_ref, StoreRef(tent));
        SetGlobal(c.bed_ref, StoreRef(bed));
        SetGlobal(c.fire_ref, StoreRef(fire));
        SetGlobal(c.placed_at, now);
        spdlog::info("MAGIC shelter conjured kind={} source={} tent={:08X} bed={:08X} fire={:08X} at_hours={:.3f} lasts_hours={:.2f}",
            Mapper::ToString(kind), source, tent->GetFormID(), bed ? bed->GetFormID() : 0, fire ? fire->GetFormID() : 0, now,
            Mapper::ConjuredShelterHours(kind, mapper));
        Notify(kind == Mapper::ConjuredShelter::Maior ? "You conjure a camp." : "You conjure a shelter.");
    }

    void UpdateConjured()
    {
        const auto& mapper = Config::Get().Mapper();
        for (const Mapper::ConjuredShelter kind : { Mapper::ConjuredShelter::Menor, Mapper::ConjuredShelter::Maior }) {
            const auto& c = ConjuredOf(kind);
            if (!c.ready || !c.tent_ref || c.tent_ref->value < 1.0f) {
                continue; // nothing conjured
            }
            const float now = HoursPassed();
            if (!std::isfinite(now)) {
                continue; // no clock this tick is not a deadline
            }
            if (Mapper::ConjuredShelterExpired(kind, c.placed_at->value, now, mapper)) {
                spdlog::info("MAGIC shelter expired kind={} placed_hours={:.3f} now_hours={:.3f}", Mapper::ToString(kind),
                    c.placed_at->value, now);
                RemoveConjured(kind, "expired");
                Notify(kind == Mapper::ConjuredShelter::Maior ? "Your conjured camp fades." : "Your conjured shelter fades.");
            }
        }
    }

    class SpellCastSink final : public RE::BSTEventSink<RE::TESSpellCastEvent>
    {
    public:
        static SpellCastSink* GetSingleton()
        {
            static SpellCastSink sink;
            return &sink;
        }

        RE::BSEventNotifyControl ProcessEvent(const RE::TESSpellCastEvent* a_event, RE::BSTEventSource<RE::TESSpellCastEvent>*) override
        {
            const auto& forms = F();
            if (!a_event || !forms.ready || !a_event->object) {
                return RE::BSEventNotifyControl::kContinue;
            }
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (a_event->object.get() != player) {
                return RE::BSEventNotifyControl::kContinue;
            }
            const bool pitch = forms.power_pitch && a_event->spell == forms.power_pitch->GetFormID();
            const bool strike = forms.power_break && a_event->spell == forms.power_break->GetFormID();
            if (!pitch && !strike) {
                return RE::BSEventNotifyControl::kContinue;
            }
            // Fora do despacho do evento: executar colocando e apagando refs
            // no meio dele nao e o lugar.
            if (const auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask([pitch]() {
                    if (auto* p = RE::PlayerCharacter::GetSingleton()) {
                        pitch ? Mount(p, "power") : Strike(p, "power");
                    }
                });
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    // Fase 10G etapa C (D172): clicking a kit in the inventory. A MISC cannot
    // be equipped; the click still sends the equip event (the one Papyrus
    // OnEquipped comes from - the mechanism Campfire's placeable items use),
    // and the kit stays in the inventory.
    class KitEquipSink final : public RE::BSTEventSink<RE::TESEquipEvent>
    {
    public:
        static KitEquipSink* GetSingleton()
        {
            static KitEquipSink sink;
            return &sink;
        }

        RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent* a_event, RE::BSTEventSource<RE::TESEquipEvent>*) override
        {
            const auto& forms = F();
            if (!a_event || !a_event->equipped || !a_event->actor || !forms.ready) {
                return RE::BSEventNotifyControl::kContinue;
            }
            if (a_event->actor.get() != RE::PlayerCharacter::GetSingleton()) {
                return RE::BSEventNotifyControl::kContinue;
            }
            const auto it = forms.kit_local_by_id.find(a_event->baseObject);
            if (it == forms.kit_local_by_id.end()) {
                return RE::BSEventNotifyControl::kContinue;
            }
            const std::uint32_t kit = it->second;
            if (const auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask([kit]() {
                    if (auto* p = RE::PlayerCharacter::GetSingleton()) {
                        UseKit(p, kit, "inventory");
                    }
                });
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    // D174: activating a pitched tent of ours opens its menu.
    class TentActivateSink final : public RE::BSTEventSink<RE::TESActivateEvent>
    {
    public:
        static TentActivateSink* GetSingleton()
        {
            static TentActivateSink sink;
            return &sink;
        }

        RE::BSEventNotifyControl ProcessEvent(const RE::TESActivateEvent* a_event, RE::BSTEventSource<RE::TESActivateEvent>*) override
        {
            const auto& forms = F();
            if (!a_event || !a_event->objectActivated || !a_event->actionRef || !forms.ready) {
                return RE::BSEventNotifyControl::kContinue;
            }
            if (a_event->actionRef.get() != RE::PlayerCharacter::GetSingleton()) {
                return RE::BSEventNotifyControl::kContinue;
            }
            const RE::TESBoundObject* base = a_event->objectActivated->GetBaseObject();
            if (!base || !forms.tent_activators.contains(base->GetFormID())) {
                return RE::BSEventNotifyControl::kContinue;
            }
            const RE::ObjectRefHandle tent = a_event->objectActivated->CreateRefHandle();
            if (const auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask([tent]() { OpenTentMenu(tent); });
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    // D175: the first kit the player gets, once per save.
    class KitArrivedSink final : public RE::BSTEventSink<RE::TESContainerChangedEvent>
    {
    public:
        static KitArrivedSink* GetSingleton()
        {
            static KitArrivedSink sink;
            return &sink;
        }

        RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* a_event, RE::BSTEventSource<RE::TESContainerChangedEvent>*) override
        {
            const auto& forms = F();
            constexpr RE::FormID kPlayerRef = 0x14;
            if (!a_event || a_event->newContainer != kPlayerRef || !forms.camp_taught || !forms.ready) {
                return RE::BSEventNotifyControl::kContinue;
            }
            const bool kit = forms.kit_local_by_id.contains(a_event->baseObj);
            if (Mapper::ShouldTeachCamp(forms.camp_taught->value >= 1.0f, kit) && !KU().teach_pending) {
                KU().teach_pending = true;
                spdlog::info("CAMP lesson queued reason=kit_arrived kit={:08X}", a_event->baseObj);
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    void Initialize()
    {
        auto& forms = F();
        forms = Forms{};
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler) {
            spdlog::error("Camp: TESDataHandler unavailable - camping disabled.");
            return;
        }

        // LookupForm<T> filtra pelo FormType EXATO de T, e TESBoundObject nao e
        // o FormType de record nenhum - o template devolvia null para toda
        // forma (a primeira rodada da Etapa C travou nisso). O nao-template
        // devolve a TESForm, e As<> converte por FormType (FormTraits.h).
        const auto bound = [handler](RE::FormID local, std::string_view plugin) -> RE::TESBoundObject* {
            auto* form = handler->LookupForm(local, plugin);
            return form ? form->As<RE::TESBoundObject>() : nullptr;
        };

        int missing = 0;
        for (const auto& entry : Mapper::CampCatalog()) {
            auto* kit = bound(entry.kit_local, LW_CAMP_PLUGIN_NAME);
            auto* placed = bound(entry.placed_local, LW_CAMP_PLUGIN_NAME);
            if (!kit || !placed) {
                ++missing;
                spdlog::warn("Camp: {} (kit {:03X}, placed {:03X}) not found in {}.", entry.editor_id, entry.kit_local,
                    entry.placed_local, LW_CAMP_PLUGIN_NAME);
                continue;
            }
            forms.kit_by_local[entry.kit_local] = kit;
            forms.placed_by_local[entry.placed_local] = placed;
            forms.kit_local_by_id[kit->GetFormID()] = entry.kit_local;
            forms.placed_local_by_id[placed->GetFormID()] = entry.placed_local;
            if (entry.kind == Mapper::CampPieceKind::Tent) {
                forms.tent_bases[placed->GetFormID()] = { entry.grade, entry.material };
                forms.tent_activators.insert(placed->GetFormID());
            }
        }
        // Fase 5: the conjured shelters. Their tents go into tent_bases -
        // they shelter like any tent - and into conjured_bases for the rest;
        // NEVER into placed_local_by_id, which breaking camp reads (D099).
        int conjured_missing = 0;
        for (const auto& entry : Mapper::ConjuredShelterCatalog()) {
            auto& c = forms.conjured[static_cast<std::size_t>(entry.kind)];
            const auto global = [handler](std::uint32_t local) -> RE::TESGlobal* {
                return local ? handler->LookupForm<RE::TESGlobal>(local, LW_CORE_PLUGIN_NAME) : nullptr;
            };
            c.entry = &entry;
            c.tent = bound(entry.tent_local, LW_CORE_PLUGIN_NAME);
            c.bed = entry.bed_local ? bound(entry.bed_local, LW_CORE_PLUGIN_NAME) : nullptr;
            c.placed_at = global(entry.glob_placed_at);
            c.tent_ref = global(entry.glob_tent);
            c.bed_ref = global(entry.glob_bed);
            c.fire_ref = global(entry.glob_fire);
            c.ready = c.tent && c.placed_at && c.tent_ref && (entry.bed_local == 0 || (c.bed && c.bed_ref))
                && (!entry.campfire || c.fire_ref);
            if (!c.ready) {
                ++conjured_missing;
                spdlog::warn("Camp: conjured {} (tent {:03X}) not resolved in {}.", Mapper::ToString(entry.kind),
                    entry.tent_local, LW_CORE_PLUGIN_NAME);
                continue;
            }
            forms.tent_bases[c.tent->GetFormID()] = { entry.grade, entry.material };
            forms.conjured_bases[c.tent->GetFormID()] = entry.kind;
        }
        spdlog::info("Camp: {} of {} conjured shelters resolved.", Mapper::ConjuredShelterCatalog().size() - conjured_missing,
            Mapper::ConjuredShelterCatalog().size());

        forms.firewood = bound(kFirewood01, "Skyrim.esm");
        forms.campfire = bound(kCampfireLandBurning, "Skyrim.esm");
        forms.power_pitch = handler->LookupForm<RE::SpellItem>(LW_CAMP_POWER_PITCH, LW_CAMP_PLUGIN_NAME);
        forms.power_break = handler->LookupForm<RE::SpellItem>(LW_CAMP_POWER_BREAK, LW_CAMP_PLUGIN_NAME);

        forms.ready = missing == 0 && forms.firewood && forms.campfire && forms.power_pitch && forms.power_break;
        spdlog::info("Camp: {} of {} catalog entries resolved, firewood={} campfire={} powers={}/{} - {}.",
            Mapper::CampCatalog().size() - missing, Mapper::CampCatalog().size(), forms.firewood != nullptr,
            forms.campfire != nullptr, forms.power_pitch != nullptr, forms.power_break != nullptr,
            forms.ready ? "ready" : "DISABLED");

        // Fase 10G etapa C: the tent's bedroll and the lesson's GLOB.
        forms.camp_bed = bound(LW_CAMP_BEDROLL, LW_CORE_PLUGIN_NAME);
        forms.camp_taught = handler->LookupForm<RE::TESGlobal>(LW_GLOB_CAMP_TAUGHT, LW_CORE_PLUGIN_NAME);
        spdlog::info("Camp: bedroll={} lesson={} tent activators={}.", forms.camp_bed != nullptr,
            forms.camp_taught != nullptr, forms.tent_activators.size());

        if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
            events->AddEventSink<RE::TESSpellCastEvent>(SpellCastSink::GetSingleton());
            events->AddEventSink<RE::TESEquipEvent>(KitEquipSink::GetSingleton());
            events->AddEventSink<RE::TESActivateEvent>(TentActivateSink::GetSingleton());
            events->AddEventSink<RE::TESContainerChangedEvent>(KitArrivedSink::GetSingleton());
            spdlog::info("Camp: TESSpellCastEvent, TESEquipEvent, TESActivateEvent and TESContainerChangedEvent sinks registered.");
        }

        // Fase 10G (D155): the blueprint's ghosts and colors.
        const std::pair<Mapper::ShelterGrade, std::uint32_t> tents[] = {
            { Mapper::ShelterGrade::Basica, LW_GHOST_TENT_BASICA },
            { Mapper::ShelterGrade::Avancada, LW_GHOST_TENT_AVANCADA },
            { Mapper::ShelterGrade::Especial, LW_GHOST_TENT_ESPECIAL },
        };
        const std::pair<Mapper::StationKind, std::uint32_t> stations[] = {
            { Mapper::StationKind::Alchemy, LW_GHOST_STATION_ALCHEMY },
            { Mapper::StationKind::Cooking, LW_GHOST_STATION_COOKING },
            { Mapper::StationKind::Tanning, LW_GHOST_STATION_TANNING },
            { Mapper::StationKind::Grindstone, LW_GHOST_STATION_GRINDSTONE },
        };
        int ghosts = 0;
        for (const auto& [grade, local] : tents) {
            if (auto* base = bound(local, LW_CORE_PLUGIN_NAME)) {
                forms.ghost_tent[grade] = base;
                forms.ghost_bases.insert(base->GetFormID());
                ++ghosts;
            }
        }
        for (const auto& [kind, local] : stations) {
            if (auto* base = bound(local, LW_CORE_PLUGIN_NAME)) {
                forms.ghost_station[kind] = base;
                forms.ghost_bases.insert(base->GetFormID());
                ++ghosts;
            }
        }
        forms.ghost_campfire = bound(LW_GHOST_CAMPFIRE, LW_CORE_PLUGIN_NAME);
        if (forms.ghost_campfire) {
            forms.ghost_bases.insert(forms.ghost_campfire->GetFormID());
            ++ghosts;
        }
        forms.shader_valid = handler->LookupForm<RE::TESEffectShader>(kGhostShaderValid, "Skyrim.esm");
        forms.shader_invalid = handler->LookupForm<RE::TESEffectShader>(kGhostShaderInvalid, "Skyrim.esm");
        forms.ghosts_ready = ghosts == 8 && forms.shader_valid && forms.shader_invalid;
        spdlog::info("Camp: blueprint {} of 8 ghosts, shaders valid={} invalid={} - {}.", ghosts,
            forms.shader_valid != nullptr, forms.shader_invalid != nullptr, forms.ghosts_ready ? "ready" : "DISABLED");
        if (auto* ui = RE::UI::GetSingleton()) {
            ui->AddEventSink<RE::MenuOpenCloseEvent>(&g_menu_sink);
            spdlog::info("Camp: MenuOpenCloseEvent sink registered.");
        }
    }

    void OnGameLoaded(const char* reason)
    {
        auto& forms = F();
        // O canal do harness executa quando o texto MUDA; a ordem que ja
        // estava no .ini antes da carga e passado, nao ordem nova.
        forms.order_primed = false;
        // Fase 10G (D155): nothing of the blueprint survives a load. The refs
        // of the game before are not touched (they are gone); a ghost a save
        // carried is swept on the first frame.
        BP() = BlueprintState{};
        BP().sweep_pending = true;
        KU() = KitUse{};
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!forms.ready || !player) {
            return;
        }
        if (forms.camp_taught && forms.camp_taught->value < 1.0f) {
            const auto carried = player->GetInventoryCounts([&forms](RE::TESBoundObject& object) {
                return forms.kit_local_by_id.contains(object.GetFormID());
            });
            if (Mapper::ShouldTeachCamp(false, !carried.empty())) {
                KU().teach_pending = true;
                spdlog::info("CAMP lesson queued reason=load_with_kit ({})", reason);
            }
        }
        int added = 0;
        for (RE::SpellItem* power : { forms.power_pitch, forms.power_break }) {
            if (!player->HasSpell(power)) {
                player->AddSpell(power);
                ++added;
            }
        }
        spdlog::info("Camp: powers checked ({}), {} added.", reason, added);
    }

    void PollDebugOrder(RE::PlayerCharacter* player, const std::string& order)
    {
        auto& forms = F();
        if (!forms.order_primed) {
            forms.last_order = order;
            forms.order_primed = true;
            return;
        }
        if (order == forms.last_order) {
            return;
        }
        forms.last_order = order;
        const auto parts = SplitOrder(order);
        const std::string& verb = parts[0];
        if (verb == "montar") {
            Mount(player, "debug");
        } else if (verb == "levantar") {
            Strike(player, "debug");
        } else if (verb == "kit") {
            GiveKit(player, order);
        } else if (verb == "usar") {
            // usar/N/<EditorID> (Fase 10G etapa C): gives the kit if the
            // player has none, then uses it as the inventory click does.
            const std::string edid = parts.size() >= 3 ? parts[2] : "";
            std::uint32_t kit = 0;
            for (const auto& entry : Mapper::CampCatalog()) {
                if (edid == entry.editor_id) {
                    kit = entry.kit_local;
                }
            }
            if (!kit) {
                spdlog::warn("CAMP order ignored: '{}' (usar/N/<EditorID of a kit>)", order);
                return;
            }
            const int before = PlayerKitCount(player, kit);
            spdlog::info("CAMP use step=check kit={} count={}", edid, before);
            if (before <= 0 && !GiveKit(player, order)) {
                return;
            }
            spdlog::info("CAMP use step=use kit={} count={}", edid, PlayerKitCount(player, kit));
            UseKit(player, kit, "debug");
        } else if (verb == "tenda") {
            // tenda/N/<dormir|levantar|sair>: the tent menu's answer, at the
            // nearest tent, without the box the harness cannot click.
            const std::string what = parts.size() >= 3 ? parts[2] : "";
            const auto choice = what == "dormir" ? Mapper::TentChoice::Sleep
                              : what == "levantar" ? Mapper::TentChoice::Strike
                                                   : Mapper::TentChoice::Leave;
            RE::TESObjectREFR* tent = NearestTent(player);
            spdlog::info("CAMP tent step=find tent={:08X} beds={}", tent ? tent->GetFormID() : 0,
                tent ? BedsNear(tent, Config::Get().Mapper().acampamento_raio_metros).size() : 0);
            if (!tent) {
                spdlog::info("CAMP tent refused source=debug reason=no_tent_nearby");
                return;
            }
            OnTentAnswer(choice, tent->CreateRefHandle(), "debug");
        } else if (verb == "blueprint") {
            // blueprint/N follows the player; blueprint/N/x/y/graus holds the
            // anchor at a world point and heading (degrees) - Fase 10G.
            if (parts.size() >= 5) {
                try {
                    const Mapper::SiteAnchor at{ std::stof(parts[2]), std::stof(parts[3]),
                        std::stof(parts[4]) * kRadiansPerDegree };
                    Enter(player, "debug", at);
                } catch (const std::exception&) {
                    spdlog::warn("CAMP order ignored: '{}' (blueprint/N/x/y/graus with numbers)", order);
                }
            } else {
                Enter(player, "debug", std::nullopt);
            }
        } else if (verb == "girar") {
            // girar/N/graus: the turn the keys would give.
            try {
                BP().turn = parts.size() >= 3 ? std::stof(parts[2]) * kRadiansPerDegree : 0.0f;
                spdlog::info("BLUEPRINT turn source=debug degrees={}", parts.size() >= 3 ? parts[2] : "0");
            } catch (const std::exception&) {
                spdlog::warn("CAMP order ignored: '{}' (girar/N/graus)", order);
            }
        } else if (verb == "confirmar") {
            Confirm(player, "debug", false);
        } else if (verb == "cancelar") {
            EndMode("debug_cancel");
        } else if (!order.empty()) {
            spdlog::warn("CAMP order ignored: '{}' (expected montar/N, levantar/N, kit/N/<EditorID>, usar/N/<EditorID>, tenda/N/<dormir|levantar|sair>, blueprint/N[/x/y/graus], girar/N/graus, confirmar/N or cancelar/N)", order);
        }
    }

    void Mount(RE::PlayerCharacter* player, const char* source)
    {
        if (!player || !F().ready) {
            spdlog::info("CAMP mount refused source={} reason=forms_missing", source);
            return;
        }
        // The power enters the blueprint (Fase 10G, D155); the harness's
        // `montar`, and the power with bBlueprint off, mount at once.
        if (std::string_view(source) == "power" && Config::Get().Mapper().blueprint_ligado) {
            Enter(player, source, std::nullopt);
            return;
        }
        MountAt(player, source, 0);
    }

    namespace
    {
        // Mounts at once at the player: the harness `montar`, the power with
        // bBlueprint off, and a kit used with bBlueprint off (D172).
        void MountAt(RE::PlayerCharacter* player, const char* source, std::uint32_t chosen_kit)
        {
            const Gathered g = Gather(player, chosen_kit);
            if (g.plan.refusal != Mapper::MountRefusal::None) {
                LogAndNotifyRefusal(g, "CAMP mount", source);
                return;
            }
            const RE::NiPoint3 at = player->GetPosition();
            Execute(player, g, { at.x, at.y, player->GetAngleZ() }, source);
        }
    }

    void UpdateBlueprint(RE::PlayerCharacter* player, float frame_delta)
    {
        auto& b = BP();
        if (!player) {
            return;
        }
        if (!g_input_sink_registered) {
            if (auto* devices = RE::BSInputDeviceManager::GetSingleton()) {
                devices->AddEventSink(&g_input_sink);
                g_input_sink_registered = true;
                spdlog::info("Camp: blueprint input sink registered.");
            }
        }
        if (b.sweep_pending) {
            SweepGhosts(player);
        }
        if (!b.active && (KU().pending || KU().teach_pending)) {
            auto* ui = RE::UI::GetSingleton();
            if (ui && !ui->GameIsPaused()) {
                if (KU().pending) {
                    const std::uint32_t kit = KU().pending;
                    const std::string source = KU().source + "_resumed";
                    KU().pending = 0;
                    UseKit(player, kit, source.c_str());
                } else {
                    ShowLesson("frame");
                }
                return;
            }
        }
        if (!b.active || b.confirming) {
            return;
        }
        if (player->IsInCombat()) {
            EndMode("combat");
            Notify("You cannot make camp in combat.");
            return;
        }
        if (const auto* state = player->AsActorState(); state && state->IsWeaponDrawn()) {
            EndMode("weapon_drawn");
            return;
        }
        RE::TESObjectCELL* cell = player->GetParentCell();
        if (!cell || cell->IsInteriorCell() || player->GetWorldspace() != b.world) {
            EndMode("cell_change");
            return;
        }
        if (cell != b.cell) {
            // Across an exterior cell border the ghosts are made again in the
            // new cell: a reference does not change cells by moving.
            DeleteGhosts();
            b.cell = cell;
            SpawnGhosts(player);
            spdlog::info("BLUEPRINT ghosts moved cell={:08X} ghosts={}", cell->GetFormID(), b.ghosts.size());
        }
        const auto& mapper = Config::Get().Mapper();
        const float dt = std::isfinite(frame_delta) ? (std::min)(frame_delta, 0.25f) : 0.0f;
        const float direction = (b.turn_right ? 1.0f : 0.0f) - (b.turn_left ? 1.0f : 0.0f);
        b.turn += direction * mapper.blueprint_giro_graus_por_segundo * kRadiansPerDegree * dt;
        b.anchor = CurrentAnchor(player);
        const auto laid = Mapper::LayoutCamp(b.anchor, b.plan, mapper);
        MoveGhosts(player, laid);
        b.since_survey += dt;
        if (!b.verdict_known || b.since_survey >= kSurveyIntervalSeconds) {
            b.since_survey = 0.0f;
            Judge(player, laid);
        }
        StyleGhosts(b.verdict.Valid() ? 0 : 1);
    }

    void EndBlueprint(const char* reason)
    {
        EndMode(reason);
    }

    void Strike(RE::PlayerCharacter* player, const char* source)
    {
        const auto& forms = F();
        if (!player || !forms.ready) {
            spdlog::info("CAMP strike refused source={} reason=forms_missing", source);
            return;
        }
        const auto& mapper = Config::Get().Mapper();
        const auto placed = ScanPlaced(player, mapper);
        const auto plan = Mapper::PlanStrike(placed.pieces, mapper);
        if (plan.back_to_player.empty()) {
            spdlog::info("CAMP strike refused source={} reason=nothing_nearby left_behind={}", source, plan.left_behind.size());
            Notify("There is no camp of yours to break here.");
            return;
        }

        std::string ids;
        for (const auto& item : plan.back_to_player) {
            RE::TESObjectREFR* ref = placed.refs[item.index];
            player->AddObjectToContainer(forms.kit_by_local.at(item.entry->kit_local), nullptr, 1, nullptr);
            ref->Disable();
            ref->SetDelete(true);
            ids += (ids.empty() ? "" : ",") + std::string(item.entry->editor_id);
        }
        int beds = 0;
        for (RE::TESObjectREFR* bed : BedsNear(player, mapper.acampamento_raio_metros)) {
            bed->Disable();
            bed->SetDelete(true);
            ++beds;
        }
        spdlog::info("CAMP strike source={} back={} [{}] beds={} left_behind={}", source, plan.back_to_player.size(), ids,
            beds, plan.left_behind.size());
        Notify("You break camp.");
    }
}
