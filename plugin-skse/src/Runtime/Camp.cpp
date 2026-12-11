#include "Runtime/Camp.h"
#include "Runtime/BedRest.h"
#include "Runtime/WalkingStick.h"
#include "Runtime/CampPersistence.h"
#include "Runtime/Magic.h"
#include "Runtime/Shortcut.h"
#include "Runtime/Wardrobe.h"

#include "Mapper/CampPlan.h"
#include "Mapper/CampWheel.h"
#include "Runtime/Config.h"
#include "Runtime/Intro.h"
#include "Runtime/Reader.h"
#include "Runtime/Skill.h"
#include "Runtime/Tick.h"

#include <array>
#include <cmath>
#include <format>
#include <initializer_list>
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
                // Fase 12 F2 (D354, D355): a GLOB per further piece, the barrier first.
                std::vector<RE::TESGlobal*> pieces;
                RE::NiAVObject* barrier_root = nullptr; // D355: the 3D its collision went off on
                struct LoadedBeds
                {
                    const RE::NiAVObject* root = nullptr;
                    RE::FormID shell = 0;
                    struct Bed
                    {
                        const RE::NiAVObject* root = nullptr;
                        RE::FormID marker = 0;
                        unsigned int attempts = 0;
                        bool reconsidered = false;
                        bool done = false;
                    };
                    std::array<Bed, 4> beds{};
                } bed_load;
                bool expiry_deferred = false;
                bool rollback_pending = false;
                bool ready = false;
            };
            std::array<Conjured, 2> conjured{};
            std::unordered_map<RE::FormID, Mapper::ConjuredShelter> conjured_bases;
            // Fase 12 F2 (D354, D355): the furniture of the greater shelter, the barriers.
            RE::TESBoundObject* conjured_art_bed = nullptr;
            RE::TESBoundObject* conjured_art_table = nullptr;
            RE::TESBoundObject* conjured_station = nullptr;
            RE::TESBoundObject* snow_probe = nullptr;
            RE::TESGlobal* snow_probe_ref = nullptr;
            std::array<RE::TESBoundObject*, 2> barrier{}; // Small, Large (Skyrim.esm)
            std::vector<RE::ObjectRefHandle> probe_refs;  // D358: what the comparison row laid
            struct ProbeBarrier
            {
                RE::ObjectRefHandle handle;
                RE::NiAVObject* root = nullptr;
            };
            std::vector<ProbeBarrier> probe_barriers; // D358: their collision off as their 3D loads

            // Fase 10G (D155): the blueprint's ghost bases and colors.
            std::unordered_map<Mapper::ShelterGrade, RE::TESBoundObject*> ghost_tent;
            // Fase 12 E (D276): the own model's ghost, by its local id.
            std::unordered_map<std::uint32_t, RE::TESBoundObject*> own_ghost_by_local;
            std::unordered_map<Mapper::StationKind, RE::TESBoundObject*> ghost_station;
            RE::TESBoundObject* ghost_campfire = nullptr;
            RE::TESBoundObject* ghost_lined_bed = nullptr;
            std::array<RE::TESBoundObject*, 3> resized_bed_ghosts{};
            RE::TESBoundObject* resized_waxed_alchemy_ghost = nullptr;
            RE::TESBoundObject* lined_foundation = nullptr;
            RE::TESBoundObject* grounded_lined_tent = nullptr;
            RE::TESBoundObject* grounded_lined_ghost = nullptr;
            RE::TESBoundObject* grounded_lined_alchemy_ghost = nullptr;
            std::unordered_set<RE::FormID> ghost_bases;
            RE::TESEffectShader* shader_valid = nullptr;
            RE::TESEffectShader* shader_invalid = nullptr;
            bool ghosts_ready = false;

            // Fase 10G etapa C: the tent's bedroll (D173), the lesson (D175),
            // and the pitched tent's bases, which activation opens (D174).
            RE::TESBoundObject* camp_bed = nullptr;
            // Fase 12 C (D247): the player's bedroll, the first of each tent -
            // activating it opens the sleep menu (D248).
            RE::TESBoundObject* camp_bed_player = nullptr;
            // Fase 12 F (D350): the invisible beds under the Codex bedrolls,
            // the art over them (by BedArtIndex), the Codex table and the
            // clutter of the large tents; every art base, for the strike.
            RE::TESBoundObject* bed_marker = nullptr;
            RE::TESBoundObject* bed_marker_player = nullptr;
            std::array<RE::TESBoundObject*, 8> bed_art{};
            RE::TESBoundObject* table_art_waxed = nullptr;
            RE::TESBoundObject* table_art_fur = nullptr;
            RE::TESBoundObject* clutter_waxed = nullptr;
            RE::TESBoundObject* clutter_fur = nullptr;
            std::unordered_set<RE::FormID> bed_art_bases;
            std::unordered_set<RE::FormID> table_art_bases;
            std::unordered_set<RE::FormID> art_bases;
            std::unordered_set<RE::FormID> alchemy_bases; // the station FURNs the table art stands over
            std::unordered_set<RE::FormID> marker_bases;  // the two invisible beds
            // Fase 12 D (D271): the lantern inside the tent and its light.
            RE::TESBoundObject* lantern = nullptr;
            RE::TESBoundObject* lantern_light = nullptr;
            RE::TESBoundObject* cooking_stand = nullptr; // conserto rodada 10 A (D333)
            RE::TESGlobal* camp_taught = nullptr;
            std::unordered_set<RE::FormID> tent_activators;

            // Fase 12 A (D238): our own fire - the two bases, and the tracked
            // slots (3 GLOBs each: unlit ref, lit ref, since when).
            RE::TESBoundObject* fire_unlit = nullptr;
            RE::TESBoundObject* fire_lit = nullptr;
            struct FireSlot
            {
                RE::TESGlobal* unlit = nullptr;
                RE::TESGlobal* lit = nullptr;
                RE::TESGlobal* since = nullptr;
            };
            std::array<FireSlot, LW_CAMPFIRE_SLOTS> fire_slots{};
            bool fires_ready = false;
        };

        // Fase 10G etapa C (D172): a kit used while the inventory pauses the
        // game waits here for the game to run; the lesson (D175) too.
        struct KitUse
        {
            std::uint32_t pending = 0;
            Mapper::MountOption option = Mapper::MountOption::Full; // conserto rodada 10 A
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

        // D350: the order of the LW_CAMP_ART_BED_* records.
        std::size_t BedArtIndex(bool fur, bool compact, bool player)
        {
            return (fur ? 4u : 0u) + (compact ? 2u : 0u) + (player ? 0u : 1u);
        }

        bool IsPlayerBedBase(const RE::TESForm* base)
        {
            const auto& forms = F();
            return base && ((forms.camp_bed_player && base == forms.camp_bed_player)
                               || (forms.bed_marker_player && base == forms.bed_marker_player));
        }

        bool IsCompanionBedBase(const RE::TESForm* base)
        {
            const auto& forms = F();
            return base && ((forms.camp_bed && base == forms.camp_bed) || (forms.bed_marker && base == forms.bed_marker));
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
        Placed ScanPlaced(RE::TESObjectREFR* center, const Mapper::MapperParams& params, float scan_margin = 0.0f)
        {
            Placed out;
            auto* tes = RE::TES::GetSingleton();
            if (!tes) {
                return out;
            }
            const auto& forms = F();
            const RE::NiPoint3 origin = center->GetPosition();
            tes->ForEachReferenceInRange(center, params.acampamento_raio_metros * Mapper::kUnitsPerMeter + scan_margin, [&](RE::TESObjectREFR* ref) {
                if (!ref || ref->IsDisabled() || ref->IsMarkedForDeletion()) {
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

        // Conserto rodada 9 A (D305): the tent raised so its door stands on the
        // ground when the door is uphill (ValidateSite already held the limit).
        float TentLift(const Mapper::LaidPiece& piece, float z)
        {
            auto* tes = RE::TES::GetSingleton();
            if (!piece.has_door || !tes) {
                return 0.0f;
            }
            Mapper::PieceSurvey ps;
            ps.has_door = true;
            float land = 0.0f;
            if (tes->GetLandHeight(RE::NiPoint3(piece.x, piece.y, z), land) && std::isfinite(land)) {
                ps.samples[0].has_ground = true;
                ps.samples[0].ground_z = land;
            }
            if (tes->GetLandHeight(RE::NiPoint3(piece.door_x, piece.door_y, z), land) && std::isfinite(land)) {
                ps.door.has_ground = true;
                ps.door.ground_z = land;
            }
            return Mapper::TentLiftUnits(ps, Config::Get().Mapper());
        }

        // Puts `base` at a laid piece: its world x/y and angle, on the land
        // height there, or at the player's height where there is none; `lift`
        // (D305) raises it over that.
        RE::TESObjectREFR* PlaceAt(RE::PlayerCharacter* player, RE::TESBoundObject* base, const Mapper::LaidPiece& at, bool persist,
            float lift = 0.0f)
        {
            if (!base) {
                return nullptr;
            }
            const RE::NiPointer<RE::TESObjectREFR> ref = player->PlaceObjectAtMe(base, persist);
            if (!ref) {
                return nullptr;
            }
            RE::NiPoint3 position = player->GetPosition();
            position.x = at.x + at.ref_dx; // D349: 0 but for the large own tent
            position.y = at.y + at.ref_dy;
            if (at.support_z) {
                position.z = *at.support_z;
            } else if (auto* tes = RE::TES::GetSingleton()) {
                float land = 0.0f;
                if (tes->GetLandHeight(position, land) && std::isfinite(land)) {
                    position.z = land;
                }
            }
            position.z += std::isfinite(lift) ? lift : 0.0f;
            ref->SetPosition(position);
            ref->SetAngle(RE::NiPoint3(at.tilt.x, at.tilt.y, at.angle_z));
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

        float StoreRef(const RE::TESObjectREFR* ref);
        RE::TESObjectREFR* LoadRef(const RE::TESGlobal* global);
        RE::TESObjectREFR* LoadOwnedRef(const RE::TESGlobal* global, const RE::TESBoundObject* base);
        bool LiveCampRef(const RE::TESObjectREFR* ref);
        const RE::TESObjectREFR* NativeBedArt(RE::TESObjectREFR& bed);

        void PlaceWardrobeForLoaded(RE::TESObjectREFR* tent)
        {
            if (!LiveCampRef(tent) || !tent->IsDynamicForm() || !tent->IsPersistent() || !tent->Is3DLoaded()) {
                return;
            }
            const auto& forms = F();
            const auto* base = tent->GetBaseObject();
            if (!base) {
                return;
            }
            const auto shelter = forms.tent_bases.find(base->GetFormID());
            if (shelter == forms.tent_bases.end()) {
                return;
            }
            if (shelter->second.model == Mapper::TentModel::Conjurado) {
                const auto conjured = forms.conjured_bases.find(base->GetFormID());
                if (conjured == forms.conjured_bases.end()) {
                    return;
                }
                const auto& camp = forms.conjured[static_cast<std::size_t>(conjured->second)];
                if (LoadOwnedRef(camp.tent_ref, camp.tent) != tent) {
                    return;
                }
            }
            Wardrobe::Place(*tent, shelter->second);
        }

        RE::FormID ActiveConjuredTent()
        {
            for (const auto& camp : F().conjured) {
                const auto* tent = LoadOwnedRef(camp.tent_ref, camp.tent);
                if (camp.ready && LiveCampRef(tent)) {
                    return tent->GetFormID();
                }
            }
            return 0;
        }

        RE::FormID ActivePhysicalTent()
        {
            const auto& [all, lock] = RE::TESForm::GetAllForms();
            if (!all) {
                return 0;
            }
            const RE::BSReadLockGuard guard{ lock.get() };
            const auto& bases = F().tent_activators;
            // Search persistent placed refs only at the spell commit. The
            // registry includes tents in other cells and predates the co-save.
            for (const auto& [id, form] : *all) {
                if (!form || !form->IsDynamicForm() || form->GetFormType() != RE::FormType::Reference) {
                    continue;
                }
                const auto* ref = form->As<RE::TESObjectREFR>();
                const auto* base = LiveCampRef(ref) && ref->IsPersistent() ? ref->GetBaseObject() : nullptr;
                if (base && bases.contains(base->GetFormID())) {
                    return id;
                }
            }
            return 0;
        }

        bool AllowPhysicalPitch(const Mapper::MountPlan& plan, const char* source)
        {
            const auto active = plan.tent ? ActiveConjuredTent() : 0;
            if (Mapper::CanCreateCamp(plan.tent ? Mapper::CampCreation::PhysicalTent : Mapper::CampCreation::Other,
                    false, active != 0)) {
                return true;
            }
            spdlog::info("CAMP mount refused source={} reason=conjured_active tent={:08X}", source, active);
            Notify("Dismiss your conjured shelter before pitching a tent.");
            return false;
        }

        int ConjuredBedRole(RE::TESObjectREFR* ref)
        {
            const auto& camp = F().conjured[static_cast<std::size_t>(Mapper::ConjuredShelter::Maior)];
            if (!LiveCampRef(ref) || !camp.bed || ref->GetBaseObject() != camp.bed) {
                return 0;
            }
            return LiveCampRef(LoadOwnedRef(camp.tent_ref, camp.tent)) && ref == LoadOwnedRef(camp.bed_ref, camp.bed) ? 1 : 2;
        }

        void SetGlobal(RE::TESGlobal* global, float value);
        float HoursPassed();

        // --- The campfire of our own (Fase 12 A, D238-D241) ---
        //
        // Two persistent references per fire: the unlit one, placed by the
        // kit or the camp, and the lit one, placed on it when it is lit while
        // the unlit one is disabled. Going out deletes the lit one and enables
        // the unlit one again, which works with the fire in a cell that is not
        // loaded. The slot (GLOBs, D071) is what a load finds them by.

        bool IsOurFire(const RE::TESBoundObject* base)
        {
            const auto& forms = F();
            return base && forms.fires_ready && (base == forms.fire_unlit || base == forms.fire_lit);
        }

        void DeleteRef(RE::TESObjectREFR* ref)
        {
            if (ref) {
                CampPersistence::Forget(ref->GetFormID());
                ref->Disable();
                ref->SetDelete(true);
            }
        }

        int KitCount(RE::Actor* holder, RE::TESBoundObject* kit)
        {
            const auto inventory = holder->GetInventoryCounts([kit](auto& item) { return &item == kit; });
            const auto it = inventory.find(kit);
            return it == inventory.end() ? 0 : it->second;
        }

        bool ConsumePlacedKit(RE::TESObjectREFR* ref, RE::Actor* holder, const Mapper::CampCatalogEntry& entry)
        {
            auto* kit = F().kit_by_local.at(entry.kit_local);
            const int before = KitCount(holder, kit);
            if (before <= 0) {
                return false;
            }
            holder->RemoveItem(kit, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            if (KitCount(holder, kit) >= before) {
                return false;
            }
            if (entry.permanent) {
                CampPersistence::Remember(CampPersistence::KitOrigin{ ref->GetFormID(), holder->GetFormID(), entry.kit_local });
            }
            spdlog::info("CAMP kit spent placed={:08X} holder={:08X} kit={:03X} returnable={:d}",
                ref->GetFormID(), holder->GetFormID(), entry.kit_local, entry.permanent);
            return true;
        }

        bool ReturnPlacedKit(RE::PlayerCharacter* player, RE::TESObjectREFR* ref, const Mapper::CampCatalogEntry& entry, const char* source)
        {
            if (!player || !ref || ref->IsDisabled() || ref->IsMarkedForDeletion() || !entry.permanent) {
                return false;
            }
            const auto placed = ref->GetFormID();
            static std::unordered_set<RE::FormID> returning;
            if (!returning.insert(placed).second) {
                return false;
            }
            const auto origin = CampPersistence::TakeKit(placed);
            RE::Actor* holder = origin && origin->kit_local == entry.kit_local && origin->holder
                ? RE::TESForm::LookupByID<RE::Actor>(origin->holder) : nullptr;
            if (holder && (holder->IsDead() || holder->IsDisabled() || holder->IsDeleted() || holder->IsMarkedForDeletion())) {
                holder = nullptr;
            }
            auto* recipient = holder ? holder : player;
            auto* kit = F().kit_by_local.at(entry.kit_local);
            if (entry.kind == Mapper::CampPieceKind::Tent && !Wardrobe::Remove(placed)) {
                if (origin) {
                    CampPersistence::Remember(*origin);
                }
                returning.erase(placed);
                Notify("Collect your clothes before packing up this tent.");
                return false;
            }
            const int before = KitCount(recipient, kit);
            recipient->AddObjectToContainer(kit, nullptr, 1, nullptr);
            if (KitCount(recipient, kit) <= before) {
                if (origin) {
                    CampPersistence::Remember(*origin);
                }
                if (const auto shelter = F().tent_bases.find(ref->GetBaseObject()->GetFormID()); shelter != F().tent_bases.end()) {
                    Wardrobe::Place(*ref, shelter->second);
                }
                returning.erase(placed);
                spdlog::warn("CAMP kit refused placed={:08X} kit={:03X} recipient={:08X} reason=no_credit",
                    placed, entry.kit_local, recipient->GetFormID());
                return false;
            }
            DeleteRef(ref);
            returning.erase(placed);
            spdlog::info("CAMP kit returned placed={:08X} kit={:03X} holder={:08X} recipient={:08X} route={} source={}",
                placed, entry.kit_local, origin ? origin->holder : 0, recipient->GetFormID(),
                holder ? "owner" : origin ? "unavailable" : "legacy", source);
            return true;
        }

        // Both references of a slot go, and the slot is free. `state` is the
        // log word (removed, expired), `reason` why.
        void RemoveFire(int slot, const char* state, const char* reason, const char* source)
        {
            auto& s = F().fire_slots[static_cast<std::size_t>(slot)];
            RE::TESObjectREFR* unlit = LoadRef(s.unlit);
            RE::TESObjectREFR* lit = LoadRef(s.lit);
            spdlog::info("CAMP campfire {} slot={} unlit={:08X} lit={:08X} since_hours={:.3f} reason={} source={}", state, slot,
                unlit ? unlit->GetFormID() : 0, lit ? lit->GetFormID() : 0, s.since ? s.since->value : 0.0f, reason, source);
            DeleteRef(lit);
            DeleteRef(unlit);
            SetGlobal(s.unlit, 0.0f);
            SetGlobal(s.lit, 0.0f);
            SetGlobal(s.since, 0.0f);
        }

        // The slot that tracks `ref` (unlit or lit), or -1.
        int FireSlotOf(const RE::TESObjectREFR* ref)
        {
            const float key = StoreRef(ref);
            if (key < 1.0f || !F().fires_ready) {
                return -1;
            }
            const auto& slots = F().fire_slots;
            for (std::size_t i = 0; i < slots.size(); ++i) {
                if (slots[i].unlit->value == key || slots[i].lit->value == key) {
                    return static_cast<int>(i);
                }
            }
            return -1;
        }

        // A new unlit fire takes a slot; a full table lets go of the one out
        // the longest (Mapper::PickCampfireSlot), whose fire goes with it.
        int TrackFire(RE::TESObjectREFR* unlit, float now, const char* source)
        {
            auto& forms = F();
            if (!forms.fires_ready) {
                return -1;
            }
            std::vector<Mapper::CampfireSlotView> views;
            for (const auto& s : forms.fire_slots) {
                views.push_back({ s.unlit->value >= 1.0f, s.lit->value >= 1.0f, s.since->value });
            }
            const auto pick = Mapper::PickCampfireSlot(views);
            if (pick.index < 0) {
                return -1;
            }
            if (pick.evicts) {
                RemoveFire(pick.index, "removed", "cap", source);
            }
            auto& s = forms.fire_slots[static_cast<std::size_t>(pick.index)];
            SetGlobal(s.unlit, StoreRef(unlit));
            SetGlobal(s.lit, 0.0f);
            SetGlobal(s.since, now);
            return pick.index;
        }

        // Lights the fire of a slot: the lit base on the unlit one, which goes dark.
        RE::TESObjectREFR* LightFire(int slot, float now, const char* source)
        {
            auto& forms = F();
            auto& s = forms.fire_slots[static_cast<std::size_t>(slot)];
            RE::TESObjectREFR* unlit = LoadRef(s.unlit);
            if (!unlit || !forms.fire_lit) {
                spdlog::warn("CAMP campfire light failed slot={} unlit={:d} source={}", slot, unlit != nullptr, source);
                return nullptr;
            }
            const RE::NiPointer<RE::TESObjectREFR> lit = unlit->PlaceObjectAtMe(forms.fire_lit, true);
            if (!lit) {
                spdlog::warn("CAMP campfire light failed slot={} reason=place source={}", slot, source);
                return nullptr;
            }
            lit->SetPosition(unlit->GetPosition());
            lit->SetAngle(RE::NiPoint3(0.0f, 0.0f, unlit->GetAngleZ()));
            lit->Update3DPosition(true);
            unlit->Disable();
            SetGlobal(s.lit, StoreRef(lit.get()));
            SetGlobal(s.since, now);
            spdlog::info("CAMP campfire lit slot={} unlit={:08X} lit={:08X} at_hours={:.3f} burns_hours={:.2f} source={}", slot,
                unlit->GetFormID(), lit->GetFormID(), now, Config::Get().Mapper().fogueira_queima_horas, source);
            Skill::OnFire(now); // Fase 17 (D294)
            Intro::Note(Apply::IntroEvent::Campfire, source); // Fase 18
            return lit.get();
        }

        // Puts the fire of a slot out, as of `since`: the lit reference goes,
        // the unlit one is back. `state` is the log word (doused, burned_out).
        void DouseFire(int slot, float since, const char* state, const char* source)
        {
            auto& s = F().fire_slots[static_cast<std::size_t>(slot)];
            RE::TESObjectREFR* lit = LoadRef(s.lit);
            RE::TESObjectREFR* unlit = LoadRef(s.unlit);
            spdlog::info("CAMP campfire {} slot={} unlit={:08X} lit={:08X} since_hours={:.3f} goes_after_days={:.2f} source={}",
                state, slot, unlit ? unlit->GetFormID() : 0, lit ? lit->GetFormID() : 0, since,
                Config::Get().Mapper().fogueira_some_dias, source);
            DeleteRef(lit);
            if (unlit) {
                unlit->Enable(false);
            }
            SetGlobal(s.lit, 0.0f);
            SetGlobal(s.since, since);
        }

        // Our fires within `radius_m` of the player, lit or not (D241).
        std::vector<Mapper::NearbyFire> FiresNear(RE::PlayerCharacter* player, float radius_m)
        {
            std::vector<Mapper::NearbyFire> out;
            auto* tes = RE::TES::GetSingleton();
            if (!tes || !player || !F().fires_ready || !std::isfinite(radius_m) || radius_m <= 0.0f) {
                return out;
            }
            const RE::NiPoint3 origin = player->GetPosition();
            tes->ForEachReferenceInRange(player, radius_m * Mapper::kUnitsPerMeter, [&](RE::TESObjectREFR* ref) {
                if (ref && !ref->IsDisabled() && !ref->IsMarkedForDeletion() && IsOurFire(ref->GetBaseObject())) {
                    const RE::NiPoint3 at = ref->GetPosition();
                    out.push_back({ at.x, at.y, ref->GetAngleZ(), origin.GetDistance(at), at.z });
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
            return out;
        }

        RE::TESObjectREFR* NearestTent(RE::PlayerCharacter* player);
        RE::TESObjectREFR* NearestStrikeTent(RE::PlayerCharacter* player);

        // The group and what it carries, without the plan (Fase 12 B: the
        // camp wheel reads this and asks PlanMount once per slice).
        Gathered GatherGroup(RE::PlayerCharacter* player, std::uint32_t chosen_kit,
            Mapper::MountOption option = Mapper::MountOption::Full)
        {
            const auto& forms = F();
            const auto& mapper = Config::Get().Mapper();
            Gathered g;
            g.group = Group(player, mapper);
            const auto placed = ScanPlaced(player, mapper);

            const RE::TESObjectCELL* cell = player->GetParentCell();
            g.request.interior = !cell || cell->IsInteriorCell();
            g.request.camp_nearby = Mapper::CampTentNearby(placed.pieces, mapper);
            // D272: the pitched tent nearby, so a table used alone goes inside it.
            if (g.request.camp_nearby) {
                RE::TESObjectREFR* camp_tent = NearestTent(player); // F2 (D357)
                if (RE::TESObjectREFR* tent = camp_tent; tent && tent->GetBaseObject()) {
                    const auto it = forms.placed_local_by_id.find(tent->GetBaseObject()->GetFormID());
                    const auto* entry = it != forms.placed_local_by_id.end() ? Mapper::FindCampPlaced(it->second) : nullptr;
                    if (entry && entry->kind == Mapper::CampPieceKind::Tent) {
                        const RE::NiPoint3 at = tent->GetPosition();
                        const Mapper::Shelter shelter{ entry->grade, entry->material, Mapper::ModelOfPlaced(it->second), tent->GetScale() > 0.90f };
                        // D349: the camp point, off the ref of the large own tent.
                        const auto angle = tent->GetAngle();
                        const auto center = Mapper::TentCenterFromRef(at.x, at.y, angle.z, shelter, angle.x);
                        g.request.tent_nearby = Mapper::NearbyTent{ center.x, center.y, angle.z, entry->grade,
                            shelter.model, entry->material, entry->entrance_degrees, at.z };
                        g.request.tent_nearby->original_size = shelter.original_size;
                        if (entry->grade == Mapper::ShelterGrade::Especial && shelter.model == Mapper::TentModel::Proprio) {
                            const bool grounded = tent->GetBaseObject() == forms.grounded_lined_tent;
                            g.request.tent_nearby->grounded_lined = grounded;
                            if (!grounded) {
                                g.request.tent_nearby->floor = Mapper::LinedFloorFromRef(at.x, at.y, at.z, angle.x, angle.y, angle.z, shelter.original_size);
                            }
                        }
                    }
                }
                // D351: the stations standing at the camp, so a kit used alone keeps to the size.
                // Fase 12 F2 (D357): of THIS camp - each station goes to the tent
                // whose camp point is nearest it, and a neighbour camp keeps its own.
                std::vector<Mapper::GroundPoint> other_tents;
                std::vector<Mapper::StationPoint> stations;
                for (std::size_t i = 0; i < placed.pieces.size() && i < placed.refs.size(); ++i) {
                    const auto* e = Mapper::FindCampPlaced(placed.pieces[i].placed_local);
                    RE::TESObjectREFR* r = placed.refs[i];
                    if (!e || !r) {
                        continue;
                    }
                    const RE::NiPoint3 p = r->GetPosition();
                    if (e->kind == Mapper::CampPieceKind::Station) {
                        stations.push_back({ e->station, p.x, p.y });
                    } else if (e->kind == Mapper::CampPieceKind::Tent && r != camp_tent) {
                        const Mapper::Shelter s{ e->grade, e->material, Mapper::ModelOfPlaced(placed.pieces[i].placed_local), r->GetScale() > 0.90f };
                        other_tents.push_back(Mapper::TentCenterFromRef(p.x, p.y, r->data.angle.z, s, r->data.angle.x));
                    }
                }
                if (g.request.tent_nearby) {
                    g.request.stations_nearby = Mapper::StationsOfCamp(
                        { g.request.tent_nearby->x, g.request.tent_nearby->y }, other_tents, stations);
                } else {
                    for (const auto& s : stations) {
                        g.request.stations_nearby.push_back(s.station);
                    }
                }
                spdlog::info("CAMP stations of camp counted={} standing={} other_tents={}", g.request.stations_nearby.size(),
                    stations.size(), other_tents.size());
            }
            g.request.chosen_kit = chosen_kit;
            g.request.option = option; // D327, D328
            g.request.fire_nearby = Mapper::FireForPot(FiresNear(player, mapper.fogueira_panela_raio_metros), mapper);
            // D328: a fire of ours near stands for the camp fire.
            g.request.fire_existing = Mapper::NearestFire(FiresNear(player, mapper.fogueira_existente_metros));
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

            return g;
        }

        Gathered Gather(RE::PlayerCharacter* player, std::uint32_t chosen_kit = 0,
            Mapper::MountOption option = Mapper::MountOption::Full)
        {
            const auto& mapper = Config::Get().Mapper();
            const auto& thermal = Config::Get().Thermal();
            Gathered g = GatherGroup(player, chosen_kit, option);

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

        // Our bedrolls (D173; the player's too since the 12 C, D247) within
        // `radius_m` of `center`, nearest first. `player_only` keeps only the
        // player's.
        // PlaceObjectAtMe creates a ref in the spawning cell before moving
        // it to its layout position. The engine prunes cells before distance.
        constexpr float kBedCellScan = 4352.0f;

        std::vector<RE::TESObjectREFR*> BedsNear(RE::TESObjectREFR* center, float radius_m, bool player_only = false, float scan_units = 0.0f)
        {
            std::vector<std::pair<float, RE::TESObjectREFR*>> found;
            auto* tes = RE::TES::GetSingleton();
            if (!tes || !center || (!F().camp_bed && !F().camp_bed_player)) {
                return {};
            }
            const RE::NiPoint3 origin = center->GetPosition();
            const float radius = radius_m * Mapper::kUnitsPerMeter;
            tes->ForEachReferenceInRange(center, (std::max)(radius, scan_units), [&](RE::TESObjectREFR* ref) {
                const RE::TESBoundObject* base = ref ? ref->GetBaseObject() : nullptr;
                // D350: the invisible beds under the Codex bedrolls are the beds.
                const bool ours = base && (IsPlayerBedBase(base) || (!player_only && IsCompanionBedBase(base)));
                if (ours && !ref->IsDisabled() && !ref->IsMarkedForDeletion()) {
                    const float distance = origin.GetDistance(ref->GetPosition());
                    if (distance <= radius) {
                        found.emplace_back(distance, ref);
                    }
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

        // Fase 12 F (D350): the art of ours near `center` whose base is in
        // `bases` (the bedrolls, the table, the clutter), nearest first.
        std::vector<RE::TESObjectREFR*> RefsNear(RE::TESObjectREFR* center, float radius_units,
            const std::unordered_set<RE::FormID>& bases, float scan_units = 0.0f)
        {
            std::vector<std::pair<float, RE::TESObjectREFR*>> found;
            auto* tes = RE::TES::GetSingleton();
            if (!tes || !center || bases.empty()) {
                return {};
            }
            const RE::NiPoint3 origin = center->GetPosition();
            tes->ForEachReferenceInRange(center, (std::max)(radius_units, scan_units), [&](RE::TESObjectREFR* ref) {
                const RE::TESBoundObject* base = ref ? ref->GetBaseObject() : nullptr;
                if (base && bases.contains(base->GetFormID()) && !ref->IsDisabled() && !ref->IsMarkedForDeletion()) {
                    const float distance = origin.GetDistance(ref->GetPosition());
                    if (distance <= radius_units) {
                        found.emplace_back(distance, ref);
                    }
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

        void RemoveLinedFoundation(RE::TESObjectREFR* tent)
        {
            const auto& forms = F();
            if (!tent || !tent->GetBaseObject() || !forms.lined_foundation || tent->GetBaseObject() == forms.grounded_lined_tent) {
                return;
            }
            const auto shelter = forms.tent_bases.find(tent->GetBaseObject()->GetFormID());
            if (shelter == forms.tent_bases.end() || shelter->second.model != Mapper::TentModel::Proprio
                || shelter->second.grade != Mapper::ShelterGrade::Especial || shelter->second.material != Mapper::ShelterMaterial::Forrada) {
                return;
            }
            const auto at = tent->GetPosition();
            const auto center = Mapper::TentCenterFromRef(at.x, at.y, tent->GetAngleZ(), { shelter->second.grade, shelter->second.material, shelter->second.model, tent->GetScale() > 0.90f }, tent->GetAngleX());
            for (auto* candidate : RefsNear(tent, 330.0f, { forms.lined_foundation->GetFormID() }, 4096.0f)) {
                const auto pos = candidate->GetPosition();
                if (std::hypot(pos.x - center.x, pos.y - center.y) <= 8.0f && std::abs(pos.z - at.z) <= 4.0f) {
                    spdlog::info("CAMP lined foundation removed tent={:08X} ref={:08X}", tent->GetFormID(), candidate->GetFormID());
                    DeleteRef(candidate);
                }
            }
        }

        // Conserto rodada 10 A (D333): our cooking stands near `center` - the
        // stand goes with the pot it holds.
        std::vector<RE::TESObjectREFR*> StandsNear(RE::TESObjectREFR* center, float radius_m)
        {
            std::vector<RE::TESObjectREFR*> out;
            auto* tes = RE::TES::GetSingleton();
            const auto& forms = F();
            if (!tes || !center || !forms.cooking_stand) {
                return out;
            }
            tes->ForEachReferenceInRange(center, radius_m * Mapper::kUnitsPerMeter, [&](RE::TESObjectREFR* ref) {
                const RE::TESBoundObject* base = ref ? ref->GetBaseObject() : nullptr;
                if (base && base == forms.cooking_stand && !ref->IsDisabled() && !ref->IsMarkedForDeletion()) {
                    out.push_back(ref);
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
            return out;
        }

        // D271: our lanterns and their lights near `center` - packing up takes them down.
        std::vector<RE::TESObjectREFR*> LanternsNear(RE::TESObjectREFR* center, float radius_m)
        {
            std::vector<RE::TESObjectREFR*> out;
            auto* tes = RE::TES::GetSingleton();
            const auto& forms = F();
            if (!tes || !center || (!forms.lantern && !forms.lantern_light)) {
                return out;
            }
            tes->ForEachReferenceInRange(center, radius_m * Mapper::kUnitsPerMeter, [&](RE::TESObjectREFR* ref) {
                const RE::TESBoundObject* base = ref ? ref->GetBaseObject() : nullptr;
                if (base && (base == forms.lantern || base == forms.lantern_light) && !ref->IsDisabled()
                    && !ref->IsMarkedForDeletion()) {
                    out.push_back(ref);
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
            return out;
        }

        // D350: how near the Codex table art must stand for the vanilla bench
        // under it to be hidden, and how far an art piece hands its
        // activation to the bed or the station under it (game units).
        constexpr float kTableCullUnits = 120.0f;
        constexpr float kBedRouteUnits = 90.0f;

        // Exterior placement can move a ref across a grid line without
        // changing its parent cell. Widen cell discovery before testing the
        // actual distance and the measured pose of the bench/art pair.
        constexpr float kAlchemyCellScanUnits = 4096.0f;

        bool IsAlchemyPair(RE::TESObjectREFR* bench, RE::TESObjectREFR* art)
        {
            const auto& f = F();
            if (!bench || !art || !bench->GetBaseObject() || !art->GetBaseObject()
                || !f.alchemy_bases.contains(bench->GetBaseObject()->GetFormID())
                || !f.table_art_bases.contains(art->GetBaseObject()->GetFormID())) {
                return false;
            }
            if ((bench->GetBaseObject() == f.conjured_station) != (art->GetBaseObject() == f.conjured_art_table)) {
                return false;
            }
            const auto b = bench->GetPosition();
            const auto a = art->GetPosition();
            return Mapper::FitsAlchemyArt(b.x, b.y, b.z, bench->GetAngleZ(), a.x, a.y, a.z, art->GetAngleZ());
        }

        // Keep the 3D state of known pairs across attachment order and
        // cell changes. A legacy bench can stay visible with no art found.
        struct PendingBench
        {
            RE::ObjectRefHandle bench;
            RE::ObjectRefHandle art;
            const char* source;
            RE::NiAVObject* last_bench_3d = nullptr;
            RE::NiAVObject* last_art_3d = nullptr;
            RE::FormID last_art_id = 0;
            bool hidden = false;
            int idle_attempts = 0;
        };
        std::vector<PendingBench> g_pending_benches;
        bool g_scan_saved_furnishings = false;

        void TrackAlchemyPair(RE::TESObjectREFR* bench, RE::TESObjectREFR* art, const char* source)
        {
            if (!bench) {
                return;
            }
            const auto handle = bench->CreateRefHandle();
            auto existing = std::ranges::find(g_pending_benches, handle, &PendingBench::bench);
            if (existing == g_pending_benches.end()) {
                g_pending_benches.push_back({ handle, {}, source });
                existing = std::prev(g_pending_benches.end());
            }
            if (IsAlchemyPair(bench, art)) {
                existing->art = art->CreateRefHandle();
            }
            existing->source = source;
            existing->idle_attempts = 0;
        }

        RE::TESObjectREFR* BenchForAlchemyArt(RE::TESObjectREFR* art)
        {
            const auto known = std::ranges::find(g_pending_benches, art->CreateRefHandle(), &PendingBench::art);
            if (known != g_pending_benches.end()) {
                const auto bench = known->bench.get();
                if (bench && !bench->IsDisabled() && !bench->IsMarkedForDeletion() && IsAlchemyPair(bench.get(), art)) {
                    return bench.get();
                }
            }
            for (auto* bench : RefsNear(art, kTableCullUnits, F().alchemy_bases, kAlchemyCellScanUnits)) {
                if (IsAlchemyPair(bench, art)) {
                    return bench;
                }
            }
            return nullptr;
        }

        void UpdateBenchVisibility()
        {
            if (g_scan_saved_furnishings) {
                if (auto* player = RE::PlayerCharacter::GetSingleton(); player && player->GetParentCell()) {
                    g_scan_saved_furnishings = false;
                    for (auto* bench : RefsNear(player, 20.0f * Mapper::kUnitsPerMeter, F().alchemy_bases, kAlchemyCellScanUnits)) {
                        TrackAlchemyPair(bench, nullptr, "load_scan");
                    }
                    for (auto* tent : RefsNear(player, 20.0f * Mapper::kUnitsPerMeter, F().tent_activators, kAlchemyCellScanUnits)) {
                        PlaceWardrobeForLoaded(tent);
                    }
                    for (const auto& camp : F().conjured) {
                        if (camp.ready) {
                            PlaceWardrobeForLoaded(LoadOwnedRef(camp.tent_ref, camp.tent));
                        }
                    }
                }
            }
            std::erase_if(g_pending_benches, [](PendingBench& pending) {
                const auto ref = pending.bench.get();
                if (!ref || ref->IsDisabled() || ref->IsMarkedForDeletion()) {
                    return true;
                }
                auto art = pending.art.get();
                if (!art || art->IsDisabled() || art->IsMarkedForDeletion() || !IsAlchemyPair(ref.get(), art.get())) {
                    pending.art = {};
                    for (auto* table : RefsNear(ref.get(), kTableCullUnits, F().table_art_bases, kAlchemyCellScanUnits)) {
                        if (IsAlchemyPair(ref.get(), table)) {
                            pending.art = table->CreateRefHandle();
                            break;
                        }
                    }
                    art = pending.art.get();
                }
                auto* bench_3d = ref->Get3D();
                auto* art_3d = art ? art->Get3D() : nullptr;
                const auto visibility = Mapper::AlchemyVisibilityOf(bench_3d != nullptr, art_3d != nullptr);
                const bool hide = visibility == Mapper::AlchemyVisibility::HideBench;
                const bool restore = pending.hidden && bench_3d && pending.last_bench_3d == bench_3d && !hide;
                if (bench_3d && (hide || restore) && bench_3d->GetAppCulled() != hide) {
                    bench_3d->SetAppCulled(hide);
                }
                const auto art_id = art ? art->GetFormID() : 0;
                if (hide != pending.hidden || art_id != pending.last_art_id
                    || bench_3d != pending.last_bench_3d || art_3d != pending.last_art_3d) {
                    const float distance = art ? art->GetPosition().GetDistance(ref->GetPosition()) : -1.0f;
                    spdlog::info("CAMP alchemy pair bench={:08X} art={:08X} distance={:.1f} bench_3d={:d} art_3d={:d} culled={:d} source={}",
                        ref->GetFormID(), art_id, distance, bench_3d != nullptr, art_3d != nullptr, hide, pending.source);
                }
                pending.last_art_id = art_id;
                pending.last_bench_3d = bench_3d;
                pending.last_art_3d = art_3d;
                pending.hidden = hide;
                if (art && (bench_3d || art_3d)) {
                    pending.idle_attempts = 0;
                    return false;
                }
                if (++pending.idle_attempts < 8) {
                    return false;
                }
                spdlog::info("CAMP alchemy pair wait_end bench={:08X} art={:08X} reason={} source={} attempts={}",
                    ref->GetFormID(), art_id, art ? "both_unloaded" : "no_matching_art", pending.source, pending.idle_attempts);
                return true;
            });
        }

        void LogAndNotifyRefusal(const Gathered& g, const char* what, const char* source)
        {
            spdlog::info("{} refused source={} reason={} group={} kits={} firewood_holders={}", what, source,
                Mapper::ToString(g.plan.refusal), g.group.size(), g.request.kits.size(), g.request.firewood.size());
            if (const std::string shortline = Mapper::FirewoodShortLine(g.plan); !shortline.empty()) {
                spdlog::info("CAMP campfire refused reason=firewood {} holders={} source={}", shortline, g.request.firewood.size(), source);
            }
            Notify(g.plan.refusal == Mapper::MountRefusal::AlreadyCamped ? "You have already made camp here."
                   : g.plan.refusal == Mapper::MountRefusal::Interior    ? "You cannot make camp indoors."
                                                                         : Mapper::MountMessage(g.plan).c_str());
        }

        void Execute(RE::PlayerCharacter* player, const Gathered& g, const Mapper::SiteAnchor& anchor, const char* source,
            const std::vector<Mapper::LaidPiece>& laid)
        {
            const auto& forms = F();
            const auto& mapper = Config::Get().Mapper();
            const auto& plan = g.plan;
            if (!AllowPhysicalPitch(plan, source)) {
                return;
            }
            const auto lined_floor = (Mapper::HasLinedFloor(plan) || Mapper::HasFittedWaxedFloor(plan)) ? laid.front().floor : std::nullopt;
            const bool grounded = Mapper::HasLinedFloor(plan) && laid.front().grounded_lined;
            const bool lined = grounded || lined_floor.has_value();
            if (grounded && (!forms.grounded_lined_tent || !laid.front().support_z)) {
                spdlog::warn("CAMP grounded lined placement refused: model or entry support unavailable");
                Notify("The large lined tent could not be set up here.");
                return;
            }

            std::string tent_id = "-";
            int tent_holder = -1;
            RE::FormID bed_id = 0;
            int firewood_used = 0;
            bool campfire = false;
            int stations = 0;
            std::string station_ids;
            std::string taken;
            const auto log_take = [&taken](const Mapper::MountTake& take) {
                taken += std::format("{}{}x1@{}", taken.empty() ? "" : ",", take.entry->editor_id, take.holder);
            };
            for (const auto& piece : laid) {
                if (piece.role == Mapper::LaidRole::Tent && plan.tent) {
                    const auto& entry = *plan.tent->entry;
                    // D278: the own model's ACTI when iModeloTenda picks it and it resolved.
                    const bool own_art = plan.tent_model == Mapper::TentModel::Proprio && entry.own_placed_local != 0
                                      && forms.placed_by_local.contains(entry.own_placed_local);
                    const float lift = piece.support_z ? 0.0f : TentLift(piece, player->GetPosition().z);
                    if (lift > 0.0f) {
                        spdlog::info("CAMP tent lifted units={:.1f} reason=door_uphill", lift);
                    }
                    auto* tent_base = grounded ? forms.grounded_lined_tent
                        : forms.placed_by_local.at(own_art ? entry.own_placed_local : entry.placed_local);
                    if (RE::TESObjectREFR* tent_ref = PlaceAt(player, tent_base, piece, true, lift)) {
                        // D244: the larger tents are the same art, scaled.
                        if (piece.scale != 1.0f) {
                            tent_ref->SetScale(piece.scale);
                        }
                        if (grounded) {
                            const auto angle = tent_ref->GetAngle();
                            const auto at = tent_ref->GetPosition();
                            spdlog::info("CAMP grounded lined shell ref={:08X} pivot=({:.1f},{:.1f},{:.1f}) pitch={:.4f} roll={:.4f} yaw={:.4f}",
                                tent_ref->GetFormID(), at.x, at.y, at.z, angle.x, angle.y, angle.z);
                        } else if (lined_floor) {
                            const auto angles = tent_ref->GetAngle();
                            const auto* root = tent_ref->Get3D();
                            const auto& floor = *lined_floor;
                            const float norm = std::hypot(1.0f, floor.grade_x, floor.grade_y);
                            const float root_alignment = root ? (
                                -floor.grade_x * root->world.rotate.entry[0][2] - floor.grade_y * root->world.rotate.entry[1][2]
                                + root->world.rotate.entry[2][2]) / norm : -1.0f;
                            spdlog::info("CAMP lined rotation pitch={:.4f} roll={:.4f} yaw={:.4f} root_loaded={:d} root_normal_dot={:.4f}",
                                angles.x, angles.y, angles.z, root != nullptr, root_alignment);
                        }
                        tent_id = entry.editor_id;
                        tent_holder = plan.tent->holder;
                        // The bedrolls inside (D173, D247): persistent, as the
                        // tent - breaking camp finds them again by their base.
                        // The first is the player's: it opens the sleep menu.
                        int beds = 0;
                        // Fase 12 F (D350): the Codex bedroll over an invisible
                        // bed; the vanilla one in the Nordic and makeshift tents.
                        const bool fur = entry.material == Mapper::ShelterMaterial::Forrada;
                        const auto bed_art = Mapper::BedArtOf(entry.grade, plan.tent_model);
                        const float bed_lift = Mapper::BedSpotLiftUnits(entry.grade, plan.tent_model);
                        std::vector<RE::TESObjectREFR*> beds_placed;
                        std::vector<CampPersistence::BedLink> bed_links;
                        bool missing_lined_art = false;
                        auto beds_layout = Mapper::LayoutBeds(anchor, plan, mapper);
                        if (lined) {
                            beds_layout.clear();
                            for (const auto& laid_piece : laid) {
                                if (laid_piece.role == Mapper::LaidRole::Bed) {
                                    beds_layout.push_back(laid_piece);
                                }
                            }
                        }
                        for (auto bed : beds_layout) {
                            if (own_art && entry.grade == Mapper::ShelterGrade::Improvisada && piece.floor) {
                                Mapper::SeatOnFloor(bed, *piece.floor, bed_lift);
                                spdlog::info("CAMP makeshift bed xy=({:.1f},{:.1f}) support={:.1f} slope={:.2f}",
                                    bed.x, bed.y, *bed.support_z, piece.floor->SlopeDegrees());
                            }
                            const bool mine = bed.index == 0;
                            RE::TESBoundObject* art = bed_art == Mapper::BedArt::Vanilla
                                ? nullptr
                                : forms.bed_art[BedArtIndex(fur, bed_art == Mapper::BedArt::Compact, mine)];
                            RE::TESBoundObject* marker = mine ? forms.bed_marker_player : forms.bed_marker;
                            RE::TESObjectREFR* ref = nullptr;
                            if (art && marker) {
                                auto* visible = PlaceAt(player, art, bed, true, bed.floor ? 0.0f : bed_lift);
                                beds_placed.push_back(visible);
                                missing_lined_art |= visible == nullptr;
                                const auto off = Mapper::BedMarkerOffsetOf(bed_art);
                                const auto at = Mapper::BedMarkerPose(bed, bed_art);
                                ref = PlaceAt(player, marker, at, true, bed.floor ? 0.0f : bed_lift + off.up);
                                if (visible && ref) {
                                    bed_links.push_back({ visible->GetFormID(), ref->GetFormID(), tent_ref->GetFormID(),
                                        static_cast<std::uint32_t>(bed.index) });
                                }
                            } else {
                                missing_lined_art = true;
                                RE::TESBoundObject* base = mine && forms.camp_bed_player ? forms.camp_bed_player : forms.camp_bed;
                                ref = PlaceAt(player, base, bed, true, bed.floor ? 0.0f : bed_lift);
                            }
                            if (ref) {
                                beds_placed.push_back(ref);
                                if (lined) {
                                    const auto pos = ref->GetPosition();
                                    spdlog::info("CAMP lined bed index={} art=({:.1f},{:.1f},{:.1f}) marker=({:.1f},{:.1f},{:.1f}) pitch={:.3f} roll={:.3f} yaw={:.3f}",
                                        bed.index, bed.x, bed.y, bed.support_z.value_or(pos.z), pos.x, pos.y, pos.z,
                                        bed.tilt.x, bed.tilt.y, bed.angle_z);
                                }
                                if (mine) {
                                    bed_id = ref->GetFormID();
                                }
                                ++beds;
                            }
                        }
                        if (lined && (beds != entry.beds || missing_lined_art)) {
                            for (auto* bed_ref : beds_placed) {
                                DeleteRef(bed_ref);
                            }
                            DeleteRef(tent_ref);
                            spdlog::warn("CAMP lined tent rollback reason=bed_placement count={} of {} source={}", beds, entry.beds, source);
                            Notify("The bedrolls could not be set up here.");
                            return;
                        }
                        if (!ConsumePlacedKit(tent_ref, g.group[plan.tent->holder], entry)) {
                            for (auto* bed : beds_placed) {
                                DeleteRef(bed);
                            }
                            DeleteRef(tent_ref);
                            spdlog::warn("CAMP tent rollback reason=kit_not_consumed source={}", source);
                            Notify("The camping kit is unavailable.");
                            return;
                        }
                        log_take(*plan.tent);
                        for (const auto link : bed_links) {
                            CampPersistence::Remember(link);
                        }
                        if (const auto shelter = forms.tent_bases.find(tent_base->GetFormID()); shelter != forms.tent_bases.end()) {
                            Wardrobe::Place(*tent_ref, shelter->second);
                        }
                        spdlog::info("CAMP beds art={} lift={:.1f} material={}", Mapper::ToString(bed_art), bed_lift,
                            fur ? "fur" : "waxed");
                        // The clutter shares the shell's XY origin, but sits at the back.
                        if (own_art && entry.grade == Mapper::ShelterGrade::Especial) {
                            if (RE::TESBoundObject* clutter = fur ? forms.clutter_fur : forms.clutter_waxed) {
                                if (!grounded || piece.companion_support_z) {
                                    auto at = piece;
                                    if (grounded) {
                                        at.support_z = piece.companion_support_z;
                                    }
                                    RE::TESObjectREFR* c = PlaceAt(player, clutter, at, true, grounded ? 0.0f : lift);
                                    if (c) c->SetScale(piece.scale);
                                    spdlog::info("CAMP clutter placed ref={:08X} support={} z={:.1f}",
                                        c ? c->GetFormID() : 0, grounded ? "rear_ground" : "shell",
                                        c ? c->GetPosition().z : 0.0f);
                                } else {
                                    spdlog::info("CAMP clutter skipped reason=no_rear_support");
                                }
                            }
                        }
                        // Fase 12 C item 7: what was pitched, and where one sleeps.
                        spdlog::info("CAMP tent type={} grade={} material={} model={} scale={:.2f} beds={} of {} player_bed={:08X} sleep_on=player_bag source={}",
                            entry.editor_id, Mapper::ToString(entry.grade), Mapper::ToString(entry.material),
                            own_art ? "proprio" : "atual", piece.scale, beds,
                            entry.beds, bed_id, source);
                        // Fase 12 D (D271): a lit lantern inside the permanent tent.
                        if (auto lantern = Mapper::LayoutLantern(anchor, plan, mapper);
                            lantern && forms.lantern && forms.lantern_light) {
                            if (lined_floor) {
                                lantern->support_z = lined_floor->At(lantern->x, lantern->y);
                            }
                            RE::TESObjectREFR* art = PlaceAt(player, forms.lantern, *lantern, true);
                            RE::TESObjectREFR* light = PlaceAt(player, forms.lantern_light, *lantern, true);
                            if (light) {
                                RE::NiPoint3 at = light->GetPosition();
                                at.z += (std::max)(0.0f, mapper.luz_altura_metros) * Mapper::kUnitsPerMeter;
                                light->SetPosition(at);
                                light->Update3DPosition(true);
                            }
                            spdlog::info("CAMP lantern placed art={:08X} light={:08X} at=({:.1f},{:.1f}) source={}",
                                art ? art->GetFormID() : 0, light ? light->GetFormID() : 0, lantern->x, lantern->y, source);
                        }
                    } else if (lined) {
                        spdlog::warn("CAMP lined tent refused reason=tent_placement source={}", source);
                        Notify("The tent could not be set up here.");
                        return;
                    }
                } else if (piece.role == Mapper::LaidRole::Campfire) {
                    // D238: our own fire, persistent - its slot finds it again after a load.
                    if (RE::TESObjectREFR* fire = forms.fires_ready ? PlaceAt(player, forms.fire_unlit, piece, true) : nullptr) {
                        if (plan.campfire_kit && plan.campfire_kit->entry &&
                            !ConsumePlacedKit(fire, g.group[plan.campfire_kit->holder], *plan.campfire_kit->entry)) {
                            DeleteRef(fire);
                            spdlog::warn("CAMP campfire rollback reason=kit_not_consumed source={}", source);
                            continue;
                        }
                        if (plan.campfire_kit) {
                            log_take(*plan.campfire_kit);
                        }
                        for (const auto& take : plan.firewood_takes) {
                            g.group[take.holder]->RemoveItem(forms.firewood, take.count, RE::ITEM_REMOVE_REASON::kRemove,
                                nullptr, nullptr);
                            firewood_used += take.count;
                        }
                        campfire = true;
                        const auto pos = fire->GetPosition();
                        spdlog::info("CAMP fire pose pos=({:.1f},{:.1f},{:.1f}) yaw={:.3f}", pos.x, pos.y, pos.z, fire->GetAngleZ());
                        const float now = HoursPassed();
                        const int slot = TrackFire(fire, now, source);
                        spdlog::info("CAMP campfire placed slot={} unlit={:08X} kit={:d} firewood={} lit_now={:d} source={}", slot,
                            fire->GetFormID(), plan.campfire_kit.has_value(), firewood_used, plan.campfire_lit, source);
                        if (plan.campfire_lit && slot >= 0) {
                            LightFire(slot, now, source);
                        }
                    }
                } else if (piece.role == Mapper::LaidRole::Station) {
                    const auto& take = plan.stations[static_cast<std::size_t>(piece.index)];
                    const auto& entry = *take.entry;
                    // A permanente persiste: levantar precisa acha-la de novo. A
                    // descartavel fica no chao, e nao ha motivo para pesar no save.
                    // D350: the Codex table ahead of the alchemy station, placed
                    // first so the station finds it when its 3D loads.
                    RE::TESObjectREFR* alchemy_art = nullptr;
                    if (entry.station == Mapper::StationKind::Alchemy) {
                        const bool fur_table = plan.tent ? plan.tent->entry->material == Mapper::ShelterMaterial::Forrada
                                             : plan.station_tent && plan.station_tent->material == Mapper::ShelterMaterial::Forrada;
                        if (RE::TESBoundObject* table = fur_table ? forms.table_art_fur : forms.table_art_waxed) {
                            const auto at = Mapper::AlchemyArtPose(piece);
                            alchemy_art = PlaceAt(player, table, at, entry.permanent);
                            spdlog::info("CAMP table art placed ref={:08X} material={} support_z={:.1f} pitch={:.3f} roll={:.3f}",
                                alchemy_art ? alchemy_art->GetFormID() : 0, fur_table ? "fur" : "waxed",
                                at.support_z.value_or(0.0f), at.tilt.x, at.tilt.y);
                        }
                    }
                    if (RE::TESObjectREFR* station_ref = PlaceAt(player, forms.placed_by_local.at(entry.placed_local), piece, entry.permanent)) {
                        if (!ConsumePlacedKit(station_ref, g.group[take.holder], entry)) {
                            DeleteRef(station_ref);
                            DeleteRef(alchemy_art);
                            spdlog::warn("CAMP station rollback reason=kit_not_consumed source={}", source);
                            continue;
                        }
                        log_take(take);
                        if (entry.station == Mapper::StationKind::Alchemy) {
                            TrackAlchemyPair(station_ref, alchemy_art, "placed");
                        }
                        if (entry.station == Mapper::StationKind::Cooking && forms.cooking_stand) {
                            auto* stand = PlaceAt(player, forms.cooking_stand, piece, entry.permanent);
                            const auto pos = station_ref->GetPosition();
                            spdlog::info("CAMP cooking pose pos=({:.1f},{:.1f},{:.1f}) yaw={:.3f} stand={:08X}",
                                pos.x, pos.y, pos.z, station_ref->GetAngleZ(), stand ? stand->GetFormID() : 0);
                        }
                        ++stations;
                        station_ids += (station_ids.empty() ? "" : ",") + std::string(entry.editor_id);
                    } else if (alchemy_art) {
                        DeleteRef(alchemy_art);
                    }
                }
            }

            spdlog::info("CAMP mount source={} tent={} holder={} bed={:08X} materials={} campfire={:d} firewood={} stations={} [{}] chosen={} chosen_used={:d} taken=[{}] group={} heading={:.3f} anchor=({:.1f},{:.1f})",
                source, tent_id, tent_holder, bed_id, Describe(plan.material_scores), campfire, firewood_used, stations,
                station_ids.empty() ? "-" : station_ids, KitName(g.request.chosen_kit), plan.chosen_used,
                taken.empty() ? "-" : taken, g.group.size(), anchor.heading, anchor.x, anchor.y);
            Skill::OnMount(HoursPassed()); // Fase 17 (D294)
            if (tent_id != "-") {
                Intro::Note(Apply::IntroEvent::Tent, source); // Fase 18
            }
            // D231: the campfire that did not go up, with what there was and what is missing.
            if (const std::string shortline = Mapper::FirewoodShortLine(plan); !shortline.empty()) {
                spdlog::info("CAMP campfire refused reason=firewood {} holders={} source={}", shortline, g.request.firewood.size(), source);
            }
            // D329: whose pack it came from, when it was not the player.
            std::vector<std::string> names;
            for (const int holder : Mapper::FollowerHoldersOf(plan)) {
                if (holder < static_cast<int>(g.group.size()) && g.group[holder]) {
                    const char* name = g.group[holder]->GetDisplayFullName();
                    names.emplace_back(name ? name : "");
                }
            }
            if (!names.empty()) {
                spdlog::info("CAMP mount followers={} option={} fire_kept={:d}", names.size(), Mapper::ToString(g.request.option),
                    plan.fire_kept);
            }
            Notify((Mapper::MountMessage(plan) + Mapper::FollowerTakesLine(names)).c_str());
        }

        // --- The blueprint (Fase 10G, D155) ---

        // Vanilla Skyrim.esm effect shaders: the blue and the red ghost membrane.
        constexpr RE::FormID kGhostShaderValid = 0x03B6CB;   // GhostFXShader
        constexpr RE::FormID kGhostShaderInvalid = 0x0FE68C; // GhostRedFXShader
        // The site is surveyed ten times a second, not every frame: each
        // survey is five land reads and five rays per piece.
        constexpr float kSurveyIntervalSeconds = 0.1f;
        constexpr float kLinedSurveyIntervalSeconds = 0.2f;
        // The obstacle ray starts this far above the ground: what is taller
        // (a tree's crown) is caught by its trunk, lower down.
        constexpr float kObstacleRayTopMeters = 3.0f;
        constexpr float kRadiansPerDegree = 0.0174532925f;
        // A ghost a save carried is swept within this radius on load.
        constexpr float kSweepRadiusMeters = 100.0f;

        struct Ghost
        {
            RE::ObjectRefHandle handle;
            // D229: the 3D the non-collidable layer was put on; a new 3D gets it again.
            RE::NiAVObject* collision_root = nullptr;
            int color = -1; // 0 valid, 1 invalid
        };

        struct BlueprintState
        {
            bool active = false;
            bool confirming = false;
            bool confirm_tent_only = false;
            bool fixed = false; // the harness gave the anchor
            Mapper::SiteAnchor fixed_anchor;
            float turn = 0.0f;
            Mapper::MountPlan plan;
            std::vector<Ghost> ghosts;
            Mapper::SiteAnchor anchor;
            RE::TESWorldSpace* world = nullptr;
            RE::TESObjectCELL* cell = nullptr;
            Mapper::SiteVerdict verdict;
            Mapper::SiteSurvey survey;
            bool verdict_known = false;
            float since_survey = 0.0f;
            bool turn_left = false;
            bool turn_right = false;
            bool sweep_pending = false;
            std::string source;
            std::uint32_t chosen_kit = 0; // Fase 10G etapa C: the kit used, 0 = the power
            Mapper::MountOption option = Mapper::MountOption::Full; // D327, D328
            bool suspended = false; // D207: put away for a save or the system menu; comes back on its own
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
            case Mapper::SiteRefusal::DoorSlope: return "The tent door would sink into the slope there."; // D305
            case Mapper::SiteRefusal::FoundationGap: return "The ground drops too far below the tent here.";
            default: return "You cannot make camp there.";
            }
        }

        RE::TESBoundObject* GhostBase(const Mapper::MountPlan& plan, const Mapper::LaidPiece& piece)
        {
            const auto& forms = F();
            if (piece.role == Mapper::LaidRole::Tent && plan.tent && plan.tent->entry) {
                if (Mapper::HasLinedFloor(plan)) {
                    return forms.grounded_lined_ghost;
                }
                if (plan.tent_model == Mapper::TentModel::Proprio) {
                    const auto own = forms.own_ghost_by_local.find(plan.tent->entry->own_ghost_local);
                    if (own != forms.own_ghost_by_local.end()) {
                        return own->second;
                    }
                }
                const auto it = forms.ghost_tent.find(plan.tent->entry->grade);
                return it == forms.ghost_tent.end() ? nullptr : it->second;
            }
            if (piece.role == Mapper::LaidRole::Campfire) {
                return forms.ghost_campfire;
            }
            if (piece.role == Mapper::LaidRole::Bed) {
                const auto& entry = *plan.tent->entry;
                const bool fur = entry.material == Mapper::ShelterMaterial::Forrada;
                const bool compact = entry.grade == Mapper::ShelterGrade::Especial;
                if (!fur) {
                    return forms.resized_bed_ghosts[compact ? 2 : 1];
                }
                if (compact) {
                    return forms.resized_bed_ghosts[0];
                }
                return forms.ghost_lined_bed;
            }
            if (piece.role == Mapper::LaidRole::Station && piece.index >= 0
                && static_cast<std::size_t>(piece.index) < plan.stations.size() && plan.stations[piece.index].entry) {
                const auto kind = plan.stations[piece.index].entry->station;
                const bool resized_existing = plan.station_tent && !plan.station_tent->original_size
                    && plan.station_tent->model == Mapper::TentModel::Proprio
                    && Mapper::OwnShellScale(plan.station_tent->grade) < 1.0f;
                if (kind == Mapper::StationKind::Alchemy &&
                    (piece.on_planned_floor || piece.grounded_lined || Mapper::HasResizedTent(plan) || resized_existing)) {
                    const auto material = plan.tent ? plan.tent->entry->material : plan.station_tent->material;
                    return material == Mapper::ShelterMaterial::Forrada
                        ? forms.grounded_lined_alchemy_ghost : forms.resized_waxed_alchemy_ghost;
                }
                const auto it = forms.ghost_station.find(kind);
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

        // The complete ray lets old preview bodies and actors be filtered
        // while still evaluating the highest remaining physical contact.
        Mapper::SiteSample ReadSiteSample(const RE::NiPoint3& at, const char* purpose,
            std::optional<float> finished_floor = std::nullopt, bool allow_static_support = true, bool require_contact = false)
        {
            Mapper::SiteSample sample;
            sample.x = at.x;
            sample.y = at.y;
            sample.purpose = purpose;
            auto* tes = RE::TES::GetSingleton();
            auto* cell = tes ? tes->GetCell(at) : nullptr;
            RE::bhkWorld* world = cell ? cell->GetbhkWorld() : nullptr;
            if (!world || !cell->IsAttached() || !tes->GetLandHeight(at, sample.land_z) || !std::isfinite(sample.land_z)) {
                return sample;
            }
            sample.has_ground = true;
            sample.ground_z = finished_floor.value_or(sample.land_z);
            const float scale = RE::bhkWorld::GetWorldScale();
            const float top = sample.ground_z + kObstacleRayTopMeters * Mapper::kUnitsPerMeter;
            const float bottom = sample.ground_z - 10.0f;
            RE::bhkPickData pick;
            RE::hkpAllRayHitCollector hits;
            pick.allRayHitCollector = &hits;
            pick.rayInput.from = RE::hkVector4(at.x * scale, at.y * scale, top * scale, 0.0f);
            pick.rayInput.to = RE::hkVector4(at.x * scale, at.y * scale, bottom * scale, 0.0f);
            pick.rayInput.filterInfo.SetCollisionLayer(RE::COL_LAYER::kLOS);
            {
                RE::BSReadLockGuard lock(world->worldLock);
                world->PickObject(pick);
                std::optional<Mapper::SiteContact> nearest;
                const auto consider = [&](const RE::hkpWorldRayCastOutput& hit) {
                    const auto* solid = hit.rootCollidable;
                    if (!solid || !(hit.hitFraction >= 0.0f && hit.hitFraction < 1.0f)) {
                        return;
                    }
                    const auto layer = solid->GetCollisionLayer();
                    const auto* ref = RE::TESHavokUtilities::FindCollidableRef(*solid);
                    const auto* base = ref ? ref->GetBaseObject() : nullptr;
                    const auto base_id = base ? base->GetFormID() : 0;
                    using Kind = Mapper::SiteContactKind;
                    Kind kind = Kind::Obstruction;
                    if (F().ghost_bases.contains(base_id) || (ref && ref->Is(RE::FormType::ActorCharacter))
                        || layer == RE::COL_LAYER::kBiped || layer == RE::COL_LAYER::kBipedNoCC
                        || layer == RE::COL_LAYER::kCharController || layer == RE::COL_LAYER::kDeadBip) {
                        kind = Kind::Ignore;
                    } else if (!ref && (layer == RE::COL_LAYER::kTerrain || layer == RE::COL_LAYER::kGround)) {
                        kind = Kind::Land;
                    } else if (allow_static_support && base && base->Is(RE::FormType::Static)
                        && (layer == RE::COL_LAYER::kStatic || layer == RE::COL_LAYER::kTerrain || layer == RE::COL_LAYER::kGround)) {
                        kind = Kind::FixedSurface;
                    }
                    float normal[4];
                    _mm_storeu_ps(normal, hit.normal.quad);
                    Mapper::ConsiderSiteContact(nearest, sample,
                        { kind, std::lerp(top, bottom, hit.hitFraction), normal[2], static_cast<int>(layer),
                            ref ? ref->GetFormID() : 0, base_id, normal[0], normal[1] });
                };
                for (const auto& hit : hits.hits) {
                    consider(hit);
                }
                if (hits.hits.empty()) {
                    consider(pick.rayOutput);
                }
                if (nearest) {
                    Mapper::ApplySiteContact(sample, *nearest, finished_floor.has_value(), Config::Get().Mapper());
                } else if (require_contact) {
                    sample.has_ground = false;
                }
            }
            float water = 0.0f;
            if (cell->GetWaterHeight(at, water) && std::isfinite(water)) {
                sample.water_z = water;
                sample.water_depth_m = (std::max)(0.0f, water - sample.ground_z) / Mapper::kUnitsPerMeter;
            }
            return sample;
        }

        enum class SurveyFloor { None, GroundedLined, FittedWaxed, FittedSpectral };

        SurveyFloor FloorFor(const Mapper::MountPlan& plan)
        {
            if (Mapper::HasLinedFloor(plan)) {
                return SurveyFloor::GroundedLined;
            }
            return Mapper::HasFittedWaxedFloor(plan) ? SurveyFloor::FittedWaxed : SurveyFloor::None;
        }

        Mapper::SiteSurvey Survey(RE::PlayerCharacter* player, const std::vector<Mapper::LaidPiece>& laid,
            const Mapper::SiteAnchor& anchor, SurveyFloor floor_type = SurveyFloor::None, bool allow_static_support = true)
        {
            Mapper::SiteSurvey survey;
            RE::TESObjectCELL* cell = player->GetParentCell();
            survey.interior = !cell || cell->IsInteriorCell();
            survey.in_combat = player->IsInCombat();
            const RE::NiPoint3 at = player->GetPosition();
            survey.distance_to_player_m = std::hypot(anchor.x - at.x, anchor.y - at.y) / Mapper::kUnitsPerMeter;
            if (floor_type != SurveyFloor::None) {
                survey.lined_anchor = anchor;
                survey.grounded_lined = floor_type == SurveyFloor::GroundedLined;
                survey.fitted_floor = !survey.grounded_lined;
                const bool spectral = floor_type == SurveyFloor::FittedSpectral;
                const auto floor = Mapper::LinedFloorPoints(anchor, laid, spectral);
                const auto approach = Mapper::LinedApproachPoints(anchor, laid.front().scale, spectral);
                std::vector<Mapper::SiteSample> samples;
                samples.reserve(floor.size() + approach.size() + 1);
                for (std::size_t i = 0; i < floor.size(); ++i) {
                    const char* purpose = i < 49 ? "floor" : i < 52 ? "sill" : "bed";
                    samples.push_back(ReadSiteSample(RE::NiPoint3(floor[i].x, floor[i].y, at.z),
                        purpose, std::nullopt, allow_static_support, true));
                }
                for (const auto& point : approach) {
                    samples.push_back(ReadSiteSample(RE::NiPoint3(point.x, point.y, at.z),
                        "approach", std::nullopt, allow_static_support, true));
                }
                if (survey.grounded_lined) {
                    const auto rear = Mapper::GroundedClutterPoint(laid.front());
                    samples.push_back(ReadSiteSample(RE::NiPoint3(rear.x, rear.y, at.z),
                        "rear_clutter", std::nullopt, allow_static_support, true));
                }
                Mapper::ConfirmLinedSupports(samples, Config::Get().Mapper());
                survey.lined_floor.assign(samples.begin(), samples.begin() + floor.size());
                std::copy_n(samples.begin() + floor.size(), approach.size(), survey.lined_approach.begin());
                if (survey.grounded_lined) {
                    survey.lined_clutter = samples.back();
                }
            }
            std::optional<float> fire_support;
            for (const auto& piece : laid) {
                Mapper::PieceSurvey ps;
                ps.role = piece.role;
                ps.footprint_m = piece.footprint_m;
                if (piece.role == Mapper::LaidRole::Bed) {
                    survey.pieces.push_back(ps);
                    continue;
                }
                if (piece.on_existing_fire) {
                    // D241: the pot on a fire already standing - the fire is
                    // the ground it sits on, and nothing there to read.
                    for (auto& sample : ps.samples) {
                        sample.has_ground = true;
                        sample.ground_z = piece.support_z.value_or(at.z);
                    }
                    survey.pieces.push_back(ps);
                    continue;
                }
                auto points = Mapper::FootprintSamples(piece);
                std::optional<float> parent_support;
                auto plane = piece.floor;
                if (piece.follows_fire) {
                    parent_support = fire_support;
                }
                if (piece.grounded_lined || (survey.grounded_lined && piece.on_planned_floor)) {
                    ps.has_grounded_alchemy = true;
                    const auto art = Mapper::AlchemyArtPose(piece);
                    const float s = std::sin(art.angle_z), c = std::cos(art.angle_z);
                    const std::array<Mapper::FootprintPoint, Mapper::kFootprintSamples> offsets{
                        Mapper::FootprintPoint{0.0f, 0.0f}, { -70.0f, -28.0f }, { 70.0f, -28.0f },
                        { -70.0f, 28.0f }, { 70.0f, 28.0f }
                    };
                    for (std::size_t j = 0; j < offsets.size(); ++j) {
                        const auto& offset = offsets[j];
                        ps.alchemy_art[j] = ReadSiteSample(RE::NiPoint3(art.x + offset.x * c + offset.y * s,
                            art.y - offset.x * s + offset.y * c, at.z), "alchemy_art", std::nullopt, allow_static_support, true);
                    }
                    Mapper::ConfirmSiteSupports(ps.alchemy_art, Config::Get().Mapper());
                }
                if (plane) {
                    ps.on_lined_floor = true;
                    auto bench = piece;
                    Mapper::SeatOnFloor(bench, *plane, 2.0f);
                    const auto art = Mapper::AlchemyArtPose(bench);
                    points.back() = { art.x, art.y };
                }
                for (std::size_t i = 0; i < points.size(); ++i) {
                    const char* purpose = piece.follows_fire ? (i ? "pot_approach" : "pot_use") : (i ? "footprint_edge" : "support");
                    const auto& point = points[i];
                    const auto support = plane ? std::optional{ plane->At(point.x, point.y) + 2.0f }
                        : piece.follows_fire && i > 0 ? std::nullopt : parent_support;
                    ps.samples[i] = ReadSiteSample(RE::NiPoint3(point.x, point.y, at.z), purpose, support, allow_static_support);
                    if (plane && ps.samples[i].has_ground) {
                        // Indoor use and art sit on the same seat. The probe
                        // above it already checked for an intruding solid;
                        // the tent survey separately validates the terrain.
                        ps.samples[i].ground_z = *support;
                    }
                }
                Mapper::ConfirmSiteSupports(ps.samples, Config::Get().Mapper());
                if (piece.role == Mapper::LaidRole::Campfire && ps.samples[0].has_ground) {
                    fire_support = ps.samples[0].ground_z;
                }
                if (piece.has_door) {
                    // D305: the ground under the door, against the center.
                    ps.has_door = true;
                    ps.door = ReadSiteSample(RE::NiPoint3(piece.door_x, piece.door_y, at.z), "door", std::nullopt, allow_static_support);
                }
                survey.pieces.push_back(ps);
            }
            return survey;
        }

        void LogSiteContact(const char* source, const Mapper::SiteVerdict& verdict)
        {
            if (const auto& s = verdict.sample) {
                auto* tes = RE::TES::GetSingleton();
                const auto material = tes && s->has_ground
                    ? static_cast<std::uint32_t>(tes->GetLandMaterialType(RE::NiPoint3(s->x, s->y, s->land_z))) : 0;
                spdlog::info("CAMP site contact source={} reason={} piece={} sample={} xy=({:.1f},{:.1f}) land={:.1f} support={:.1f}"
                             " solid={:.1f} layer={} land_material={} ref={:08X} base={:08X} water_m={:.2f} normal_z={:.3f} skipped={} normal_xy=({:.3f},{:.3f}) fixed={:d}",
                    source, Mapper::ToString(verdict.refusal), verdict.piece, s->purpose, s->x, s->y,
                    s->land_z, s->ground_z, s->solid_z, s->layer, material, s->ref, s->base, s->water_depth_m,
                    s->normal_z, s->ignored_hits, s->normal_x, s->normal_y, s->fixed_support);
            }
        }

        // Surveys and judges; logs one line per change of verdict.
        void Judge(RE::PlayerCharacter* player, const std::vector<Mapper::LaidPiece>& laid)
        {
            auto& b = BP();
            b.survey = Survey(player, laid, b.anchor, FloorFor(b.plan));
            const Mapper::SiteVerdict verdict = Mapper::ValidateSite(b.survey, Config::Get().Mapper());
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
                LogSiteContact("preview", verdict);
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
            const auto laid = Mapper::LayoutBlueprint(CurrentAnchor(player), b.plan, Config::Get().Mapper());
            for (const auto& piece : laid) {
                Ghost ghost;
                if (RE::TESBoundObject* base = GhostBase(b.plan, piece)) {
                    if (const RE::NiPointer<RE::TESObjectREFR> ref = player->PlaceObjectAtMe(base, false)) {
                        if (piece.scale != 1.0f) {
                            ref->SetScale(piece.scale); // D244: the ghost is the size of the tent
                        }
                        ref->SetCollision(false);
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
                const auto& piece = laid[i];
                const auto* base = ref->GetBaseObject();
                const auto shown = piece.role == Mapper::LaidRole::Station
                    && (base == F().grounded_lined_alchemy_ghost || base == F().resized_waxed_alchemy_ghost)
                    ? Mapper::AlchemyArtPose(piece) : piece;
                RE::NiPoint3 position(shown.x + shown.ref_dx, shown.y + shown.ref_dy, player_z); // D349
                float land = 0.0f;
                if (shown.support_z) {
                    position.z = *shown.support_z;
                } else if (tes && tes->GetLandHeight(position, land) && std::isfinite(land)) {
                    position.z = land;
                }
                if (shown.role == Mapper::LaidRole::Bed && !shown.floor) {
                    position.z += Mapper::BedSpotLiftUnits(b.plan.tent->entry->grade, b.plan.tent_model);
                }
                ref->SetPosition(position);
                ref->SetAngle(RE::NiPoint3(shown.tilt.x, shown.tilt.y, shown.angle_z));
                ref->Update3DPosition(true);
            }
        }

        // D229: every collision body of the ghost's 3D on the layer that
        // collides with nothing - not the player, not a follower, not the
        // site's rays. The reference flag (SetCollision) only marks the
        // reference and leaves a 3D already loaded colliding (measured in
        // the library's source, MEDIDO-conserto-rodada-6); the layer acts on
        // the loaded bodies.
        struct GhostCollision
        {
            int bodies = 0;
            int before = -1;
            int after = -1;
        };

        GhostCollision NoCollision(RE::NiAVObject* root)
        {
            GhostCollision out;
            RE::BSVisit::TraverseScenegraphObjects(root, [&out](RE::NiAVObject* object) {
                if (object && object->collisionObject) {
                    const int before = static_cast<int>(object->GetCollisionLayer());
                    object->SetCollisionLayer(RE::COL_LAYER::kNonCollidable);
                    if (out.bodies == 0) {
                        out.before = before;
                        out.after = static_cast<int>(object->GetCollisionLayer());
                    }
                    ++out.bodies;
                }
                return RE::BSVisit::BSVisitControl::kContinue;
            });
            return out;
        }

        // Collision off and the color on, once the 3D is there; the color
        // again whenever the verdict flips.
        void StyleGhosts(int color)
        {
            const auto& forms = F();
            int index = -1;
            for (auto& ghost : BP().ghosts) {
                ++index;
                const auto ref = ghost.handle.get();
                if (!ref || !ref->Is3DLoaded()) {
                    continue;
                }
                if (RE::NiAVObject* root = ref->Get3D(); root && ghost.collision_root != root) {
                    ref->SetCollision(false);
                    const GhostCollision gc = NoCollision(root);
                    ghost.collision_root = root;
                    const RE::TESBoundObject* base = ref->GetBaseObject();
                    spdlog::info("BLUEPRINT ghost collision piece={} ref={:08X} base={:08X} bodies={} layer_before={} layer_after={} flag_off={:d}",
                        index, ref->GetFormID(), base ? base->GetFormID() : 0, gc.bodies, gc.before, gc.after, !ref->HasCollision());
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
            b.suspended = false;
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

        // D207: the ghost goes (no save carries it) and the mode stays; the
        // next frame the game runs, UpdateBlueprint lays it again where the
        // player stands, with the same plan, turn and kit.
        void Suspend(const std::string& reason)
        {
            auto& b = BP();
            if (!b.active || b.confirming) {
                if (b.active) {
                    EndMode(reason);
                }
                return;
            }
            const std::size_t count = b.ghosts.size();
            DeleteGhosts();
            b.cell = nullptr; // UpdateBlueprint spawns again on a cell that differs
            b.turn_left = false;
            b.turn_right = false;
            if (!b.suspended) {
                b.suspended = true;
                spdlog::info("BLUEPRINT suspend reason={} source={} ghosts={} - the mode stays, the ghost comes back when the game runs", reason,
                    b.source, count);
            }
        }

        void Enter(RE::PlayerCharacter* player, const char* source, std::optional<Mapper::SiteAnchor> fixed,
            std::uint32_t chosen_kit = 0, Mapper::MountOption option = Mapper::MountOption::Full)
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
            const Gathered g = Gather(player, chosen_kit, option);
            if (g.plan.refusal != Mapper::MountRefusal::None) {
                LogAndNotifyRefusal(g, "BLUEPRINT", source);
                return;
            }
            if (!AllowPhysicalPitch(g.plan, source)) {
                return;
            }
            if (!g.plan.tent && !g.plan.campfire && g.plan.pot_fire && g.plan.stations.size() == 1) {
                // D241: the pot alone goes on the fire nearby - there is no spot to choose.
                spdlog::info("BLUEPRINT skipped source={} reason=pot_on_fire", source);
                const RE::NiPoint3 at = player->GetPosition();
                const Mapper::SiteAnchor anchor{ at.x, at.y, player->GetAngleZ() };
                const auto laid = Mapper::LayoutBlueprint(anchor, g.plan, Config::Get().Mapper());
                const auto verdict = Mapper::ValidateSite(Survey(player, laid, anchor), Config::Get().Mapper());
                if (!verdict.Valid()) {
                    Notify(RefusalText(verdict.refusal));
                    return;
                }
                Execute(player, g, anchor, source, laid);
                return;
            }
            auto& b = BP();
            b = BlueprintState{};
            b.active = true;
            b.source = source;
            b.chosen_kit = chosen_kit;
            b.option = option;
            b.plan = g.plan;
            b.fixed = fixed.has_value();
            if (fixed) {
                b.fixed_anchor = *fixed;
            }
            b.world = player->GetWorldspace();
            b.cell = player->GetParentCell();
            b.anchor = CurrentAnchor(player);
            SpawnGhosts(player);
            spdlog::info("BLUEPRINT enter source={} tent={} campfire={:d} stations={} ghosts={} fixed={:d} kit={} option={} kit_used={:d} anchor=({:.1f},{:.1f}) heading={:.3f}",
                source, b.plan.tent && b.plan.tent->entry ? b.plan.tent->entry->editor_id : "-", b.plan.campfire,
                b.plan.stations.size(), b.ghosts.size(), b.fixed, KitName(chosen_kit), Mapper::ToString(option), b.plan.chosen_used, b.anchor.x,
                b.anchor.y, b.anchor.heading);
            if (!b.fixed) {
                Notify("Choose where to make camp.");
            }
        }

        // Builds the camp at the blueprint's anchor, from the inventory as it
        // is now. The ghost goes first; the site is checked again with the
        // fresh plan, since a kit dropped meanwhile changes the layout.
        void Install(RE::PlayerCharacter* player, const char* source, bool tent_only = false)
        {
            auto& b = BP();
            const Mapper::SiteAnchor anchor = b.anchor;
            const std::uint32_t chosen_kit = tent_only && b.plan.tent ? b.plan.tent->entry->kit_local : b.chosen_kit;
            const Mapper::MountOption option = tent_only ? Mapper::MountOption::TentOnly : b.option;
            EndMode("install");
            const Gathered g = Gather(player, chosen_kit, option);
            if (g.plan.refusal != Mapper::MountRefusal::None) {
                LogAndNotifyRefusal(g, "BLUEPRINT install", source);
                return;
            }
            auto laid = Mapper::LayoutBlueprint(anchor, g.plan, Config::Get().Mapper());
            const auto site = Survey(player, laid, anchor, FloorFor(g.plan));
            const auto verdict = Mapper::ValidateSite(site, Config::Get().Mapper());
            if (!verdict.Valid()) {
                spdlog::info("BLUEPRINT install refused source={} reason={} piece={} measured={:.2f}", source,
                    Mapper::ToString(verdict.refusal), verdict.piece, verdict.measured);
                LogSiteContact(source, verdict);
                Notify(RefusalText(verdict.refusal));
                return;
            }
            Mapper::AssignSupports(laid, site, g.plan, Config::Get().Mapper());
            if (site.grounded_lined) {
                const auto entrance = Mapper::GroundedLinedEntrance(site, Config::Get().Mapper());
                const auto& tent = laid.front();
                spdlog::info("BLUEPRINT install grounded option={} samples={} heading={:.3f}"
                             " pivot=({:.1f},{:.1f},{:.1f}) pitch={:.3f} roll={:.3f} step_m={:.3f}",
                    Mapper::ToString(option), site.lined_floor.size(), anchor.heading,
                    tent.x + tent.ref_dx, tent.y + tent.ref_dy, tent.support_z.value_or(0.0f),
                    tent.tilt.x, tent.tilt.y, entrance.measured);
            }
            for (std::size_t i = 0; i < laid.size(); ++i) {
                const auto& piece = laid[i];
                if (piece.role == Mapper::LaidRole::Tent || piece.role == Mapper::LaidRole::Campfire || piece.role == Mapper::LaidRole::Station) {
                    const auto& pad = site.pieces[i].samples[0];
                    spdlog::info("CAMP support pose piece={} role={} xy=({:.1f},{:.1f}) land={:.1f} measured={:.1f} assigned={:.1f} door={:.1f}"
                                 " ref={:08X} base={:08X} layer={} normal_z={:.3f} skipped={}",
                        i, Mapper::ToString(piece.role), piece.x, piece.y, pad.land_z, pad.ground_z,
                        piece.support_z.value_or(pad.ground_z), site.pieces[i].door.ground_z,
                        pad.ref, pad.base, pad.layer, pad.normal_z, pad.ignored_hits);
                }
            }
            Execute(player, g, anchor, source, laid);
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
            spdlog::info("BLUEPRINT box answer button={} ({}) tent_only={:d}", button, button == 0 ? "install" : "give_up",
                b.confirm_tent_only);
            if (button == 0) {
                Install(player, "key", b.confirm_tent_only);
            } else if (!b.confirm_tent_only) {
                EndMode("give_up");
            }
        }

        // A box with buttons (D178). Goes through the engine's MessageBoxData
        // factory and MessageBoxMenu::QueueMessage, whose ids resolve on 1.5.97,
        // 1.6.1170 and 1.7.104. The BSString overload of MessageBoxMenu::Create
        // resolves AE id 52270, which the 1.6.1130+ address library does not
        // carry: the game stopped on the first call (D178). The engine owns
        // the queued data and frees it when the box is answered.
        bool QueueBox(const char* a_text, std::span<const char* const> a_buttons,
            const RE::BSTSmartPointer<RE::IMessageBoxCallback>& a_callback)
        {
            auto* factory = RE::MessageDataFactoryManager::GetSingleton();
            auto* strings = RE::InterfaceStrings::GetSingleton();
            if (!factory || !strings) {
                return false;
            }
            const auto* creator = factory->GetCreator<RE::MessageBoxData>(strings->messageBoxData);
            if (!creator) {
                return false;
            }
            RE::MessageBoxData* data = creator->Create();
            if (!data) {
                return false;
            }
            data->bodyText = a_text;
            for (const char* label : a_buttons) {
                data->buttonText.push_back(RE::BSString(label));
            }
            data->callback = a_callback;
            data->buttonPressOffset = 0;
            data->warningType = 25;
            data->menuDepth = 4;
            RE::MessageBoxMenu::QueueMessage(data);
            return true;
        }

        bool QueueBox(const char* a_text, std::initializer_list<const char*> a_buttons,
            const RE::BSTSmartPointer<RE::IMessageBoxCallback>& a_callback)
        {
            return QueueBox(a_text, std::span<const char* const>(a_buttons.begin(), a_buttons.size()), a_callback);
        }

        // D248: a camp menu's buttons, in the order the pure side maps them back.
        bool QueueCampMenu(const char* a_text, Mapper::CampMenu a_menu,
            const RE::BSTSmartPointer<RE::IMessageBoxCallback>& a_callback)
        {
            std::vector<const char*> labels;
            for (const Mapper::TentChoice choice : Mapper::CampMenuChoices(a_menu)) {
                labels.push_back(Mapper::ChoiceLabel(choice));
            }
            return QueueBox(a_text, std::span<const char* const>(labels.data(), labels.size()), a_callback);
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
            auto laid = Mapper::LayoutBlueprint(b.anchor, b.plan, Config::Get().Mapper());
            Judge(player, laid);
            b.since_survey = 0.0f;
            Mapper::AssignSupports(laid, b.survey, b.plan, Config::Get().Mapper());
            MoveGhosts(player, laid);
            StyleGhosts(b.verdict.Valid() ? 0 : 1);
            if (b.survey.grounded_lined) {
                const auto entrance = Mapper::GroundedLinedEntrance(b.survey, Config::Get().Mapper());
                const auto& tent = laid.front();
                spdlog::info("BLUEPRINT confirm grounded anchor=({:.1f},{:.1f}) heading={:.3f}"
                             " entry={} pivot_z={} pitch={:.3f} roll={:.3f} step_m={:.3f}",
                    b.anchor.x, b.anchor.y, b.anchor.heading, Mapper::ToString(entrance.refusal),
                    tent.support_z ? std::format("{:.1f}", *tent.support_z) : "-", tent.tilt.x, tent.tilt.y, entrance.measured);
            }
            if (!b.verdict.Valid()) {
                spdlog::info("BLUEPRINT confirm refused source={} reason={} piece={} measured={:.2f}", source,
                    Mapper::ToString(b.verdict.refusal), b.verdict.piece, b.verdict.measured);
                LogSiteContact(source, b.verdict);
                if (ask && b.plan.tent && b.option == Mapper::MountOption::Full
                    && Mapper::CanPitchTentAlone(b.survey, b.verdict, Config::Get().Mapper())) {
                    const std::string question = std::string(RefusalText(b.verdict.refusal))
                        + " The tent fits here. Pitch just the tent and keep the other supplies?";
                    const RE::BSTSmartPointer<RE::IMessageBoxCallback> cb{ new BoxCallback() };
                    b.confirm_tent_only = true;
                    b.confirming = QueueBox(question.c_str(), { "Pitch tent only", "Keep looking" }, cb);
                    if (b.confirming) {
                        spdlog::info("BLUEPRINT confirm offered option=tent_only blocked_piece={} source={}", b.verdict.piece, source);
                        return;
                    }
                }
                Notify(RefusalText(b.verdict.refusal));
                return;
            }
            if (!ask) {
                spdlog::info("BLUEPRINT confirm source={} box=skipped", source);
                Install(player, source);
                return;
            }
            const RE::BSTSmartPointer<RE::IMessageBoxCallback> callback{ new BoxCallback() };
            b.confirming = true;
            b.confirm_tent_only = false;
            const auto prompt = Mapper::MountPromptFor(b.plan); // D303
            if (!QueueBox(prompt.question, { prompt.button, "Give up" }, callback)) {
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

        void MountAt(RE::PlayerCharacter* player, const char* source, std::uint32_t chosen_kit,
            Mapper::MountOption option = Mapper::MountOption::Full);

        // A kit used (D172): from the inventory (the equip event), or the
        // harness. Paused by a menu, it waits for the game to run.
        void UseKit(RE::PlayerCharacter* player, std::uint32_t kit_local, const char* source,
            Mapper::MountOption option = Mapper::MountOption::Full)
        {
            auto* ui = RE::UI::GetSingleton();
            const bool paused = ui && ui->GameIsPaused();
            const auto action = Mapper::DecideKitUse(kit_local, paused, Config::Get().Mapper().blueprint_ligado);
            spdlog::info("CAMP kit used source={} kit={} option={} paused={:d} action={}", source, KitName(kit_local),
                Mapper::ToString(option), paused, Mapper::ToString(action));
            switch (action) {
            case Mapper::KitUseAction::Wait:
                KU().pending = kit_local;
                KU().option = option;
                KU().source = source;
                // D187: the inventory closes, so the blueprint comes at once -
                // the game runs again and the waiting kit resumes.
                if (auto* queue = RE::UIMessageQueue::GetSingleton(); queue && ui) {
                    for (const std::string_view name : { RE::InventoryMenu::MENU_NAME, RE::FavoritesMenu::MENU_NAME, RE::TweenMenu::MENU_NAME }) {
                        if (ui->IsMenuOpen(name)) {
                            queue->AddMessage(RE::BSFixedString(name.data()), RE::UI_MESSAGE_TYPE::kHide, nullptr);
                            spdlog::info("CAMP kit closes menu={}", name);
                        }
                    }
                }
                break;
            case Mapper::KitUseAction::Blueprint:
                Enter(player, "kit", std::nullopt, kit_local, option);
                break;
            case Mapper::KitUseAction::MountNow:
                MountAt(player, "kit", kit_local, option);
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
            if (!Intro::KitLessonEnabled()) {
                return; // Fase 18 (D322): the lesson obeys [Inicio] bAvisos and bAvisoKit
            }
            const auto& mp = Config::Get().Mapper();
            const int firewood = Mapper::CampfireFirewood(mp);
            // Fase 12 A: the fire of its own, in the same lesson.
            const std::string text = std::format(
                "Camping\n\n"
                "To make camp, use a camping kit from your inventory, or the Pitch Camp power. "
                "Choose the spot and confirm.\n\n"
                "Making camp builds and lights a campfire for {} pieces of firewood, carried by you or "
                "your followers. A campfire kit builds one alone for {}; activate it to light it for {} more. "
                "A lit campfire burns {:.0f} hours, and an unlit one is gone after {:.0f} days.\n\n"
                "The cooking pot goes over a campfire. Field stations go up beside a pitched tent.\n\n"
                "To pack up, activate your tent and choose Pack up, or use the Pack Up Camp power. "
                "Permanent kits come back to you; single-use kits are spent. The campfire stays.",
                firewood, Mapper::CampfireBuildFirewood(mp), Mapper::CampfireLightFirewood(mp), mp.fogueira_queima_horas,
                mp.fogueira_some_dias);
            const RE::BSTSmartPointer<RE::IMessageBoxCallback> callback{ new LessonCallback() };
            if (!QueueBox(text.c_str(), { "OK" }, callback)) {
                spdlog::warn("CAMP lesson box failed source={}", source);
                return;
            }
            forms.camp_taught->value = 1.0f;
            spdlog::info("CAMP lesson shown source={} (once per save)", source);
        }

        // D246: packing up a single-use tent destroys it - the box asks first.
        class StrikeConfirmCallback final : public RE::IMessageBoxCallback
        {
        public:
            StrikeConfirmCallback(std::string a_source, RE::ObjectRefHandle a_camp) :
                source_(std::move(a_source)), camp_(a_camp) {}

            void Run(std::uint8_t a_button) override
            {
                const int button = a_button;
                const std::string source = source_;
                if (const auto* tasks = SKSE::GetTaskInterface()) {
                    tasks->AddTask([button, source, camp = camp_]() {
                        spdlog::info("CAMP strike confirm source={} answer={}", source, button == 0 ? "pack_up" : "cancel");
                        if (button == 0) {
                            if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                                const auto target = camp.get();
                                if (!camp || target) {
                                    Strike(player, source.c_str(), target.get());
                                }
                            }
                        }
                    });
                }
            }

        private:
            std::string source_;
            RE::ObjectRefHandle camp_;
        };

        void RequestStrike(RE::PlayerCharacter* player, const char* source, RE::TESObjectREFR* camp = nullptr)
        {
            if (!player || !F().ready) {
                Strike(player, source, camp);
                return;
            }
            const auto* base = camp ? camp->GetBaseObject() : nullptr;
            const auto it = base ? F().placed_local_by_id.find(base->GetFormID()) : F().placed_local_by_id.end();
            const auto* entry = it == F().placed_local_by_id.end() ? nullptr : Mapper::FindCampPlaced(it->second);
            const auto& mapper = Config::Get().Mapper();
            const bool spends = camp ? entry && !entry->permanent
                : Mapper::StrikeSpendsTent(Mapper::PlanStrike(ScanPlaced(player, mapper).pieces, mapper));
            if (!spends) {
                Strike(player, source, camp);
                return;
            }
            const RE::BSTSmartPointer<RE::IMessageBoxCallback> callback{ new StrikeConfirmCallback(source,
                camp ? camp->CreateRefHandle() : RE::ObjectRefHandle{}) };
            if (!QueueBox("This tent is single use: packing it up destroys it, and nothing comes back.",
                    { "Pack up", "Cancel" }, callback)) {
                spdlog::warn("CAMP strike confirm failed source={}", source);
                return;
            }
            spdlog::info("CAMP strike confirm asked source={} reason=single_use_tent", source);
        }

        // Fase 12 C (D248): set by Sleep just before it activates the
        // player's bedroll, so the hook below lets that one activation
        // through to the engine's bed. Main thread only, as the activation.
        RE::FormID g_bed_pass = 0;
        RE::FormID g_logged_native_bed = 0;
        RE::FormID g_bed_menu = 0;
        RE::FormID g_bed_rest_menu = 0;
        RE::FormID g_last_player_furniture = 0;

        struct FurnitureObservation
        {
            RE::FormID reported = 0;
            RE::FormID exact = 0;
            RE::SIT_SLEEP_STATE state = RE::SIT_SLEEP_STATE::kNormal;

            bool Transitioning() const { return state != RE::SIT_SLEEP_STATE::kNormal; }
        };

        FurnitureObservation ObservePlayerFurniture(const RE::PlayerCharacter* player, RE::FormID accepted_sleep = 0)
        {
            FurnitureObservation result;
            if (!player) {
                return result;
            }
            const auto occupied = player->GetOccupiedFurniture().get();
            const auto* state = player->AsActorState();
            result.reported = occupied ? occupied->GetFormID() : 0;
            result.state = state ? state->GetSitSleepState() : RE::SIT_SLEEP_STATE::kNormal;
            const bool entering_sleep = result.state == RE::SIT_SLEEP_STATE::kWantToSleep ||
                result.state == RE::SIT_SLEEP_STATE::kWaitingForSleepAnim;
            result.exact = g_last_player_furniture = Mapper::ObserveCampFurniture(
                g_last_player_furniture, result.reported, result.Transitioning(), entering_sleep ? accepted_sleep : 0);
            return result;
        }

        void OpenCampMenu(Mapper::CampMenu menu, RE::ObjectRefHandle handle);
        bool RemoveConjured(Mapper::ConjuredShelter kind, const char* reason);
        RE::TESObjectREFR* BedCamp(RE::TESObjectREFR* marker);
        void AlignPlayerSleep(const RE::PlayerCharacter& player, RE::TESObjectREFR& bed);
        void StartBedRest(RE::PlayerCharacter& player, RE::TESObjectREFR& bed, Mapper::TentChoice choice,
            RE::TESObjectREFR* expected_owner = nullptr, RE::NiPointer<RE::NiNode> carried_camera = {});

        bool IsOwnPlayerBed(RE::TESObjectREFR* bed)
        {
            return LiveCampRef(bed) && (IsPlayerBedBase(bed->GetBaseObject()) || ConjuredBedRole(bed) == 1);
        }

        bool SleepOnBed(RE::PlayerCharacter& player, RE::TESObjectREFR& bed, const char* source)
        {
            const auto before = ObservePlayerFurniture(&player);
            if (!IsOwnPlayerBed(&bed) || before.exact || before.Transitioning() ||
                BedRest::ReadUse(before.exact, before.Transitioning()).marker) {
                return false;
            }
            AlignPlayerSleep(player, bed);
            g_bed_pass = bed.GetFormID();
            const bool ok = bed.ActivateRef(&player, 0, nullptr, 0, false);
            g_bed_pass = 0;
            const auto use = ObservePlayerFurniture(&player, ok ? bed.GetFormID() : 0);
            spdlog::info("CAMP bed sleep source={} bed={:08X} activated={:d} furniture={:08X} reported={:08X} sit_state={}",
                source, bed.GetFormID(), ok, use.exact, use.reported, static_cast<int>(use.state));
            BedRest::LogFrame("sleep", player, bed);
            return ok;
        }

        // The two camp menus (D174, D248): the tent's (pack up, leave) and the
        // player's bedroll's (sleep, pack up, leave). The handle is the tent
        // or the bedroll the menu came from.
        void OnCampAnswer(Mapper::CampMenu menu, Mapper::TentChoice choice, RE::ObjectRefHandle handle, const char* source)
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            const auto ref = handle.get();
            spdlog::info("CAMP {} answer source={} choice={} ref={:08X}", Mapper::ToString(menu), source, Mapper::ToString(choice),
                ref ? ref->GetFormID() : 0);
            if (!player || !LiveCampRef(ref.get())) {
                return;
            }
            const bool bed_menu = menu != Mapper::CampMenu::Tent;
            switch (choice) {
            case Mapper::TentChoice::Sit:
            case Mapper::TentChoice::LieDown:
                if (menu == Mapper::CampMenu::BedWithRest || menu == Mapper::CampMenu::ConjuredBedWithRest) {
                    StartBedRest(*player, *ref, choice);
                }
                return;
            case Mapper::TentChoice::Sleep:
                if (bed_menu) {
                    BedRest::CancelSleepHandoff();
                    SleepOnBed(*player, *ref, source);
                }
                return;
            case Mapper::TentChoice::GetUp:
                if (menu == Mapper::CampMenu::Sleeping && IsOwnPlayerBed(ref.get())) {
                    const auto use = ObservePlayerFurniture(player);
                    if (use.exact == ref->GetFormID() && use.state == RE::SIT_SLEEP_STATE::kIsSleeping) {
                        BedRest::LogFrame("native_get_up", *player, *ref);
                        player->InitiateGetUpPackage();
                        spdlog::info("CAMP bed get up source={} bed={:08X} state_after={}", source, ref->GetFormID(),
                            static_cast<int>(ObservePlayerFurniture(player).state));
                    }
                }
                return;
            case Mapper::TentChoice::Dismiss:
                if (ConjuredBedRole(ref.get()) == 1 && RemoveConjured(Mapper::ConjuredShelter::Maior, "bed")) {
                    Notify("You dismiss the conjured camp.");
                }
                return;
            case Mapper::TentChoice::Strike: {
                if (!bed_menu || IsPlayerBedBase(ref->GetBaseObject())) {
                    auto* camp = bed_menu ? BedCamp(ref.get()) : nullptr;
                    if (ref->GetBaseObject() == F().bed_marker_player && !camp) {
                        Notify("The camp for this bedroll could not be found.");
                        return;
                    }
                    if (std::string_view(source) == "debug") {
                        Strike(player, "debug", camp); // the harness cannot click the confirmation
                    } else {
                        RequestStrike(player, bed_menu ? "bed" : "tent", camp);
                    }
                }
                return;
            }
            case Mapper::TentChoice::Leave:
            case Mapper::TentChoice::Stay:
                return;
            }
        }

        class CampMenuCallback final : public RE::IMessageBoxCallback
        {
        public:
            CampMenuCallback(Mapper::CampMenu a_menu, RE::ObjectRefHandle a_ref) :
                menu_(a_menu), ref_(a_ref) {}

            void Run(std::uint8_t a_button) override
            {
                const int button = a_button;
                const Mapper::CampMenu menu = menu_;
                const RE::ObjectRefHandle ref = ref_;
                if (const auto* tasks = SKSE::GetTaskInterface()) {
                    tasks->AddTask([button, menu, ref]() {
                        g_bed_menu = 0;
                        OnCampAnswer(menu, Mapper::CampMenuChoiceFromButton(menu, button), ref, "box");
                    });
                }
            }

        private:
            Mapper::CampMenu menu_;
            RE::ObjectRefHandle ref_;
        };

        void OpenCampMenu(Mapper::CampMenu menu, RE::ObjectRefHandle handle)
        {
            const auto ref = handle.get();
            if (!ref || ref->IsDisabled() || ref->IsMarkedForDeletion() || (menu == Mapper::CampMenu::Bed && g_bed_menu)) {
                return;
            }
            const bool bed_menu = menu == Mapper::CampMenu::Bed;
            const bool conjured = bed_menu && ConjuredBedRole(ref.get()) == 1;
            const char* text = bed_menu ? "Your bedroll." : "Your tent.";
            if (bed_menu) {
                if (!IsOwnPlayerBed(ref.get())) {
                    return;
                }
                const auto use = ObservePlayerFurniture(RE::PlayerCharacter::GetSingleton());
                const auto chosen = Mapper::PlayerBedMenu(conjured, BedRest::Available(), ref->GetFormID(), use.exact,
                    use.state == RE::SIT_SLEEP_STATE::kIsSleeping, use.Transitioning());
                if (!chosen || BedRest::ReadUse(use.exact, use.Transitioning()).marker) {
                    return;
                }
                menu = *chosen;
                if (menu == Mapper::CampMenu::Sleeping) {
                    text = "You're lying on your bedroll.";
                    if (const auto* player = RE::PlayerCharacter::GetSingleton()) {
                        BedRest::LogFrame("native_menu", *player, *ref,
                            Config::Get().Debug().dump_tick ? NativeBedArt(*ref) : nullptr);
                    }
                } else if (conjured) {
                    text = "Your conjured bedroll.";
                }
            }
            const RE::BSTSmartPointer<RE::IMessageBoxCallback> callback{ new CampMenuCallback(menu, handle) };
            if (!QueueCampMenu(text, menu, callback)) {
                spdlog::warn("CAMP {} menu failed ref={:08X}", Mapper::ToString(menu), ref->GetFormID());
                return;
            }
            if (bed_menu) {
                g_bed_menu = ref->GetFormID();
            }
            spdlog::info("CAMP {} menu ref={:08X} choices={}", Mapper::ToString(menu), ref->GetFormID(),
                Mapper::CampMenuChoices(menu).size());
        }

        // D248: the player's bedroll opens its menu instead of the bed. The
        // activation event cannot stop the engine's bed (D174 made the tent an
        // ACTI for that), so the furniture's own Activate is hooked:
        // TESForm::Activate, vtable slot 0x37, overridden by TESFurniture
        // (RE/T/TESForm.h:180, RE/T/TESFurniture.h:125).
        struct BedActivateHook
        {
            static bool thunk(RE::TESFurniture* a_this, RE::TESObjectREFR* a_target, RE::TESObjectREFR* a_activator,
                std::uint8_t a_arg3, RE::TESBoundObject* a_object, std::int32_t a_count)
            {
                // D350: the invisible beds under the Codex bedrolls are the same beds.
                const int conjured_role = ConjuredBedRole(a_target);
                const bool player_bed = IsPlayerBedBase(a_this) || conjured_role == 1;
                const bool companion_bed = IsCompanionBedBase(a_this) || conjured_role == 2;
                if (a_target && (player_bed || companion_bed)) {
                    const bool by_player = a_activator && a_activator == RE::PlayerCharacter::GetSingleton();
                    bool pass = false;
                    if (by_player && player_bed) {
                        pass = g_bed_pass == a_target->GetFormID();
                        g_bed_pass = 0;
                    }
                    const auto piece = player_bed ? Mapper::ActivatedPiece::PlayerBed : Mapper::ActivatedPiece::CompanionBed;
                    switch (Mapper::DecideCampActivation(piece, by_player, pass)) {
                    case Mapper::CampActivation::BedMenu:
                    {
                        const RE::ObjectRefHandle bed = a_target->CreateRefHandle();
                        if (const auto* tasks = SKSE::GetTaskInterface()) {
                            tasks->AddTask([bed]() { OpenCampMenu(Mapper::CampMenu::Bed, bed); });
                        }
                        return true;
                    }
                    case Mapper::CampActivation::RefuseBed:
                        // Fase 12 D (D274): a companion's bedroll; the followers still use it.
                        spdlog::info("CAMP bed refused source=activate reason=companion_bedroll bed={:08X}", a_target->GetFormID());
                        if (const auto* tasks = SKSE::GetTaskInterface()) {
                            tasks->AddTask([]() { Notify("This bedroll is for a companion."); });
                        }
                        return true;
                    default:
                        break;
                    }
                }
                return func(a_this, a_target, a_activator, a_arg3, a_object, a_count);
            }

            static inline REL::Relocation<decltype(thunk)> func;
        };

        void InstallBedHook()
        {
            static bool installed = false;
            if (installed) {
                return;
            }
            REL::Relocation<std::uintptr_t> vtable{ RE::VTABLE_TESFurniture[0] };
            BedActivateHook::func = vtable.write_vfunc(0x37, BedActivateHook::thunk);
            installed = true;
            spdlog::info("Camp: hooked TESFurniture::Activate (vfunc 0x37) for the player's bedroll.");
        }

        // Fase 12 D (D273): our pieces near `fire`, and which of them is the
        // cooking pot set on it.
        Mapper::PotBackPlan PotsOn(RE::TESObjectREFR* fire, std::vector<RE::TESObjectREFR*>& refs)
        {
            std::vector<Mapper::PlacedPiece> pieces;
            auto* tes = RE::TES::GetSingleton();
            const auto& forms = F();
            const auto& mp = Config::Get().Mapper();
            if (tes && fire) {
                const RE::NiPoint3 origin = fire->GetPosition();
                const float reach = ((std::max)(0.0f, mp.fogueira_panela_recolher_metros) + 1.0f) * Mapper::kUnitsPerMeter;
                tes->ForEachReferenceInRange(fire, reach, [&](RE::TESObjectREFR* ref) {
                    const RE::TESBoundObject* base =
                        ref && !ref->IsDisabled() && !ref->IsMarkedForDeletion() ? ref->GetBaseObject() : nullptr;
                    if (base) {
                        if (const auto it = forms.placed_local_by_id.find(base->GetFormID()); it != forms.placed_local_by_id.end()) {
                            pieces.push_back({ it->second, origin.GetDistance(ref->GetPosition()) });
                            refs.push_back(ref);
                        }
                    }
                    return RE::BSContainer::ForEachResult::kContinue;
                });
            }
            return Mapper::PlanPotBack(pieces, mp);
        }

        // The pot back: the permanent one as its kit to the player, the
        // single-use one spent. Returns how many pots went.
        int TakePotBack(RE::TESObjectREFR* fire, const char* reason, const char* source)
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            std::vector<RE::TESObjectREFR*> refs;
            const auto plan = PotsOn(fire, refs);
            // D333: the stand under the pot goes with it.
            int stands = 0;
            const auto drop = [&stands](RE::TESObjectREFR* pot) {
                for (RE::TESObjectREFR* stand : StandsNear(pot, 0.5f)) {
                    DeleteRef(stand);
                    ++stands;
                }
                DeleteRef(pot);
            };
            int returned = 0;
            for (const auto& item : plan.back_to_player) {
                auto* pot = refs[item.index];
                const auto pot_stands = StandsNear(pot, 0.5f);
                if (ReturnPlacedKit(player, pot, *item.entry, source)) {
                    ++returned;
                    for (auto* stand : pot_stands) {
                        DeleteRef(stand);
                        ++stands;
                    }
                }
            }
            for (const auto& item : plan.removed) {
                drop(refs[item.index]);
            }
            if (stands > 0) {
                spdlog::info("CAMP pot back stands={}", stands);
            }
            spdlog::info("CAMP pot back reason={} fire={:08X} back={} removed={} source={}", reason, fire ? fire->GetFormID() : 0,
                returned, plan.removed.size(), source);
            return returned + static_cast<int>(plan.removed.size());
        }

        // The menu of our fire (D239): light / take apart / leave, unlit;
        // put out / take apart / leave, lit.
        void OnFireAnswer(Mapper::CampfireChoice choice, RE::ObjectRefHandle fire_handle, const char* source)
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            const auto fire = fire_handle.get();
            spdlog::info("CAMP campfire answer source={} choice={} ref={:08X}", source, Mapper::ToString(choice),
                fire ? fire->GetFormID() : 0);
            if (!player || !fire || choice == Mapper::CampfireChoice::Leave) {
                return;
            }
            const auto& forms = F();
            const auto& mp = Config::Get().Mapper();
            const float now = HoursPassed();
            const int slot = FireSlotOf(fire.get());
            if (slot < 0) {
                // Not tracked (its slot went): taking it apart still works.
                spdlog::info("CAMP campfire untracked ref={:08X} choice={} source={}", fire->GetFormID(), Mapper::ToString(choice), source);
                if (choice == Mapper::CampfireChoice::TakePot) {
                    Notify(TakePotBack(fire.get(), "take_pot", source) > 0 ? "You take the cooking pot." : "There is no cooking pot on this fire.");
                }
                if (choice == Mapper::CampfireChoice::TakeApart) {
                    TakePotBack(fire.get(), "take_apart", source);
                    spdlog::info("CAMP campfire removed slot=-1 unlit={:08X} lit=00000000 reason=take_apart source={}", fire->GetFormID(), source);
                    DeleteRef(fire.get());
                    Notify("You take the campfire apart.");
                }
                return;
            }
            const bool lit = forms.fire_slots[static_cast<std::size_t>(slot)].lit->value >= 1.0f;
            switch (choice) {
            case Mapper::CampfireChoice::Light:
            {
                if (lit) {
                    return;
                }
                const int need = Mapper::CampfireLightFirewood(mp);
                const auto group = Group(player, mp);
                std::vector<Mapper::FirewoodHolding> held;
                for (int holder = 0; holder < static_cast<int>(group.size()); ++holder) {
                    const auto counts = group[holder]->GetInventoryCounts([&forms](RE::TESBoundObject& object) { return &object == forms.firewood; });
                    for (const auto& [object, count] : counts) {
                        if (count > 0) {
                            held.push_back({ holder, count });
                        }
                    }
                }
                const auto takes = Mapper::TakeFirewood(held, need);
                if (need > 0 && takes.empty()) {
                    spdlog::info("CAMP campfire refused reason=firewood carried={} needed={} slot={} source={}",
                        Mapper::FirewoodCarried(held), need, slot, source);
                    Notify(std::format("Lighting a campfire takes {} pieces of firewood.", need).c_str());
                    return;
                }
                for (const auto& take : takes) {
                    group[take.holder]->RemoveItem(forms.firewood, take.count, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                }
                if (LightFire(slot, now, source)) {
                    Notify("You light the campfire.");
                }
                return;
            }
            case Mapper::CampfireChoice::Douse:
                if (lit) {
                    const bool pot = TakePotBack(fire.get(), "douse", source) > 0;
                    DouseFire(slot, now, "doused", source);
                    Notify(pot ? "You put out the campfire and take the cooking pot." : "You put out the campfire.");
                }
                return;
            case Mapper::CampfireChoice::TakeApart:
            {
                const bool pot = TakePotBack(fire.get(), "take_apart", source) > 0;
                RemoveFire(slot, "removed", "take_apart", source);
                Notify(pot ? "You take the campfire apart and take the cooking pot." : "You take the campfire apart.");
                return;
            }
            case Mapper::CampfireChoice::TakePot:
                Notify(TakePotBack(fire.get(), "take_pot", source) > 0 ? "You take the cooking pot." : "There is no cooking pot on this fire.");
                return;
            case Mapper::CampfireChoice::Leave:
                return;
            }
        }

        class FireBoxCallback final : public RE::IMessageBoxCallback
        {
        public:
            FireBoxCallback(RE::ObjectRefHandle a_fire, bool a_lit, bool a_pot) :
                fire_(a_fire), lit_(a_lit), pot_(a_pot) {}

            void Run(std::uint8_t a_button) override
            {
                const int button = a_button;
                const RE::ObjectRefHandle fire = fire_;
                const bool lit = lit_;
                const bool pot = pot_;
                if (const auto* tasks = SKSE::GetTaskInterface()) {
                    tasks->AddTask([button, fire, lit, pot]() {
                        OnFireAnswer(Mapper::CampfireChoiceFromButton(lit, button, pot), fire, "box");
                    });
                }
            }

        private:
            RE::ObjectRefHandle fire_;
            bool lit_ = false;
            bool pot_ = false;
        };

        void OpenFireMenu(RE::ObjectRefHandle fire_handle)
        {
            const auto fire = fire_handle.get();
            if (!fire) {
                return;
            }
            const auto& forms = F();
            const auto& mp = Config::Get().Mapper();
            const bool lit = fire->GetBaseObject() == forms.fire_lit;
            std::string text = lit ? "Your campfire burns." : "Your campfire is out.";
            if (const int slot = FireSlotOf(fire.get()); slot >= 0 && lit) {
                const float left = Mapper::CampfireHoursLeft({ true, forms.fire_slots[static_cast<std::size_t>(slot)].since->value },
                    HoursPassed(), mp);
                if (left >= 0.0f) {
                    text += std::format(" About {} more hours.", static_cast<int>(std::ceil(left)));
                }
            }
            const std::string light = std::format("Light ({} firewood)", Mapper::CampfireLightFirewood(mp));
            std::vector<RE::TESObjectREFR*> pot_refs;
            const bool has_pot = !PotsOn(fire.get(), pot_refs).Empty(); // D273
            const RE::BSTSmartPointer<RE::IMessageBoxCallback> callback{ new FireBoxCallback(fire_handle, lit, has_pot) };
            const char* first = lit ? "Put out" : light.c_str();
            const bool ok = has_pot ? QueueBox(text.c_str(), { first, "Take apart", "Take the pot", "Leave" }, callback)
                                    : QueueBox(text.c_str(), { first, "Take apart", "Leave" }, callback);
            if (!ok) {
                spdlog::warn("CAMP campfire menu failed ref={:08X}", fire->GetFormID());
                return;
            }
            spdlog::info("CAMP campfire menu ref={:08X} lit={:d} pot={:d}", fire->GetFormID(), lit, has_pot);
        }

        // Our nearest fire within the camp radius (the harness).
        RE::TESObjectREFR* NearestFire(RE::PlayerCharacter* player)
        {
            auto* tes = RE::TES::GetSingleton();
            if (!tes || !player) {
                return nullptr;
            }
            RE::TESObjectREFR* best = nullptr;
            float best_distance = 0.0f;
            const RE::NiPoint3 origin = player->GetPosition();
            tes->ForEachReferenceInRange(player, Config::Get().Mapper().acampamento_raio_metros * Mapper::kUnitsPerMeter,
                [&](RE::TESObjectREFR* ref) {
                    if (ref && !ref->IsDisabled() && !ref->IsMarkedForDeletion() && IsOurFire(ref->GetBaseObject())) {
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

        Mapper::GroundPoint CampCenter(RE::TESObjectREFR* tent)
        {
            const auto pos = tent->GetPosition();
            const auto& shelter = F().tent_bases.at(tent->GetBaseObject()->GetFormID());
            return Mapper::TentCenterFromRef(pos.x, pos.y, tent->GetAngleZ(), { shelter.grade, shelter.material, shelter.model, tent->GetScale() > 0.90f }, tent->GetAngleX());
        }

        RE::TESObjectREFR* NearestStrikeTent(RE::PlayerCharacter* player)
        {
            if (!player) {
                return nullptr;
            }
            const auto pos = player->GetPosition();
            const float radius = Config::Get().Mapper().acampamento_raio_metros * Mapper::kUnitsPerMeter;
            float best_distance = radius;
            RE::TESObjectREFR* best = nullptr;
            for (auto* tent : RefsNear(player, radius + 350.0f, F().tent_activators, kBedCellScan)) {
                const auto center = CampCenter(tent);
                const float distance = std::hypot(center.x - pos.x, center.y - pos.y, tent->GetPositionZ() - pos.z);
                if (distance <= best_distance) {
                    best_distance = distance;
                    best = tent;
                }
            }
            return best;
        }

        // Keys of the blueprint. The sink only flags and posts; everything
        // that touches the world runs on the game thread.
        struct BlueprintInputSink final : RE::BSTEventSink<RE::InputEvent*>
        {
            RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event, RE::BSTEventSource<RE::InputEvent*>*) override
            {
                auto& b = BP();
                if (!a_event) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                BedRest::ObserveInput(*a_event);
                if (!b.active || b.confirming) {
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
                    if (code == (mapper.blueprint_tecla_girar_esquerda & Mapper::kShortcutKeyMask)) {
                        if (up) {
                            b.turn_left = false;
                        } else if (down) {
                            b.turn_left = Shortcut::Match(mapper.blueprint_tecla_girar_esquerda, code);
                        }
                    }
                    if (code == (mapper.blueprint_tecla_girar_direita & Mapper::kShortcutKeyMask)) {
                        if (up) {
                            b.turn_right = false;
                        } else if (down) {
                            b.turn_right = Shortcut::Match(mapper.blueprint_tecla_girar_direita, code);
                        }
                    }
                    if (down && Shortcut::Match(mapper.blueprint_tecla_confirmar, code)) {
                        PostTask([]() {
                            if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                                Confirm(player, "key", true);
                            }
                        });
                    }
                    if (down && Shortcut::Match(mapper.blueprint_tecla_cancelar, code)) {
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
                if (menu) {
                    switch (Mapper::ReactToMenu(name, menu->PausesGame(), menu->UsesCursor())) {
                    case Mapper::BlueprintMenuReaction::Suspend:
                        PostTask([name]() { Suspend("menu:" + name); });
                        break;
                    case Mapper::BlueprintMenuReaction::End:
                        PostTask([name]() { EndMode("menu:" + name); });
                        break;
                    case Mapper::BlueprintMenuReaction::Cancel:
                        // D213: Esc cancels - the mode ends and the system
                        // menu closes, as the kit closes the inventory (D187).
                        PostTask([name]() {
                            EndMode("cancel:" + name);
                            auto* queue = RE::UIMessageQueue::GetSingleton();
                            auto* menus = RE::UI::GetSingleton();
                            if (queue && menus && menus->IsMenuOpen(name)) {
                                queue->AddMessage(RE::BSFixedString(name.c_str()), RE::UI_MESSAGE_TYPE::kHide, nullptr);
                                spdlog::info("BLUEPRINT cancel closes menu={}", name);
                            }
                        });
                        break;
                    default:
                        break;
                    }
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

        RE::TESObjectREFR* LoadOwnedRef(const RE::TESGlobal* global, const RE::TESBoundObject* base)
        {
            auto* ref = LoadRef(global);
            if (ref && base && ref->GetBaseObject() == base && !ref->Is(RE::FormType::ActorCharacter)) {
                return ref;
            }
            return nullptr;
        }

        void SetGlobal(RE::TESGlobal* global, float value)
        {
            if (global) {
                global->value = value;
            }
        }

        void ClearLegacySnowProbe(const char* reason)
        {
            auto& f = F();
            auto* ref = LoadRef(f.snow_probe_ref);
            if (ref && ref->GetBaseObject() == f.snow_probe) {
                spdlog::info("MAGIC snow probe cleared reason={} ref={:08X}", reason, ref->GetFormID());
                DeleteRef(ref);
            }
            SetGlobal(f.snow_probe_ref, 0.0f);
        }

        void LogSnowGeometry(RE::TESObjectREFR* ref, const char* label, const RE::NiPoint3& eye)
        {
            auto* root = ref ? ref->Get3D() : nullptr;
            const auto* base = ref ? ref->GetBaseObject() : nullptr;
            spdlog::info("MAGIC snow geometry label={} ref={:08X} base={:08X} loaded={:d}",
                label, ref ? ref->GetFormID() : 0, base ? base->GetFormID() : 0, root != nullptr);
            if (!root) {
                return;
            }
            RE::BSVisit::TraverseScenegraphObjects(root, [label, eye](RE::NiAVObject* object) {
                auto* shape = object ? object->AsGeometry() : nullptr;
                if (shape) {
                    const auto& data = shape->GetGeometryRuntimeData();
                    const auto* shader = data.shaderProperty.get();
                    using Flag = RE::BSShaderProperty::EShaderPropertyFlag;
                    const bool write = shader && shader->flags.any(Flag::kZBufferWrite);
                    const bool blend = data.alphaProperty && data.alphaProperty->GetAlphaBlending();
                    const bool test = data.alphaProperty && data.alphaProperty->GetAlphaTesting();
                    const bool refract = shader && shader->flags.any(Flag::kRefraction, Flag::kTempRefraction);
                    const auto& bound = object->worldBound;
                    const auto& c = bound.center;
                    const bool overhead_bound = c.z + bound.radius > eye.z && std::hypot(c.x - eye.x, c.y - eye.y) < bound.radius;
                    spdlog::info("MAGIC snow shape label={} name='{}' center=({:.1f},{:.1f},{:.1f}) radius={:.1f} "
                                 "zwrite={:d} alpha_blend={:d} alpha_test={:d} refract={:d} alpha={:.3f} culled={:d} overhead_bound={:d}",
                        label, object->name.c_str(), c.x, c.y, c.z, bound.radius,
                        write, blend, test, refract, shader ? shader->alpha : -1.0f, object->GetAppCulled(), overhead_bound);
                }
                return RE::BSVisit::BSVisitControl::kContinue;
            });
        }

        void LogSnowControl(RE::PlayerCharacter* player)
        {
            const auto* sky = RE::Sky::GetSingleton();
            const auto* setting = RE::GetINISetting("bUsePrecipitationOcclusion:Display");
            const auto* weather = sky ? sky->currentWeather : nullptr;
            const auto* effect = weather ? weather->precipitationData : nullptr;
            auto eye = player->GetPosition();
            eye.z += 120.0f; // fixed height for comparable roof samples
            const auto* cell = player->GetParentCell();
            spdlog::info("MAGIC snow control weather={:08X} precip={:08X} cell={:08X} precipitation_occlusion={} ray_from=({:.1f},{:.1f},{:.1f})",
                weather ? weather->GetFormID() : 0, effect ? effect->GetFormID() : 0, cell ? cell->GetFormID() : 0,
                setting ? static_cast<int>(setting->GetBool()) : -1, eye.x, eye.y, eye.z);
            RE::NiPointer<RE::TESObjectREFR> roof;
            if (auto* world = cell ? cell->GetbhkWorld() : nullptr) {
                constexpr float reach = 9.0f * Mapper::kUnitsPerMeter;
                const float scale = RE::bhkWorld::GetWorldScale();
                RE::bhkPickData pick;
                pick.rayInput.from = RE::hkVector4(eye * scale);
                pick.rayInput.to = RE::hkVector4(RE::NiPoint3(eye.x, eye.y, eye.z + reach) * scale);
                pick.rayInput.filterInfo.SetCollisionLayer(RE::COL_LAYER::kLOS);
                {
                    RE::BSReadLockGuard lock(world->worldLock);
                    world->PickObject(pick);
                    if (const auto* hit = pick.rayOutput.rootCollidable) {
                        roof.reset(RE::TESHavokUtilities::FindCollidableRef(*hit));
                        spdlog::info("MAGIC snow roof ray hit=1 layer={} z={:.1f} ref={:08X}",
                            static_cast<int>(hit->GetCollisionLayer()), eye.z + reach * pick.rayOutput.hitFraction,
                            roof ? roof->GetFormID() : 0);
                    } else {
                        spdlog::info("MAGIC snow roof ray hit=0");
                    }
                }
            }
            if (roof) {
                LogSnowGeometry(roof.get(), "roof_ray", eye);
            }
            const auto& greater = ConjuredOf(Mapper::ConjuredShelter::Maior);
            LogSnowGeometry(LoadOwnedRef(greater.tent_ref, greater.tent), "spectral_shell", eye);
            LogSnowGeometry(NearestTent(player), "physical_tent", eye);
            if (const auto* crosshair = RE::CrosshairPickData::GetSingleton()) {
                const auto target = crosshair->GetActiveTarget().get();
                if (target && target.get() != roof.get()) {
                    LogSnowGeometry(target.get(), "crosshair_control", eye);
                }
            }
        }

        float HoursPassed()
        {
            const RE::Calendar* calendar = RE::Calendar::GetSingleton();
            return calendar ? calendar->GetHoursPassed() : std::numeric_limits<float>::quiet_NaN();
        }

        bool MatchesSpectralBedRest(const Forms::Conjured& camp, RE::FormID marker);

        // Resolve the exact owned references before changing any GLOB or ref.
        bool RemoveConjured(Mapper::ConjuredShelter kind, const char* reason)
        {
            auto& c = ConjuredOf(kind);
            if (!c.ready) {
                return false;
            }
            const bool greater = kind == Mapper::ConjuredShelter::Maior;
            const auto& f = F();
            const std::array expected{ f.barrier[greater ? 1 : 0], f.conjured_art_bed, f.conjured_art_bed,
                f.conjured_art_bed, f.conjured_art_bed, c.bed, c.bed, c.bed, f.conjured_art_table, f.conjured_station };
            std::array<std::pair<RE::TESGlobal*, RE::NiPointer<RE::TESObjectREFR>>, 3 + expected.size()> plan{};
            std::size_t count = 0;
            const auto collect = [&](RE::TESGlobal* global, const RE::TESBoundObject* base) {
                plan[count++] = { global, RE::NiPointer<RE::TESObjectREFR>{ LoadOwnedRef(global, base) } };
            };
            collect(c.tent_ref, c.tent);
            collect(c.bed_ref, c.bed);
            collect(c.fire_ref, f.campfire);
            for (std::size_t i = 0; i < c.pieces.size() && i < expected.size(); ++i) {
                collect(c.pieces[i], expected[i]);
            }

            const auto use = ObservePlayerFurniture(RE::PlayerCharacter::GetSingleton());
            std::array<std::uint32_t, plan.size()> live{};
            for (std::size_t i = 0; i < count; ++i) {
                if (LiveCampRef(plan[i].second.get())) {
                    live[i] = plan[i].second->GetFormID();
                }
            }
            const auto pose = BedRest::ReadUse(use.exact, use.Transitioning());
            const auto pose_tent = pose.tent ? pose.tent :
                greater && MatchesSpectralBedRest(c, pose.marker) ? live[0] : 0;
            const std::array tent_ids{ live[0] };
            if (Mapper::CampRemovalTouchesUse(use.exact, pose_tent, live, tent_ids)) {
                const std::string_view why(reason);
                if (why == "expired") {
                    if (Mapper::NoteDeferredCampExpiry(c.expiry_deferred)) {
                        spdlog::info("MAGIC shelter expiry deferred kind={} furniture={:08X} reported={:08X} sit_state={} pose={:08X}",
                            Mapper::ToString(kind), use.exact, use.reported, static_cast<int>(use.state), pose.marker);
                    }
                } else if (why == "rollback_incomplete") {
                    if (!c.rollback_pending) {
                        spdlog::warn("MAGIC shelter rollback deferred kind={} furniture={:08X}",
                            Mapper::ToString(kind), use.exact);
                    }
                    c.rollback_pending = true;
                } else if (why != "legacy_two_active") {
                    spdlog::info("MAGIC shelter removal refused kind={} reason={} furniture={:08X} reported={:08X} sit_state={} pose={:08X}",
                        Mapper::ToString(kind), reason, use.exact, use.reported, static_cast<int>(use.state), pose.marker);
                    Notify("Get up before dismissing this conjured camp.");
                }
                return false;
            }

            const auto tent = plan.front().second;
            if (tent && !Wardrobe::Remove(tent->GetFormID())) {
                if (std::string_view(reason) == "dismissed") {
                    Notify("Collect your clothes before dismissing this camp.");
                }
                return false;
            }
            if (greater) {
                ClearLegacySnowProbe(reason);
            }
            int removed = 0;
            c.barrier_root = nullptr;
            c.bed_load = {};
            c.expiry_deferred = false;
            c.rollback_pending = false;
            for (std::size_t i = 0; i < count; ++i) {
                const auto& [global, ref] = plan[i];
                if (ref) {
                    ref->Disable();
                    ref->SetDelete(true);
                    ++removed;
                } else if (const auto* stale = LoadRef(global)) {
                    spdlog::warn("MAGIC shelter ignored stale ref={:08X} glob={:08X} reason={}",
                        stale->GetFormID(), global->GetFormID(), reason);
                }
                SetGlobal(global, 0.0f);
            }
            SetGlobal(c.placed_at, 0.0f);
            if (std::string_view(reason) != "clear_stale") {
                Magic::ReconcileShelterEffects(reason);
            }
            spdlog::info("MAGIC shelter removed kind={} reason={} refs={} furniture={:08X} reported={:08X} sit_state={}",
                Mapper::ToString(kind), reason, removed, use.exact, use.reported, static_cast<int>(use.state));
            return true;
        }

        // Fase 12 F2 (D355): the barrier walks through - its collision bodies
        // on the layer that collides with nothing (D229), on every 3D it gets.
        void StripBarrierCollision(Mapper::ConjuredShelter kind, RE::TESObjectREFR* ref, const char* source)
        {
            auto& c = ConjuredOf(kind);
            if (!ref) {
                return;
            }
            const auto fit = Mapper::ConjuredBarrierOf(c.entry->grade);
            const float prior_scale = ref->GetScale();
            if (prior_scale > 0.0f && std::abs(prior_scale - fit.scale) > 0.005f) {
                auto at = ref->GetPosition();
                at.z += fit.Relift(prior_scale);
                ref->SetPosition(at);
                ref->SetScale(fit.scale);
                ref->Update3DPosition(true);
                spdlog::info("MAGIC barrier refit kind={} ref={:08X} scale={:.2f}->{:.2f} z={:.1f} source={}",
                    Mapper::ToString(kind), ref->GetFormID(), prior_scale, fit.scale, at.z, source);
            }
            RE::NiAVObject* root = ref->Get3D();
            if (!root || root == c.barrier_root) {
                return;
            }
            ref->SetCollision(false);
            const GhostCollision gc = NoCollision(root);
            c.barrier_root = root;
            spdlog::info("MAGIC barrier collision kind={} ref={:08X} bodies={} layer_before={} layer_after={} source={}",
                Mapper::ToString(kind), ref->GetFormID(), gc.bodies, gc.before, gc.after, source);
        }

        RE::TESObjectREFR* BarrierOf(Mapper::ConjuredShelter kind)
        {
            const auto& c = ConjuredOf(kind);
            return c.ready && !c.pieces.empty()
                ? LoadOwnedRef(c.pieces.front(), F().barrier[kind == Mapper::ConjuredShelter::Maior ? 1 : 0]) : nullptr;
        }

        struct ConjuredBedPair
        {
            RE::TESObjectREFR* art = nullptr;
            RE::TESObjectREFR* marker = nullptr;
        };

        ConjuredBedPair GreaterBedPair(const Forms::Conjured& camp, std::size_t i)
        {
            if (!camp.ready || !LoadOwnedRef(camp.tent_ref, camp.tent) || camp.pieces.size() < 8 || i >= 4) {
                return {};
            }
            return { LoadOwnedRef(camp.pieces[1 + i], F().conjured_art_bed),
                LoadOwnedRef(i == 0 ? camp.bed_ref : camp.pieces[4 + i], camp.bed) };
        }

        struct SpectralSurfaceRead
        {
            float visual;
            float floor = -std::numeric_limits<float>::infinity();
            float terrain = -std::numeric_limits<float>::infinity();
            float ice = -std::numeric_limits<float>::infinity();
            float obstruction = -std::numeric_limits<float>::infinity();
            float art_top = -std::numeric_limits<float>::infinity();
            std::uint32_t shell_key = RE::HK_INVALID_SHAPE_KEY;

            float Bearing() const { return (std::max)({ visual, floor, terrain, ice }); }
        };

        using GreaterBedPairs = std::array<ConjuredBedPair, 4>;

        SpectralSurfaceRead ReadSpectralSurface(RE::bhkWorld& world, RE::TES& tes, const Mapper::FootprintPoint& point,
            float visual, const RE::TESObjectREFR* shell, const RE::TESObjectREFR* barrier,
            const GreaterBedPairs& own_beds, const RE::TESObjectREFR* art)
        {
            SpectralSurfaceRead sample{ visual };
            float land;
            if (tes.GetLandHeight(RE::NiPoint3(point.x, point.y, visual), land) && std::isfinite(land)) {
                sample.terrain = land;
            }
            const float top = visual + 62.0f, bottom = visual - 38.0f;
            const float scale = RE::bhkWorld::GetWorldScale();
            RE::bhkPickData pick;
            RE::hkpAllRayHitCollector hits;
            pick.allRayHitCollector = &hits;
            pick.rayInput.from = RE::hkVector4(point.x * scale, point.y * scale, top * scale, 0.0f);
            pick.rayInput.to = RE::hkVector4(point.x * scale, point.y * scale, bottom * scale, 0.0f);
            pick.rayInput.filterInfo.SetCollisionLayer(RE::COL_LAYER::kLOS);
            constexpr std::uint32_t kFloorShapeKey = 91; // child 91 -> the floor convex in the approved shell
            RE::BSReadLockGuard lock(world.worldLock);
            world.PickObject(pick);
            const auto read = [&](const RE::hkpWorldRayCastOutput& hit) {
                const auto* solid = hit.rootCollidable;
                if (!solid || !(hit.hitFraction >= 0.0f && hit.hitFraction < 1.0f)) {
                    return;
                }
                const auto* ref = RE::TESHavokUtilities::FindCollidableRef(*solid);
                const auto layer = solid->GetCollisionLayer();
                if ((ref && (ref == barrier || ref->Is(RE::FormType::ActorCharacter))) ||
                    layer == RE::COL_LAYER::kNonCollidable || layer == RE::COL_LAYER::kCharController ||
                    layer == RE::COL_LAYER::kBiped || layer == RE::COL_LAYER::kBipedNoCC || layer == RE::COL_LAYER::kTrigger) {
                    return;
                }
                const float z = std::lerp(top, bottom, hit.hitFraction);
                if (ref == art) {
                    sample.art_top = (std::max)(sample.art_top, z);
                    return;
                }
                if (ref && std::ranges::any_of(own_beds, [ref](const auto& pair) {
                        return ref == pair.art || ref == pair.marker;
                    })) {
                    return;
                }
                float normal[4];
                _mm_storeu_ps(normal, hit.normal.quad);
                const bool walkable = normal[2] >= 0.94f;
                if (ref == shell) {
                    const auto key = hit.shapeKeys[0];
                    if (walkable && (key == kFloorShapeKey ||
                        (key == RE::HK_INVALID_SHAPE_KEY && std::abs(z - visual) < 3.0f))) {
                        sample.floor = (std::max)(sample.floor, z);
                        sample.shell_key = key;
                    } else {
                        sample.obstruction = (std::max)(sample.obstruction, z);
                    }
                    return;
                }
                if (!ref && (layer == RE::COL_LAYER::kGround || layer == RE::COL_LAYER::kTerrain) && walkable) {
                    sample.terrain = (std::max)(sample.terrain, z);
                } else if (const auto* base = ref ? ref->GetBaseObject() : nullptr;
                    walkable && base && base->Is(RE::FormType::Static) && z - visual <= 28.0f &&
                    (layer == RE::COL_LAYER::kStatic || layer == RE::COL_LAYER::kTerrain || layer == RE::COL_LAYER::kGround)) {
                    sample.ice = (std::max)(sample.ice, z);
                } else {
                    sample.obstruction = (std::max)(sample.obstruction, z);
                }
            };
            if (hits.hits.empty()) {
                read(pick.rayOutput);
            } else {
                for (const auto& hit : hits.hits) {
                    read(hit);
                }
            }
            return sample;
        }

        bool LayeredBedLive(const RE::TESObjectREFR* ref, RE::bhkWorld* world)
        {
            const auto* cell = ref ? ref->GetParentCell() : nullptr;
            return ref && !ref->IsDisabled() && !ref->IsMarkedForDeletion() && !ref->IsDeleted() &&
                cell && cell->IsAttached() && cell->GetbhkWorld() == world;
        }

        std::array<bool, 4> OccupiedSpectralBeds(RE::ProcessLists& lists, const GreaterBedPairs& beds)
        {
            std::array<bool, 4> occupied{};
            const auto mark = [&](const RE::Actor* actor) {
                const auto use = actor ? actor->GetOccupiedFurniture().get() : RE::NiPointer<RE::TESObjectREFR>{};
                for (std::size_t i = 0; use && i < occupied.size(); ++i) {
                    occupied[i] |= use.get() == beds[i].marker;
                }
            };
            const auto player_use = ObservePlayerFurniture(RE::PlayerCharacter::GetSingleton());
            for (std::size_t i = 0; i < occupied.size(); ++i) {
                occupied[i] = player_use.exact && beds[i].marker && player_use.exact == beds[i].marker->GetFormID();
            }
            const auto pose = BedRest::ReadUse(player_use.exact, player_use.Transitioning());
            if (pose.marker) {
                const auto& camp = ConjuredOf(Mapper::ConjuredShelter::Maior);
                const auto* shell = LoadOwnedRef(camp.tent_ref, camp.tent);
                occupied[0] |= pose.tent ? shell && shell->GetFormID() == pose.tent : MatchesSpectralBedRest(camp, pose.marker);
            }
            lists.ForEachHighActor([&](RE::Actor* actor) {
                mark(actor);
                return RE::BSContainer::ForEachResult::kContinue;
            });
            return occupied;
        }

        float PoseRotationError(const RE::NiAVObject& root, const RE::NiPoint3& angles)
        {
            RE::NiMatrix3 expected;
            expected.EulerAnglesToAxesZXY(angles);
            float error = 0.0f;
            for (std::size_t row = 0; row < 3; ++row) {
                for (std::size_t col = 0; col < 3; ++col) {
                    error = (std::max)(error, std::abs(root.world.rotate.entry[row][col] - expected.entry[row][col]));
                }
            }
            return error;
        }

        void SetSpectralBedPose(RE::TESObjectREFR& ref, const Mapper::LaidPiece& pose)
        {
            const auto at = RE::NiPoint3(pose.x, pose.y, *pose.support_z);
            const auto angle = RE::NiPoint3(pose.tilt.x, pose.tilt.y, pose.angle_z);
            const auto prior = ref.GetAngle();
            const auto* root = ref.Get3D();
            if (at.GetDistance(ref.GetPosition()) < 0.08f &&
                std::abs(angle.x - prior.x) < 0.001f && std::abs(angle.y - prior.y) < 0.001f &&
                std::abs(std::remainder(angle.z - prior.z, 6.2831853f)) < 0.001f &&
                (!root || (root->world.translate.GetDistance(at) < 0.08f && PoseRotationError(*root, angle) < 0.003f))) {
                return;
            }
            ref.SetPosition(at);
            ref.SetAngle(angle);
            ref.Update3DPosition(true);
        }

        Mapper::LaidPiece BedPose(const RE::TESObjectREFR* ref);

        void SeatLoadedSpectralBeds(Forms::Conjured& camp)
        {
            auto* shell = LoadOwnedRef(camp.tent_ref, camp.tent);
            auto* cell = shell ? shell->GetParentCell() : nullptr;
            auto* world = cell && cell->IsAttached() ? cell->GetbhkWorld() : nullptr;
            const auto* root = LayeredBedLive(shell, world) ? shell->Get3D() : nullptr;
            auto* tes = RE::TES::GetSingleton();
            if (!root || !world || !tes) {
                camp.bed_load = {};
                return;
            }
            auto& loaded = camp.bed_load;
            if (loaded.shell != shell->GetFormID() || loaded.root != root) {
                loaded = {};
                loaded.shell = shell->GetFormID();
                loaded.root = root;
            }
            const auto& pose = root->world;
            const auto& matrix = pose.rotate.entry;
            if (!(std::abs(pose.scale - Mapper::kConjuredShellScaleMaior) < 0.02f &&
                pose.translate.GetDistance(shell->GetPosition()) < 2.0f && matrix[2][2] > 0.975f && matrix[2][2] <= 1.001f)) {
                return;
            }
            GreaterBedPairs pairs;
            std::array<const RE::NiAVObject*, 4> art_roots{};
            for (std::size_t i = 0; i < pairs.size(); ++i) {
                pairs[i] = GreaterBedPair(camp, i);
                if (!LayeredBedLive(pairs[i].art, world) || !LayeredBedLive(pairs[i].marker, world)) {
                    loaded.beds[i] = {};
                    continue;
                }
                art_roots[i] = pairs[i].art->Get3D();
                if (loaded.beds[i].root != art_roots[i] || loaded.beds[i].marker != pairs[i].marker->GetFormID()) {
                    loaded.beds[i] = {};
                    loaded.beds[i].root = art_roots[i];
                    loaded.beds[i].marker = pairs[i].marker->GetFormID();
                }
            }
            if (std::ranges::all_of(loaded.beds, [](const auto& bed) { return bed.done; })) {
                return;
            }
            auto* actors = RE::ProcessLists::GetSingleton();
            if (!actors) {
                return;
            }
            const auto occupied = OccupiedSpectralBeds(*actors, pairs);
            const Mapper::SpectralFloorFrame frame{ { pose.translate.x, pose.translate.y, pose.translate.z },
                { matrix[0][0], matrix[1][0], matrix[2][0] }, { matrix[0][1], matrix[1][1], matrix[2][1] },
                { matrix[0][2], matrix[1][2], matrix[2][2] }, pose.scale };
            const auto layout = Mapper::SpectralBedsOnFloor(frame);
            const auto* barrier = BarrierOf(Mapper::ConjuredShelter::Maior);
            for (std::size_t i = 0; i < pairs.size(); ++i) {
                auto& bed = loaded.beds[i];
                if (!art_roots[i] || bed.done || occupied[i]) {
                    continue;
                }
                const auto& pair = pairs[i];
                const auto& nominal = layout[i];
                const auto prior = pair.art->GetPosition();
                const auto prior_marker = pair.marker->GetPosition();
                const auto marker_match = Mapper::MatchSpectralBedMarker(nominal, BedPose(pair.marker), i == 0);
                if (std::hypot(prior.x - nominal.x, prior.y - nominal.y) > 14.0f ||
                    std::abs(prior.z - *nominal.support_z) > 54.0f || marker_match == Mapper::BedMarkerMatch::Unknown) {
                    bed.done = true;
                    spdlog::info("MAGIC bed support tent={:08X} slot={} result=unrecognized_pose", loaded.shell, i);
                    continue;
                }

                const float render_offset = 0.35f * frame.scale / frame.up[2];
                const auto points = Mapper::SpectralBedBearingPoints(nominal);
                std::array<Mapper::SpectralBearing, 9> bearings;
                std::array<SpectralSurfaceRead, 9> samples;
                float highest_blocker = -std::numeric_limits<float>::infinity();
                float lowest_rise = std::numeric_limits<float>::infinity(), highest_rise = -lowest_rise;
                int floor_hits = 0;
                for (std::size_t j = 0; j < points.size(); ++j) {
                    const auto& point = points[j];
                    const float visual = nominal.floor->At(point.x, point.y) + render_offset;
                    auto& sample = samples[j];
                    sample = ReadSpectralSurface(*world, *tes, point, visual, shell, barrier, pairs, pair.art);
                    bearings[j] = { point.x, point.y, sample.Bearing() };
                    floor_hits += std::isfinite(sample.floor);
                    const float rise = sample.Bearing() - visual;
                    lowest_rise = (std::min)(lowest_rise, rise);
                    highest_rise = (std::max)(highest_rise, rise);
                    highest_blocker = (std::max)(highest_blocker, sample.obstruction - sample.Bearing());
                }
                if (floor_hits == 0 && ++bed.attempts < 3) {
                    continue; // the 3D can attach before its collision finishes
                }
                const auto fit = highest_blocker > 0.75f ? std::nullopt : Mapper::FitSpectralBedToSupport(nominal, bearings);
                const auto& before_center = samples[4];
                const float art_before = art_roots[i]->world.translate.z;
                float marker_z = prior_marker.z;
                bool marker_synced = false;
                if (fit) {
                    const auto marker = Mapper::BedMarkerPose(fit->art, Mapper::BedArt::Spectral,
                        marker_match == Mapper::BedMarkerMatch::PlayerSleep);
                    SetSpectralBedPose(*pair.art, fit->art);
                    SetSpectralBedPose(*pair.marker, marker);
                    marker_z = *marker.support_z;
                    const RE::NiPoint3 target_marker(marker.x, marker.y, marker_z);
                    const RE::NiPoint3 marker_angles(marker.tilt.x, marker.tilt.y, marker.angle_z);
                    const auto* marker_root = pair.marker->Get3D();
                    marker_synced = pair.marker->GetPosition().GetDistance(target_marker) < 0.25f &&
                        (!marker_root || (marker_root->world.translate.GetDistance(target_marker) < 0.25f &&
                            PoseRotationError(*marker_root, marker_angles) < 0.003f));
                }
                const auto* current = pair.art->Get3D();
                const auto collision = fit ? ReadSpectralSurface(*world, *tes, points[4], before_center.visual, shell, barrier, pairs, pair.art)
                    : before_center;
                const float target = fit ? *fit->art.support_z : prior.z;
                const auto actual_angle = pair.art->GetAngle();
                const float top_offset = fit ? 5.76f * std::hypot(1.0f, fit->art.floor->grade_x, fit->art.floor->grade_y) : 0.0f;
                const auto desired_angle = fit ? RE::NiPoint3(fit->art.tilt.x, fit->art.tilt.y, fit->art.angle_z) : actual_angle;
                const float rotation_error = current ? PoseRotationError(*current, desired_angle) : -1.0f;
                const bool synced = marker_synced && current && std::abs(current->world.translate.z - target) < 0.25f &&
                    rotation_error < 0.003f && std::isfinite(collision.art_top) &&
                    std::abs(collision.art_top - target - top_offset) < 2.0f;
                const bool retry = fit && !synced && !bed.reconsidered;
                const auto gap_z = [value = before_center.visual](float z) {
                    return std::isfinite(z) ? z - value : std::numeric_limits<float>::quiet_NaN();
                };
                spdlog::info("MAGIC bed support tent={:08X} slot={} art={:08X} marker={:08X} result={} "
                    "shell_z={:.2f} up=({:.3f},{:.3f},{:.3f}) scale={:.2f} visual={:.2f} floor_dz={:.2f} terrain_dz={:.2f} ice_dz={:.2f} "
                    "floor_hits={}/9 key={} blocker={:.2f} bearing_rise=[{:.2f},{:.2f}] nominal={:.2f} old_ref={:.2f} old_3d={:.2f} "
                    "target={:.2f} actual_ref={:.2f} actual_3d={:.2f} pitch={:.3f} roll={:.3f} yaw={:.3f} rot_error={:.4f} "
                    "min_gap={:.2f} max_gap={:.2f} marker_z={:.2f} marker_actual_z={:.2f} marker_synced={} havok_top_before={:.2f} havok_top_after={:.2f} synced={} retry={}",
                    loaded.shell, i, pair.art->GetFormID(), pair.marker->GetFormID(),
                    fit ? "seated" : highest_blocker > 0.75f ? "obstruction" : "uneven_support",
                    frame.origin[2], frame.up[0], frame.up[1], frame.up[2], frame.scale,
                    before_center.visual, gap_z(before_center.floor), gap_z(before_center.terrain), gap_z(before_center.ice),
                    floor_hits, before_center.shell_key, highest_blocker, lowest_rise, highest_rise,
                    *nominal.support_z, prior.z, art_before, target,
                    pair.art->GetPosition().z, current ? current->world.translate.z : std::numeric_limits<float>::quiet_NaN(),
                    actual_angle.x, actual_angle.y, actual_angle.z, rotation_error, fit ? fit->min_clearance : -1.0f,
                    fit ? fit->max_clearance : -1.0f, marker_z, pair.marker->GetPosition().z, marker_synced,
                    gap_z(before_center.art_top), gap_z(collision.art_top), synced, retry);
                bed.done = !retry;
                bed.reconsidered |= retry;
            }
        }

        void NameConjuredPlayerBed(RE::TESObjectREFR* art)
        {
            if (!art || (art->GetBaseObject() != F().conjured_art_bed
                && art->GetBaseObject() != ConjuredOf(Mapper::ConjuredShelter::Maior).bed)) {
                return;
            }
            constexpr std::string_view name = "Your Conjured Bedroll";
            const char* current = art->GetDisplayFullName();
            if (!current || name != current) {
                const bool renamed = art->SetDisplayName(name.data(), true);
                spdlog::info("MAGIC player bed prompt ref={:08X} named={:d}", art->GetFormID(), renamed);
            }
        }
    }

    std::optional<ConjuredFieldPose> ConjuredFieldAt(Mapper::ConjuredShelter kind, const RE::TESObjectREFR* shell)
    {
        if (LoadRef(ConjuredOf(kind).tent_ref) != shell) {
            return std::nullopt;
        }
        if (auto* barrier = BarrierOf(kind); barrier && !barrier->IsDisabled()) {
            const auto fit = Mapper::ConjuredBarrierOf(ConjuredOf(kind).entry->grade);
            auto ground = barrier->GetPosition();
            ground.z += fit.Relift(barrier->GetScale()) - fit.lift_units;
            return ConjuredFieldPose{ ground, barrier->GetAngleZ() };
        }
        return std::nullopt;
    }

    RE::FormID ActiveConjuredField()
    {
        for (const auto kind : { Mapper::ConjuredShelter::Menor, Mapper::ConjuredShelter::Maior }) {
            if (auto* barrier = BarrierOf(kind); barrier && !barrier->IsDisabled()) {
                return barrier->GetFormID();
            }
        }
        return 0;
    }

    bool HasConjuredShelter(Mapper::ConjuredShelter kind)
    {
        const auto& c = ConjuredOf(kind);
        const auto* shell = c.ready ? LoadRef(c.tent_ref) : nullptr;
        return shell && !shell->IsDisabled() && !shell->IsMarkedForDeletion();
    }

    RE::TESObjectREFR* GreaterCampfire()
    {
        return LoadOwnedRef(ConjuredOf(Mapper::ConjuredShelter::Maior).fire_ref, F().campfire);
    }

    std::optional<float> RescueFireSupport(RE::PlayerCharacter* player, const RE::NiPoint3& at)
    {
        const auto& params = Config::Get().Mapper();
        Mapper::LaidPiece fire;
        fire.role = Mapper::LaidRole::Campfire;
        fire.x = at.x;
        fire.y = at.y;
        fire.angle_z = player->GetAngleZ();
        fire.footprint_m = 107.0f / Mapper::kUnitsPerMeter;
        auto site = Survey(player, { fire }, { at.x, at.y, fire.angle_z }, SurveyFloor::None, false);
        site.in_combat = false;
        const auto verdict = Mapper::ValidateSite(site, params);
        if (!verdict.Valid()) {
            LogSiteContact("rescue_fire", verdict);
            return std::nullopt;
        }
        const float ground = site.pieces.front().samples.front().ground_z;
        const float rise = std::abs(ground - player->GetPosition().z) / Mapper::kUnitsPerMeter;
        if (rise > 0.50f) {
            LogSiteContact("rescue_fire", { Mapper::SiteRefusal::DoorSlope, 0, rise, site.pieces.front().samples.front() });
            return std::nullopt;
        }
        return ground;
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

    RE::FormID OwnLitCampfireBase()
    {
        const auto* lit = F().fire_lit;
        return lit ? lit->GetFormID() : 0;
    }

    const std::unordered_map<RE::FormID, Mapper::ConjuredShelter>& ConjuredBases()
    {
        return F().conjured_bases;
    }

    void UpdateCampfires()
    {
        UpdateBenchVisibility();
        static std::vector<std::pair<RE::BGSConstructibleObject*, RE::BGSKeyword*>> probe_recipes;
        static bool recipes_scanned = false;
        static std::optional<bool> last_visible;
        const bool visible = Config::Get().Debug().show_probe_recipes;
        if (!recipes_scanned) {
            if (auto* handler = RE::TESDataHandler::GetSingleton()) {
                for (RE::FormID local = 0x870; local < 0x881; ++local) {
                    if (auto* recipe = handler->LookupForm<RE::BGSConstructibleObject>(local, "LW_SondaTendas.esp")) {
                        probe_recipes.emplace_back(recipe, recipe->benchKeyword);
                    }
                }
                recipes_scanned = true;
            }
        }
        if (recipes_scanned && last_visible != visible) {
            for (const auto& [recipe, bench] : probe_recipes) {
                recipe->benchKeyword = visible ? bench : nullptr;
            }
            last_visible = visible;
            spdlog::info("CAMP probe recipes visible={:d} matched={}", visible, probe_recipes.size());
        }
        auto& forms = F();
        if (!forms.fires_ready) {
            return;
        }
        const float now = HoursPassed();
        if (!std::isfinite(now)) {
            return; // no clock this tick is not a deadline
        }
        const auto& mp = Config::Get().Mapper();
        auto* player = RE::PlayerCharacter::GetSingleton();
        for (int i = 0; i < static_cast<int>(forms.fire_slots.size()); ++i) {
            auto& s = forms.fire_slots[static_cast<std::size_t>(i)];
            if (s.unlit->value < 1.0f) {
                continue;
            }
            RE::TESObjectREFR* unlit = LoadRef(s.unlit);
            if (!unlit) {
                RemoveFire(i, "removed", "lost", "tick");
                continue;
            }
            const Mapper::CampfireState state{ s.lit->value >= 1.0f, s.since->value };
            const auto step = Mapper::StepCampfire(state, now, mp);
            if (step.burned_out) {
                DouseFire(i, step.state.since_hours, "burned_out", "tick");
                if (player && !step.expired && player->GetWorldspace() == unlit->GetWorldspace()
                    && player->GetPosition().GetDistance(unlit->GetPosition()) <= mp.acampamento_raio_metros * Mapper::kUnitsPerMeter) {
                    Notify("Your campfire has burned out.");
                }
            }
            if (step.expired) {
                RemoveFire(i, "expired", "days", "tick");
            }
        }
    }

    void ConjureShelter(RE::PlayerCharacter* player, Mapper::ConjuredShelter kind, const char* source)
    {
        auto& c = ConjuredOf(kind);
        if (!player || !c.ready || !F().campfire) {
            spdlog::info("MAGIC shelter refused kind={} source={} reason=forms_missing", Mapper::ToString(kind), source);
            return;
        }
        const auto* actor_state = player->AsActorState();
        if (!actor_state || actor_state->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal || player->IsMoving() ||
            actor_state->IsSwimming() || actor_state->IsSneaking()) {
            Notify("Stand still to conjure a shelter.");
            spdlog::info("MAGIC shelter refused kind={} source={} reason=posture", Mapper::ToString(kind), source);
            return;
        }
        const auto other = kind == Mapper::ConjuredShelter::Menor ? Mapper::ConjuredShelter::Maior : Mapper::ConjuredShelter::Menor;
        if (LiveCampRef(LoadOwnedRef(c.tent_ref, c.tent))) {
            if (RemoveConjured(kind, "dismissed")) {
                Notify("You dismiss the conjured shelter.");
            }
            return;
        }
        const auto& other_camp = ConjuredOf(other);
        if (LiveCampRef(LoadOwnedRef(other_camp.tent_ref, other_camp.tent))) {
            Notify("Dismiss your active conjured shelter first.");
            spdlog::info("MAGIC shelter refused kind={} source={} reason=another_active", Mapper::ToString(kind), source);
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
        const auto& mapper = Config::Get().Mapper();
        // Fase 12 F2 (D354): the ethereal art, its size and its furniture.
        const Mapper::Shelter shelter{ c.entry->grade, c.entry->material, Mapper::TentModel::Conjurado };
        // Conserto rodada 10 A (D331): ahead of the caster, the door toward
        // them, on ground the site check of D305 accepts.
        const RE::NiPoint3 at = player->GetPosition();
        const Mapper::SiteAnchor original =
            Mapper::ConjureAnchor(at.x, at.y, player->GetAngleZ(), shelter, mapper, c.entry->campfire);
        const bool greater = kind == Mapper::ConjuredShelter::Maior;
        const auto candidates = Mapper::ConjuredCampAnchors(original);
        const auto count = greater ? candidates.size() : std::size_t{ 1 };
        Mapper::SiteAnchor anchor = original;
        Mapper::ConjuredLayout lay;
        Mapper::SiteVerdict original_verdict;
        for (std::size_t i = 0; i < count; ++i) {
            anchor = candidates[i];
            lay = Mapper::LayoutConjured(anchor, shelter, c.entry->campfire, mapper);
            std::vector<Mapper::LaidPiece> footprint{ lay.shell };
            if (greater) {
                footprint.insert(footprint.end(), lay.bed_art.begin(), lay.bed_art.end());
                for (const auto* part : { &lay.fire, &lay.station, &lay.table_art }) {
                    if (*part) {
                        footprint.push_back(**part);
                    }
                }
            }
            const auto floor_type = greater ? SurveyFloor::FittedSpectral : SurveyFloor::None;
            auto survey = Survey(player, footprint, anchor, floor_type, false);
            survey.in_combat = false; // a spell, cast where a physical camp may not be made
            const auto verdict = Mapper::ValidateSite(survey, mapper);
            if (i == 0) {
                original_verdict = verdict;
            }
            if (!verdict.Valid()) {
                LogSiteContact("conjure", verdict);
                spdlog::info("MAGIC shelter site kind={} try={} result={} measured={:.2f} anchor=({:.1f},{:.1f})",
                    Mapper::ToString(kind), i, Mapper::ToString(verdict.refusal), verdict.measured, anchor.x, anchor.y);
                if (i + 1 < count) {
                    continue;
                }
                spdlog::info("MAGIC shelter refused kind={} source={} reason=site site={} tries={}",
                    Mapper::ToString(kind), source, Mapper::ToString(original_verdict.refusal), count);
                Notify(RefusalText(original_verdict.refusal));
                return;
            }
            if (greater) {
                Mapper::SeatConjuredCamp(lay, survey);
                spdlog::info("MAGIC shelter site kind=Maior chosen={} original={} moved_m={:.2f} floor_slope={:.2f}",
                    i, Mapper::ToString(original_verdict.refusal),
                    std::hypot(anchor.x - original.x, anchor.y - original.y) / Mapper::kUnitsPerMeter, lay.shell.floor->SlopeDegrees());
            }
            break;
        }
        const auto& tent_piece = lay.shell;
        const auto physical = ActivePhysicalTent();
        if (!Mapper::CanCreateCamp(Mapper::CampCreation::ConjuredShelter, physical != 0, false)) {
            spdlog::info("MAGIC shelter refused kind={} source={} reason=physical_active tent={:08X}",
                Mapper::ToString(kind), source, physical);
            Notify("Pack up your tent before conjuring a shelter.");
            return;
        }
        if (!RemoveConjured(kind, "clear_stale")) {
            return;
        }

        auto& forms = F();
        // Persistent, all of them: the deadline can fall with the player far
        // away, and the GLOB finds the reference by id only if it persists.
        RE::TESObjectREFR* tent = PlaceAt(player, c.tent, tent_piece, true, tent_piece.support_z ? 0.0f : TentLift(tent_piece, at.z));
        if (!tent) {
            spdlog::warn("MAGIC shelter refused kind={} source={} reason=place_failed", Mapper::ToString(kind), source);
            return;
        }
        if (tent_piece.scale != 1.0f) {
            tent->SetScale(tent_piece.scale); // D354: the greater shell at 1.5, its furniture not
        }
        // D355: the force field, at the camp point, its collision off.
        std::vector<RE::TESObjectREFR*> extra;
        RE::TESObjectREFR* barrier = PlaceAt(player,
            forms.barrier[lay.barrier_mesh == Mapper::BarrierMesh::Large ? 1 : 0], lay.barrier, true, lay.barrier_lift_units);
        if (barrier) {
            barrier->SetScale(lay.barrier.scale);
            StripBarrierCollision(kind, barrier, "placed");
        }
        extra.push_back(barrier);
        // D354: the bedrolls and the table of INTEGRACAO.txt over the invisible
        // bed and the station of D350 (the station after its table, as Execute).
        for (const auto& art : lay.bed_art) {
            auto* ref = PlaceAt(player, forms.conjured_art_bed, art, true, art.support_z ? 0.0f : lay.bed_art_lift_units);
            if (art.index == 0) {
                NameConjuredPlayerBed(ref);
            }
            extra.push_back(ref);
        }
        RE::TESObjectREFR* bed = nullptr;
        int beds = 0;
        for (std::size_t i = 0; i < lay.beds.size(); ++i) {
            RE::TESObjectREFR* r = c.bed ? PlaceAt(player, c.bed, lay.beds[i], true, lay.beds[i].support_z ? 0.0f : lay.bed_lift_units) : nullptr;
            beds += r ? 1 : 0;
            if (i == 0) {
                bed = r;
                NameConjuredPlayerBed(bed);
            } else {
                extra.push_back(r);
            }
        }
        RE::TESObjectREFR* station = nullptr;
        if (lay.table_art && lay.station) {
            auto* alchemy_art = PlaceAt(player, forms.conjured_art_table, lay.table_art.value(), true,
                lay.table_art->support_z ? 0.0f : lay.table_lift_units);
            extra.push_back(alchemy_art);
            station = PlaceAt(player, forms.conjured_station, lay.station.value(), true);
            if (station) {
                TrackAlchemyPair(station, alchemy_art, "conjured");
            }
            extra.push_back(station);
        }
        RE::TESObjectREFR* fire = lay.fire ? PlaceAt(player, forms.campfire, lay.fire.value(), true) : nullptr;

        SetGlobal(c.tent_ref, StoreRef(tent));
        SetGlobal(c.bed_ref, StoreRef(bed));
        SetGlobal(c.fire_ref, StoreRef(fire));
        int stored = 0;
        for (std::size_t i = 0; i < c.pieces.size(); ++i) {
            const float v = i < extra.size() ? StoreRef(extra[i]) : 0.0f;
            SetGlobal(c.pieces[i], v);
            stored += v >= 1.0f ? 1 : 0;
        }
        if (!barrier || beds != static_cast<int>(lay.beds.size()) ||
            (lay.fire && !fire) || (lay.station && !station) ||
            std::ranges::find(extra, nullptr) != extra.end()) {
            RemoveConjured(kind, "rollback_incomplete");
            Notify("The conjured shelter did not take shape.");
            return;
        }
        SetGlobal(c.placed_at, now);
        Wardrobe::Place(*tent, shelter);
        if (std::string_view(source) == "spell") {
            const float xp = kind == Mapper::ConjuredShelter::Maior ? 60.0f : 30.0f;
            player->AddSkillExperience(RE::ActorValue::kConjuration, xp);
            spdlog::info("MAGIC shelter xp kind={} award={:.1f}", Mapper::ToString(kind), xp);
        }
        spdlog::info("MAGIC shelter pieces kind={} model={} scale={:.2f} radius_m={:.2f} beds={} of {} bed_art={} table={:d} station={:08X} barrier={:08X} mesh={} barrier_scale={:.3f} lift={:.1f} stored={} of {}",
            Mapper::ToString(kind), Mapper::ToString(shelter.model), tent_piece.scale, Mapper::TentRadiusMeters(shelter, mapper), beds,
            lay.beds.size(), lay.bed_art.size(), lay.table_art.has_value(), station ? station->GetFormID() : 0,
            barrier ? barrier->GetFormID() : 0, Mapper::ToString(lay.barrier_mesh), lay.barrier.scale, lay.barrier_lift_units,
            stored, c.pieces.size());
        spdlog::info("MAGIC shelter conjured kind={} source={} tent={:08X} bed={:08X} fire={:08X} at_hours={:.3f} lasts_hours={:.2f} anchor=({:.1f},{:.1f}) ahead_m={:.2f} heading={:.3f}",
            Mapper::ToString(kind), source, tent->GetFormID(), bed ? bed->GetFormID() : 0, fire ? fire->GetFormID() : 0, now,
            Mapper::ConjuredShelterHours(kind, mapper), anchor.x, anchor.y,
            std::hypot(anchor.x - at.x, anchor.y - at.y) / Mapper::kUnitsPerMeter, anchor.heading);
        Notify(kind == Mapper::ConjuredShelter::Maior ? "You conjure a camp." : "You conjure a shelter.");
    }

    void UpdateConjured()
    {
        const auto& mapper = Config::Get().Mapper();
        const auto lesser = Mapper::ConjuredShelter::Menor;
        const auto greater = Mapper::ConjuredShelter::Maior;
        const auto& lesser_camp = ConjuredOf(lesser);
        const auto& greater_camp = ConjuredOf(greater);
        if (lesser_camp.ready && greater_camp.ready && LoadRef(lesser_camp.tent_ref) && LoadRef(greater_camp.tent_ref)) {
            RemoveConjured(lesser_camp.placed_at->value <= greater_camp.placed_at->value ? lesser : greater, "legacy_two_active");
        }
        // Fase 12 F2 (D358): the barriers of the comparison row walk through too.
        for (auto& pb : F().probe_barriers) {
            const auto ref = pb.handle.get();
            RE::NiAVObject* root = ref && ref->Is3DLoaded() ? ref->Get3D() : nullptr;
            if (root && root != pb.root) {
                ref->SetCollision(false);
                const GhostCollision gc = NoCollision(root);
                pb.root = root;
                spdlog::info("CAMP probe barrier collision ref={:08X} bodies={} layer_after={}", ref->GetFormID(), gc.bodies, gc.after);
            }
        }
        for (const Mapper::ConjuredShelter kind : { Mapper::ConjuredShelter::Menor, Mapper::ConjuredShelter::Maior }) {
            auto& c = ConjuredOf(kind);
            if (c.rollback_pending) {
                RemoveConjured(kind, "rollback_incomplete");
                continue;
            }
            if (!c.ready || !c.tent_ref || c.tent_ref->value < 1.0f) {
                continue; // nothing conjured
            }
            StripBarrierCollision(kind, BarrierOf(kind), "tick"); // D355: a 3D loaded since
            const float now = HoursPassed();
            if (!std::isfinite(now)) {
                continue; // no clock this tick is not a deadline
            }
            if (Mapper::ConjuredShelterExpired(kind, c.placed_at->value, now, mapper)) {
                const float placed = c.placed_at->value;
                if (RemoveConjured(kind, "expired")) {
                    spdlog::info("MAGIC shelter expired kind={} placed_hours={:.3f} now_hours={:.3f}",
                        Mapper::ToString(kind), placed, now);
                    Notify(kind == Mapper::ConjuredShelter::Maior ? "Your conjured camp fades." : "Your conjured shelter fades.");
                }
            } else {
                c.expiry_deferred = false;
                if (kind == Mapper::ConjuredShelter::Maior) {
                    SeatLoadedSpectralBeds(c);
                }
            }
        }
        Magic::ReconcileShelterEffects("tick");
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
                        pitch ? Mount(p, "power") : RequestStrike(p, "power", NearestStrikeTent(p)); // D246: asks first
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
            if (!a_event || !a_event->actor || !forms.ready ||
                a_event->actor.get() != RE::PlayerCharacter::GetSingleton()) {
                return RE::BSEventNotifyControl::kContinue;
            }
            WalkingStick::ObserveEquip(a_event->baseObject, a_event->equipped);
            if (!a_event->equipped) {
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
    namespace
    {
        bool LiveCampRef(const RE::TESObjectREFR* ref)
        {
            return ref && !ref->IsDisabled() && !ref->IsMarkedForDeletion() && !ref->IsDeleted();
        }

        Mapper::LaidPiece BedPose(const RE::TESObjectREFR* ref)
        {
            const auto pos = ref->GetPosition();
            const auto angle = ref->GetAngle();
            Mapper::LaidPiece piece;
            piece.x = pos.x;
            piece.y = pos.y;
            piece.angle_z = angle.z;
            piece.tilt = { angle.x, angle.y };
            piece.support_z = pos.z;
            piece.scale = ref->GetScale();
            return piece;
        }

        bool MatchesBedRestAnchor(const RE::TESObjectREFR* marker, const RE::TESObjectREFR* mat, Mapper::BedArt kind)
        {
            if (!LiveCampRef(marker) || !LiveCampRef(mat) || marker->GetWorldspace() != mat->GetWorldspace() ||
                (!marker->GetWorldspace() && marker->GetParentCell() != mat->GetParentCell())) {
                return false;
            }
            return Mapper::FitsBedRestPlacement(BedPose(mat), BedPose(marker), kind);
        }

        bool MatchesSpectralBedRest(const Forms::Conjured& camp, RE::FormID marker)
        {
            if (!marker) {
                return false;
            }
            const auto pair = GreaterBedPair(camp, 0);
            const auto* helper = RE::TESForm::LookupByID<RE::TESObjectREFR>(marker);
            return MatchesBedRestAnchor(helper, pair.art, Mapper::BedArt::Spectral);
        }

        struct BedSlot
        {
            RE::TESObjectREFR* tent;
            std::uint32_t slot;
            Mapper::BedArt kind;
        };

        std::optional<BedSlot> FindBedSlot(RE::TESObjectREFR* tent, const RE::TESObjectREFR* ref, bool marker,
            const Mapper::LaidPiece* trial_pose = nullptr)
        {
            if (!LiveCampRef(tent) || !LiveCampRef(ref) || tent->GetWorldspace() != ref->GetWorldspace()) {
                return std::nullopt;
            }
            const auto& f = F();
            const auto* base = tent->GetBaseObject();
            if (!base || !f.tent_activators.contains(base->GetFormID())) {
                return std::nullopt;
            }
            const auto local = f.placed_local_by_id.find(base->GetFormID());
            const auto* entry = local == f.placed_local_by_id.end() ? nullptr : Mapper::FindCampPlaced(local->second);
            if (!entry) {
                return std::nullopt;
            }
            const auto model = Mapper::ModelOfPlaced(local->second);
            const bool original_size = tent->GetScale() > 0.90f;
            const auto kind = Mapper::BedArtOf(entry->grade, model, original_size);
            const auto at = tent->GetPosition();
            const auto angle = tent->GetAngle();
            const auto center = Mapper::TentCenterFromRef(at.x, at.y, angle.z, { entry->grade, entry->material, model, original_size }, angle.x);
            Mapper::MountPlan plan;
            plan.tent = { entry, 0 };
            plan.tent_model = model;
            const auto pose = trial_pose ? *trial_pose : BedPose(ref);
            const bool grounded = base == f.grounded_lined_tent;
            const auto floor = (Mapper::HasLinedFloor(plan) || Mapper::HasFittedWaxedFloor(plan)) && !grounded
                ? std::optional{ Mapper::LinedFloorFromRef(at.x, at.y, at.z, angle.x, angle.y, angle.z, original_size) } : std::nullopt;
            if (!grounded && std::abs(*pose.support_z - (floor ? floor->At(pose.x, pose.y) : at.z)) > 100.0f) {
                return std::nullopt;
            }
            for (auto slot : Mapper::LayoutBeds({ center.x, center.y, angle.z - Mapper::TentArtTurn(model) },
                    plan, Config::Get().Mapper(), original_size)) {
                const bool own = slot.index == 0;
                const float bed_lift = Mapper::BedSpotLiftUnits(entry->grade, model);
                if (floor) {
                    Mapper::SeatOnFloor(slot, *floor, bed_lift);
                }
                if (marker) {
                    if (grounded) {
                        slot.tilt = pose.tilt; // marker and its own bed share the locally surveyed tilt
                    }
                    const auto* expected_base = kind == Mapper::BedArt::Vanilla
                        ? (own ? f.camp_bed_player : f.camp_bed) : (own ? f.bed_marker_player : f.bed_marker);
                    if (ref->GetBaseObject() != expected_base) {
                        continue;
                    }
                    if (Mapper::FitsBedArt(Mapper::BedMarkerPose(slot, kind), pose) ||
                        (own && kind == Mapper::BedArt::Compact && Mapper::FitsBedArt(Mapper::BedMarkerPose(slot, kind, true), pose))) {
                        return BedSlot{ tent, static_cast<std::uint32_t>(slot.index), kind };
                    }
                    continue;
                } else if (kind == Mapper::BedArt::Vanilla ||
                    ref->GetBaseObject() != f.bed_art[BedArtIndex(entry->material == Mapper::ShelterMaterial::Forrada,
                        kind == Mapper::BedArt::Compact, own)]) {
                    continue;
                }
                if (Mapper::FitsBedArt(slot, pose)) {
                    return BedSlot{ tent, static_cast<std::uint32_t>(slot.index), kind };
                }
            }
            return std::nullopt;
        }

        std::optional<BedSlot> FindLegacyBedSlot(RE::TESObjectREFR* ref, bool marker)
        {
            std::optional<BedSlot> match;
            for (auto* tent : RefsNear(ref, 700.0f, F().tent_activators, kBedCellScan)) {
                if (const auto slot = FindBedSlot(tent, ref, marker)) {
                    if (match && match->tent != tent) {
                        return std::nullopt; // overlapping layout is ambiguous
                    }
                    match = slot;
                }
            }
            return match;
        }

        RE::TESObjectREFR* ResolvePhysicalBed(RE::TESObjectREFR* art, const char*& route)
        {
            const auto art_id = art->GetFormID();
            const auto matches = [&](RE::TESObjectREFR* marker, const BedSlot& expected) {
                const auto candidate = FindBedSlot(expected.tent, marker, true);
                return candidate && candidate->slot == expected.slot
                    && Mapper::FitsBedMarker(BedPose(art), BedPose(marker), expected.kind, expected.slot == 0);
            };
            if (const auto link = CampPersistence::FindBed(art_id)) {
                auto* tent = RE::TESForm::LookupByID<RE::TESObjectREFR>(link->tent);
                auto* marker = RE::TESForm::LookupByID<RE::TESObjectREFR>(link->marker);
                if (const auto slot = FindBedSlot(tent, art, false); slot && slot->slot == link->slot && matches(marker, *slot)) {
                    route = "saved";
                    return marker;
                }
            }
            const auto slot = FindLegacyBedSlot(art, false);
            if (!slot) {
                return nullptr;
            }
            RE::TESObjectREFR* found = nullptr;
            for (auto* marker : RefsNear(art, kBedRouteUnits, F().marker_bases, kBedCellScan)) {
                if (matches(marker, *slot)) {
                    const auto owner = FindLegacyBedSlot(marker, true);
                    if (!owner || owner->tent != slot->tent || owner->slot != slot->slot) {
                        continue;
                    }
                    if (found && found != marker) {
                        return nullptr;
                    }
                    found = marker;
                }
            }
            if (found) {
                route = "geometry";
                CampPersistence::Remember(CampPersistence::BedLink{ art_id, found->GetFormID(), slot->tent->GetFormID(), slot->slot });
            }
            return found;
        }

        RE::TESObjectREFR* BedCamp(RE::TESObjectREFR* marker)
        {
            if (const auto link = CampPersistence::FindMarker(marker->GetFormID())) {
                auto* tent = RE::TESForm::LookupByID<RE::TESObjectREFR>(link->tent);
                if (const auto candidate = FindBedSlot(tent, marker, true); candidate && candidate->slot == link->slot) {
                    return tent;
                }
            }
            if (const auto candidate = FindLegacyBedSlot(marker, true)) {
                return candidate->tent;
            }
            return nullptr;
        }

        const RE::TESObjectREFR* NativeBedArt(RE::TESObjectREFR& bed)
        {
            if (ConjuredBedRole(&bed) == 1) {
                const auto pair = GreaterBedPair(ConjuredOf(Mapper::ConjuredShelter::Maior), 0);
                return pair.marker == &bed ? pair.art : nullptr;
            }
            if (bed.GetBaseObject() == F().camp_bed_player) {
                return &bed;
            }
            if (const auto link = CampPersistence::FindMarker(bed.GetFormID()); link && link->slot == 0) {
                auto* tent = RE::TESForm::LookupByID<RE::TESObjectREFR>(link->tent);
                auto* art = RE::TESForm::LookupByID<RE::TESObjectREFR>(link->art);
                const auto marker_slot = FindBedSlot(tent, &bed, true);
                const auto art_slot = FindBedSlot(tent, art, false);
                if (marker_slot && art_slot && marker_slot->slot == 0 && art_slot->slot == 0 &&
                    Mapper::FitsBedMarker(BedPose(art), BedPose(&bed), art_slot->kind, true)) {
                    return art;
                }
            }
            const auto slot = FindLegacyBedSlot(&bed, true);
            if (!slot || slot->slot != 0) {
                return nullptr;
            }
            const RE::TESObjectREFR* found = nullptr;
            for (auto* candidate : RefsNear(&bed, kBedRouteUnits, F().bed_art_bases, kBedCellScan)) {
                const auto owner = FindLegacyBedSlot(candidate, false);
                if (owner && owner->tent == slot->tent && owner->slot == 0 &&
                    Mapper::FitsBedMarker(BedPose(candidate), BedPose(&bed), slot->kind, true)) {
                    if (found && found != candidate) {
                        return nullptr;
                    }
                    found = candidate;
                }
            }
            return found;
        }
    }

    namespace
    {
        struct SpectralAim
        {
            ConjuredBedPair pair;
            std::size_t slot;
        };

        std::array<float, 3> Coordinates(const RE::NiPoint3& point)
        {
            return { point.x, point.y, point.z };
        }

        bool CampSightClear(RE::bhkWorld& world, const RE::NiPoint3& origin, const RE::NiPoint3& target,
            const RE::PlayerCharacter* player, const RE::TESObjectREFR* art, const RE::TESObjectREFR* marker = nullptr)
        {
            const float scale = RE::bhkWorld::GetWorldScale();
            RE::bhkPickData pick;
            RE::hkpAllRayHitCollector hits;
            pick.allRayHitCollector = &hits;
            pick.rayInput.from = RE::hkVector4(origin.x * scale, origin.y * scale, origin.z * scale, 0.0f);
            pick.rayInput.to = RE::hkVector4(target.x * scale, target.y * scale, target.z * scale, 0.0f);
            pick.rayInput.filterInfo.SetCollisionLayer(RE::COL_LAYER::kLOS);
            RE::BSReadLockGuard lock(world.worldLock);
            world.PickObject(pick);
            const auto blocks = [&](const RE::hkpWorldRayCastOutput& hit) {
                if (!hit.rootCollidable || !(hit.hitFraction >= 0.0f && hit.hitFraction <= 1.0f)) {
                    return false;
                }
                const auto* ref = RE::TESHavokUtilities::FindCollidableRef(*hit.rootCollidable);
                return !ref || (ref != player && ref != art && ref != marker);
            };
            // The floor, frame, terrain and all other refs still block LOS.
            return hits.hits.empty() ? !blocks(pick.rayOutput) : !std::ranges::any_of(hits.hits, blocks);
        }

        void AlignPlayerSleep(const RE::PlayerCharacter& player, RE::TESObjectREFR& bed)
        {
            const bool spectral = ConjuredBedRole(&bed) == 1;
            const auto slot = spectral ? std::nullopt : FindBedSlot(BedCamp(&bed), &bed, true);
            if (!spectral && (!slot || slot->slot != 0 || slot->kind != Mapper::BedArt::Compact)) {
                return;
            }
            const auto* art = NativeBedArt(bed);
            const auto* cell = bed.GetParentCell();
            auto* actors = RE::ProcessLists::GetSingleton();
            auto* world = cell && cell->IsAttached() ? cell->GetbhkWorld() : nullptr;
            if (!actors || !world || !LayeredBedLive(art, world) || !bed.Is3DLoaded() || !art->Is3DLoaded() ||
                art->GetWorldspace() != bed.GetWorldspace() || player.GetWorldspace() != bed.GetWorldspace() ||
                (cell->IsInteriorCell() && (art->GetParentCell() != cell || player.GetParentCell() != cell))) {
                return;
            }

            const auto kind = spectral ? Mapper::BedArt::Spectral : Mapper::BedArt::Compact;
            const auto mat = BedPose(art);
            const auto current = BedPose(&bed);
            const auto original = Mapper::BedMarkerPose(mat, kind);
            if (!Mapper::FitsBedMarker(mat, current, kind) || std::abs(*current.support_z - *original.support_z) > 8.0f) {
                return; // already calibrated, or the older marker has a different support
            }
            const auto adjusted = Mapper::BedMarkerPose(mat, kind, true);
            const auto at = bed.GetPosition();
            const RE::NiPoint3 delta{ adjusted.x - original.x, adjusted.y - original.y, *adjusted.support_z - *original.support_z };
            const auto target = at + delta;
            const auto grid = [](float coordinate) { return std::floor(coordinate / 4096.0f); };
            if (bed.GetWorldspace() && (grid(at.x) != grid(target.x) || grid(at.y) != grid(target.y))) {
                return;
            }
            if (slot) {
                auto trial = current;
                trial.x = target.x;
                trial.y = target.y;
                trial.support_z = target.z;
                const auto resolved = FindBedSlot(slot->tent, &bed, true, &trial);
                if (!resolved || resolved->slot != 0) {
                    return;
                }
            }
            const RE::NiPoint3 chest{ 0.0f, 0.0f, 30.0f };
            if (!CampSightClear(*world, at + chest, target + chest, &player, art, &bed)) {
                return;
            }
            bool occupied = false;
            actors->ForAllActors([&](RE::Actor* actor) {
                occupied = actor && actor->GetOccupiedFurniture().get().get() == &bed;
                return occupied ? RE::BSContainer::ForEachResult::kStop : RE::BSContainer::ForEachResult::kContinue;
            });
            if (occupied) {
                return;
            }
            bed.SetPosition(target);
            bed.Update3DPosition(true);
            spdlog::info("CAMP bed sleep calibrated bed={:08X} art={:08X} family={} delta=({:.2f},{:.2f},{:.2f})",
                bed.GetFormID(), art->GetFormID(), Mapper::ToString(kind), delta.x, delta.y, delta.z);
        }

        void StartBedRest(RE::PlayerCharacter& player, RE::TESObjectREFR& bed, Mapper::TentChoice choice,
            RE::TESObjectREFR* expected_owner, RE::NiPointer<RE::NiNode> carried_camera)
        {
            const auto refuse = [&](const char* reason) {
                spdlog::info("CAMP bed pose refused bed={:08X} reason={}", bed.GetFormID(), reason);
                Notify("There is no clear space to use this bedroll right now.");
            };
            if (!IsOwnPlayerBed(&bed)) {
                return refuse("wrong_bed");
            }
            RE::TESObjectREFR* tent = nullptr;
            auto* art = &bed;
            Mapper::BedArt kind = Mapper::BedArt::Vanilla;
            if (ConjuredBedRole(&bed) == 1) {
                const auto& camp = ConjuredOf(Mapper::ConjuredShelter::Maior);
                const auto pair = GreaterBedPair(camp, 0);
                tent = LoadOwnedRef(camp.tent_ref, camp.tent);
                if (pair.marker != &bed || !LiveCampRef(pair.art)) {
                    return refuse("spectral_pair_missing");
                }
                art = pair.art;
                kind = Mapper::BedArt::Spectral;
            } else {
                tent = BedCamp(&bed);
                const auto slot = FindBedSlot(tent, &bed, true);
                if (!slot || slot->slot != 0) {
                    return refuse("owner_missing");
                }
                kind = slot->kind;
            }
            if (!LiveCampRef(tent) || !tent->Is3DLoaded() || (expected_owner && tent != expected_owner)) {
                return refuse("owner_missing");
            }
            if (kind != Mapper::BedArt::Vanilla && kind != Mapper::BedArt::Spectral) {
                const auto matches = [&](RE::TESObjectREFR* candidate) {
                    const auto visible = FindBedSlot(tent, candidate, false);
                    return visible && visible->slot == 0 &&
                        Mapper::FitsBedMarker(BedPose(candidate), BedPose(&bed), kind, true);
                };
                art = nullptr;
                if (const auto link = CampPersistence::FindMarker(bed.GetFormID())) {
                    auto* saved = RE::TESForm::LookupByID<RE::TESObjectREFR>(link->art);
                    if (link->tent == tent->GetFormID() && link->slot == 0 && matches(saved)) {
                        art = saved;
                    }
                }
                if (!art) {
                    for (auto* candidate : RefsNear(&bed, kBedRouteUnits, F().bed_art_bases, kBedCellScan)) {
                        if (matches(candidate)) {
                            if (art && art != candidate) {
                                return refuse("ambiguous_art");
                            }
                            art = candidate;
                        }
                    }
                }
            }

            auto* cell = player.GetParentCell();
            auto* world = cell && cell->IsAttached() ? cell->GetbhkWorld() : nullptr;
            if (!LiveCampRef(art) || !art->Is3DLoaded() || !world || player.GetWorldspace() != art->GetWorldspace() ||
                (cell->IsInteriorCell() && art->GetParentCell() != cell)) {
                return refuse("space_unavailable");
            }
            const auto mat = BedPose(art);
            const auto pose = Mapper::BedRestPlacement(mat, kind, choice);
            const RE::NiPoint3 center{ pose.x, pose.y, *pose.support_z };
            RE::NiPoint3 eye{}, direction{};
            player.GetEyeVector(eye, direction, false);
            // Both the approach from the player and the vanilla front entry
            // stay clear at body height. The latter remains on the mat.
            const auto front = Mapper::AheadOf(pose.x, pose.y, pose.angle_z, 64.0f * mat.scale);
            const RE::NiPoint3 chest{center.x, center.y, center.z + 30.0f};
            const RE::NiPoint3 entry{front.x, front.y, chest.z};
            if (!(player.GetPosition().GetDistance(center) <= 160.0f) ||
                !CampSightClear(*world, eye, entry, &player, art) ||
                !CampSightClear(*world, entry, chest, &player, art)) {
                return refuse("blocked_approach");
            }
            if (!BedRest::Start(player, bed, *tent, *art, pose, choice, std::move(carried_camera))) {
                refuse("player_busy");
            } else {
                spdlog::info("CAMP bed pose surface bed={:08X} art={:08X} family={} mat_z={:.2f} anchor_z={:.2f}",
                    bed.GetFormID(), art->GetFormID(), Mapper::ToString(kind), *mat.support_z, *pose.support_z);
            }
        }

        struct SpectralAimRead
        {
            const char* verdict = "not_ready";
            RE::FormID native = 0;
            float camera_eye = -1.0f;
            float reach = -1.0f;
        };

        std::optional<SpectralAim> FindSpectralAim(RE::PlayerCharacter* player, const SpectralBedSight& sight, RE::FormID claimed = 0,
            SpectralAimRead* reading = nullptr)
        {
            const auto refuse = [reading](const char* reason) -> std::optional<SpectralAim> {
                if (reading) {
                    reading->verdict = reason;
                }
                return std::nullopt;
            };
            if (!player || player->IsDead() || player->IsInMidair()) {
                return refuse("actor_unavailable");
            }
            const auto* state = player->AsActorState();
            if (!state || state->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal || state->IsSwimming()) {
                return std::nullopt;
            }
            const auto& camp = ConjuredOf(Mapper::ConjuredShelter::Maior);
            auto* shell = LoadOwnedRef(camp.tent_ref, camp.tent);
            auto* cell = player->GetParentCell();
            if (!camp.ready || !LiveCampRef(shell) || !cell || cell->IsInteriorCell() || !cell->IsAttached() ||
                shell->GetWorldspace() != player->GetWorldspace()) {
                return std::nullopt;
            }
            const auto* shell_root = shell->Get3D();
            const auto* crosshair = RE::CrosshairPickData::GetSingleton();
            auto* world = cell->GetbhkWorld();
            if (!shell_root || !crosshair || !world || !camp.placed_at) {
                return std::nullopt;
            }
            const float now = HoursPassed();
            if (!std::isfinite(now) || Mapper::ConjuredShelterExpired(Mapper::ConjuredShelter::Maior,
                camp.placed_at->value, now, Config::Get().Mapper())) {
                return std::nullopt;
            }
            const auto native = crosshair->GetActiveTarget().get();
            const auto native_id = native ? native->GetFormID() : 0;
            if (reading) {
                reading->native = native_id;
            }
            if (!Mapper::SpectralAimCanReplace(native_id, player->GetFormID(), shell->GetFormID()) &&
                !(claimed && native_id == claimed)) {
                return refuse("native_target");
            }
            const auto& shell_pose = shell_root->world;
            if (!Mapper::IsInsideSpectralCanopy(Coordinates(shell_pose.rotate.Transpose() *
                    (player->GetPosition() - shell_pose.translate)))) {
                return refuse("outside_canopy");
            }
            using namespace RE::literals;
            const float reach = "fActivatePickLength:Interface"_ini.value_or(180.0f);
            RE::NiPoint3 eye{}, eye_dir{};
            player->GetEyeVector(eye, eye_dir, false);
            const float camera_offset = eye.GetDistance(sight.origin);
            if (reading) {
                reading->reach = reach;
                reading->camera_eye = camera_offset;
            }
            const float length = sight.direction.Length();
            if (!(reach > 0.0f && std::isfinite(reach) && std::isfinite(camera_offset) &&
                length > 0.0f && std::isfinite(length))) {
                return std::nullopt;
            }
            const auto direction = sight.direction / length;
            float best = reach + camera_offset;
            bool hit_volume = false;
            std::optional<SpectralAim> found;
            for (std::size_t slot = 0; slot < 4; ++slot) {
                const auto pair = GreaterBedPair(camp, slot);
                if (!LiveCampRef(pair.art) || !LiveCampRef(pair.marker) ||
                    pair.art->IsActivationBlocked() || pair.marker->IsActivationBlocked() ||
                    pair.art->GetWorldspace() != player->GetWorldspace()) {
                    continue;
                }
                const auto* art = pair.art->Get3D();
                if (!art || art->world.scale < 0.99f || art->world.scale > 1.01f) {
                    continue;
                }
                const auto to_local = art->world.rotate.Transpose();
                const auto t = Mapper::SpectralBedAimDistance(Coordinates(to_local * (sight.origin - art->world.translate)),
                    Coordinates(to_local * direction), best);
                hit_volume |= t.has_value();
                if (t && eye.GetDistance(sight.origin + direction * *t) <= reach) {
                    found = SpectralAim{ pair, slot };
                    best = *t;
                }
            }
            if (!found) {
                return refuse(hit_volume ? "eye_reach" : "camera_miss");
            }
            if (!CampSightClear(*world, sight.origin, sight.origin + direction * best, player, found->pair.art)) {
                return refuse("occluded");
            }
            return found;
        }
    }

    const char* SpectralBedPrompt(RE::PlayerCharacter* player, const SpectralBedSight& sight)
    {
        const auto aim = FindSpectralAim(player, sight);
        return aim ? (aim->slot == 0 ? "YOUR CONJURED BEDROLL" : "CONJURED BEDROLL") : nullptr;
    }

    bool IsOwnPhysicalBed(RE::FormID marker)
    {
        auto* bed = marker ? RE::TESForm::LookupByID<RE::TESObjectREFR>(marker) : nullptr;
        return LiveCampRef(bed) && IsPlayerBedBase(bed->GetBaseObject()) && BedCamp(bed);
    }

    bool QueueBedRestMenu()
    {
        const auto menu = BedRest::ActiveMenu();
        auto* ui = RE::UI::GetSingleton();
        const auto* controls = RE::ControlMap::GetSingleton();
        const auto* tasks = SKSE::GetTaskInterface();
        if (!ui || ui->GameIsPaused() || !controls || !controls->IsActivateControlsEnabled() || !tasks) {
            return false;
        }
        if (!menu) {
            // A sleep mod can consume Activate at the input handler before
            // TESFurniture::Activate. Only claim the occupied bed or its art.
            const auto use = ObservePlayerFurniture(RE::PlayerCharacter::GetSingleton());
            if (!use.exact || use.state != RE::SIT_SLEEP_STATE::kIsSleeping) {
                return false;
            }
            const auto* crosshair = RE::CrosshairPickData::GetSingleton();
            const auto target = crosshair ? crosshair->GetActiveTarget().get() : RE::NiPointer<RE::TESObjectREFR>{};
            auto* bed = RE::TESForm::LookupByID<RE::TESObjectREFR>(use.exact);
            if (!LiveCampRef(target.get()) || !IsOwnPlayerBed(bed)) {
                return false;
            }
            if (target.get() != bed) {
                if (ConjuredBedRole(bed) == 1) {
                    const auto pair = GreaterBedPair(ConjuredOf(Mapper::ConjuredShelter::Maior), 0);
                    if (pair.marker != bed || pair.art != target.get()) {
                        return false;
                    }
                } else {
                    const auto* base = target->GetBaseObject();
                    if (!base || !F().bed_art_bases.contains(base->GetFormID())) {
                        return false;
                    }
                    const char* route = "occupied_bed";
                    if (ResolvePhysicalBed(target.get(), route) != bed) {
                        return false;
                    }
                }
            }
            const auto handle = bed->CreateRefHandle();
            tasks->AddTask([handle]() {
                const auto ref = handle.get();
                const auto use = ObservePlayerFurniture(RE::PlayerCharacter::GetSingleton());
                if (ref && use.exact == ref->GetFormID() && use.state == RE::SIT_SLEEP_STATE::kIsSleeping) {
                    OpenCampMenu(Mapper::CampMenu::Bed, handle);
                }
            });
            return true;
        }
        const auto [marker, kind] = *menu;
        if (g_bed_rest_menu != marker) {
            g_bed_rest_menu = marker;
            tasks->AddTask([marker, kind]() {
                struct RestMenu final : RE::IMessageBoxCallback
                {
                    RestMenu(RE::FormID id, Mapper::CampMenu menu) : marker(id), kind(menu) {}
                    RE::FormID marker;
                    Mapper::CampMenu kind;
                    void Run(std::uint8_t button) override
                    {
                        if (const auto* tasks = SKSE::GetTaskInterface()) {
                            tasks->AddTask([id = marker, choice = Mapper::CampMenuChoiceFromButton(kind, button)]() {
                                if (g_bed_rest_menu == id) {
                                    g_bed_rest_menu = 0;
                                    BedRest::Choose(id, choice);
                                }
                            });
                        }
                    }
                };
                const auto active = BedRest::ActiveMenu();
                if (!active || active->marker != marker || active->kind != kind || g_bed_rest_menu != marker ||
                    !QueueCampMenu("Resting on your bedroll.", kind,
                        RE::BSTSmartPointer<RE::IMessageBoxCallback>{ new RestMenu(marker, kind) })) {
                    if (g_bed_rest_menu == marker) {
                        g_bed_rest_menu = 0;
                    }
                }
            });
        }
        return true;
    }

    bool QueueSpectralBedActivation(RE::PlayerCharacter* player, const SpectralBedSight& sight)
    {
        const auto* tasks = SKSE::GetTaskInterface();
        SpectralAimRead reading;
        const auto aim = tasks ? FindSpectralAim(player, sight, 0, &reading) : std::nullopt;
        if (!aim) {
            spdlog::info("MAGIC spectral bed press verdict={} native={:08X} camera_eye={:.1f} reach={:.1f}",
                reading.verdict, reading.native, reading.camera_eye, reading.reach);
            return false;
        }
        const auto art = aim->pair.art->CreateRefHandle();
        const auto marker = aim->pair.marker->CreateRefHandle();
        tasks->AddTask([art, marker, sight]() {
            auto* actor = RE::PlayerCharacter::GetSingleton();
            const auto* map = RE::ControlMap::GetSingleton();
            auto* ui = RE::UI::GetSingleton();
            if (!map || !map->IsActivateControlsEnabled() || !ui || ui->GameIsPaused()) {
                return;
            }
            const auto claimed = art.get();
            const auto claimed_marker = marker.get();
            const auto visible = claimed && claimed_marker ? FindSpectralAim(actor, sight, claimed->GetFormID()) : std::nullopt;
            if (visible && visible->pair.art == claimed.get() && visible->pair.marker == claimed_marker.get()) {
                const bool accepted = visible->pair.art->ActivateRef(actor, 0, nullptr, 0, false);
                spdlog::info("MAGIC spectral bed assist art={:08X} marker={:08X} slot={} activated={}",
                    visible->pair.art->GetFormID(), visible->pair.marker->GetFormID(), visible->slot, accepted);
            } else {
                spdlog::info("MAGIC spectral bed press verdict=changed_before_dispatch");
            }
        });
        return true;
    }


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
            if (Wardrobe::IsArt(base)) {
                const auto handle = a_event->objectActivated->CreateRefHandle();
                if (const auto* tasks = SKSE::GetTaskInterface()) {
                    tasks->AddTask([handle]() {
                        const auto ref = handle.get();
                        const auto action = ref ? Wardrobe::ReadAction(*ref) : std::nullopt;
                        if (!action) {
                            return;
                        }
                        class ClothesRackCallback final : public RE::IMessageBoxCallback
                        {
                        public:
                            ClothesRackCallback(RE::ObjectRefHandle rack, Wardrobe::Action choice) : rack_(rack), choice_(choice) {}
                            void Run(std::uint8_t button) override
                            {
                                const auto* tasks = SKSE::GetTaskInterface();
                                if (button == 0 && tasks) {
                                    tasks->AddTask([handle = rack_, choice = choice_]() {
                                        if (const auto rack = handle.get()) {
                                            Wardrobe::Use(*rack, choice);
                                        }
                                    });
                                }
                            }

                        private:
                            RE::ObjectRefHandle rack_;
                            Wardrobe::Action choice_;
                        };
                        RE::BSTSmartPointer<RE::IMessageBoxCallback> callback(new ClothesRackCallback(handle, *action));
                        QueueBox("Clothes Rack",
                            { *action == Wardrobe::Action::Hang ? "Hang warm gear" : "Collect and dress", "Leave" }, callback);
                    });
                }
                return RE::BSEventNotifyControl::kContinue;
            }
            if (IsOurFire(base)) {
                // Fase 12 A (D239): our fire opens its own menu.
                const RE::ObjectRefHandle fire = a_event->objectActivated->CreateRefHandle();
                if (const auto* tasks = SKSE::GetTaskInterface()) {
                    tasks->AddTask([fire]() { OpenFireMenu(fire); });
                }
                return RE::BSEventNotifyControl::kContinue;
            }
            // Fase 12 F (D350): the Codex bedroll and table hand the activation
            // to the bed or the station under them.
            if (base && (forms.bed_art_bases.contains(base->GetFormID()) || forms.table_art_bases.contains(base->GetFormID()))) {
                const bool bed = forms.bed_art_bases.contains(base->GetFormID());
                const RE::ObjectRefHandle art = a_event->objectActivated->CreateRefHandle();
                if (const auto* tasks = SKSE::GetTaskInterface()) {
                    tasks->AddTask([art, bed]() {
                        const auto ref = art.get();
                        auto* player = RE::PlayerCharacter::GetSingleton();
                        if (!LiveCampRef(ref.get()) || !player) {
                            return;
                        }
                        const auto& f = F();
                        if (!bed) {
                            auto* bench = BenchForAlchemyArt(ref.get());
                            const bool ok = bench && bench->ActivateRef(player, 0, nullptr, 0, false);
                            spdlog::info("CAMP art activate kind=table art={:08X} under={:08X} activated={:d}", ref->GetFormID(),
                                bench ? bench->GetFormID() : 0, ok);
                            return;
                        }
                        RE::TESObjectREFR* under = nullptr;
                        const char* route = "no_match";
                        if (ref->GetBaseObject() == f.conjured_art_bed) {
                            route = "conjured";
                            const auto& greater = ConjuredOf(Mapper::ConjuredShelter::Maior);
                            for (std::size_t i = 0; i < 4; ++i) {
                                const auto pair = GreaterBedPair(greater, i);
                                if (pair.art == ref.get()) {
                                    under = pair.marker;
                                    break;
                                }
                            }
                        } else {
                            under = ResolvePhysicalBed(ref.get(), route);
                        }
                        const bool ok = LiveCampRef(under) && under->ActivateRef(player, 0, nullptr, 0, false);
                        spdlog::info("CAMP art activate kind=bed art={:08X} under={:08X} activated={:d} route={}",
                            ref->GetFormID(), under ? under->GetFormID() : 0, ok, route);
                    });
                }
                return RE::BSEventNotifyControl::kContinue;
            }
            if (!base || !forms.tent_activators.contains(base->GetFormID())) {
                return RE::BSEventNotifyControl::kContinue;
            }
            // Fase 12 D (D274): the tent has no menu any more - the player's
            // bedroll holds sleep, pack up and leave.
            if (Mapper::DecideCampActivation(Mapper::ActivatedPiece::Tent, true, false) == Mapper::CampActivation::TentNotice) {
                spdlog::info("CAMP tent activate ref={:08X} menu=none", a_event->objectActivated->GetFormID());
                if (const auto* tasks = SKSE::GetTaskInterface()) {
                    tasks->AddTask([]() { Notify("Your bedroll holds the camp: sleep or pack up there."); });
                }
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    // Fase 12 F (D350): an alchemy station loaded - its vanilla bench hidden
    // when the Codex table stands over it.
    class BenchLoadedSink final : public RE::BSTEventSink<RE::TESObjectLoadedEvent>
    {
    public:
        static BenchLoadedSink* GetSingleton()
        {
            static BenchLoadedSink sink;
            return &sink;
        }

        RE::BSEventNotifyControl ProcessEvent(const RE::TESObjectLoadedEvent* a_event, RE::BSTEventSource<RE::TESObjectLoadedEvent>*) override
        {
            const auto& forms = F();
            if (!a_event) {
                return RE::BSEventNotifyControl::kContinue;
            }
            auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_event->formID);
            const RE::TESBoundObject* base = ref ? ref->GetBaseObject() : nullptr;
            const bool is_bench = base && forms.alchemy_bases.contains(base->GetFormID());
            const bool is_art = base && forms.table_art_bases.contains(base->GetFormID());
            if (is_bench || is_art) {
                if (const auto* tasks = SKSE::GetTaskInterface()) {
                    const auto handle = ref->CreateRefHandle();
                    const bool loaded = a_event->loaded;
                    tasks->AddTask([handle, is_bench, loaded]() {
                        if (const auto object = handle.get()) {
                            if (is_bench) {
                                TrackAlchemyPair(object.get(), nullptr, loaded ? "bench_loaded" : "bench_unloaded");
                            } else {
                                TrackAlchemyPair(BenchForAlchemyArt(object.get()), object.get(), loaded ? "art_loaded" : "art_unloaded");
                            }
                        }
                    });
                }
            }
            if (!a_event->loaded) {
                return RE::BSEventNotifyControl::kContinue;
            }
            if (base && forms.tent_bases.contains(base->GetFormID())) {
                if (const auto* tasks = SKSE::GetTaskInterface()) {
                    const auto tent = ref->CreateRefHandle();
                    tasks->AddTask([tent]() { PlaceWardrobeForLoaded(tent.get().get()); });
                }
            }
            // Fase 12 F2 (D355): a barrier of ours loaded - its collision off, on the main thread.
            for (const Mapper::ConjuredShelter kind : { Mapper::ConjuredShelter::Menor, Mapper::ConjuredShelter::Maior }) {
                if (ref && ref == BarrierOf(kind)) {
                    if (const auto* tasks = SKSE::GetTaskInterface()) {
                        const RE::ObjectRefHandle handle = ref->CreateRefHandle();
                        tasks->AddTask([handle, kind]() { StripBarrierCollision(kind, handle.get().get(), "loaded"); });
                    }
                }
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
        Wardrobe::Resolve();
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
        // Fase 12 E (D276): the own model of each tent - a second base of the
        // same catalog line (breaking camp gives back the same kit).
        int own_tents = 0;
        for (const auto& entry : Mapper::CampCatalog()) {
            if (entry.kind != Mapper::CampPieceKind::Tent || entry.own_placed_local == 0) {
                continue;
            }
            auto* own = bound(entry.own_placed_local, LW_CAMP_PLUGIN_NAME);
            if (!own) {
                spdlog::warn("Camp: own model of {} ({:03X}) not found in {}.", entry.editor_id, entry.own_placed_local,
                    LW_CAMP_PLUGIN_NAME);
                continue;
            }
            forms.placed_by_local[entry.own_placed_local] = own;
            forms.placed_local_by_id[own->GetFormID()] = entry.own_placed_local;
            forms.tent_bases[own->GetFormID()] = { entry.grade, entry.material, Mapper::TentModel::Proprio };
            forms.tent_activators.insert(own->GetFormID());
            if (auto* ghost = entry.own_ghost_local ? bound(entry.own_ghost_local, LW_CORE_PLUGIN_NAME) : nullptr) {
                forms.own_ghost_by_local[entry.own_ghost_local] = ghost;
                forms.ghost_bases.insert(ghost->GetFormID());
            }
            ++own_tents;
        }
        spdlog::info("Camp: {} own tent models resolved, iModeloTenda={}.", own_tents, Config::Get().Mapper().modelo_tenda);
        forms.grounded_lined_tent = bound(LW_GROUNDED_LINED_ACTI, LW_CORE_PLUGIN_NAME);
        forms.grounded_lined_ghost = bound(LW_GROUNDED_LINED_GHOST, LW_CORE_PLUGIN_NAME);
        forms.grounded_lined_alchemy_ghost = bound(LW_GROUNDED_LINED_ALCHEMY_GHOST, LW_CORE_PLUGIN_NAME);
        if (forms.grounded_lined_alchemy_ghost) {
            forms.ghost_bases.insert(forms.grounded_lined_alchemy_ghost->GetFormID());
        }
        if (forms.grounded_lined_tent && forms.grounded_lined_ghost) {
            for (const auto& entry : Mapper::CampCatalog()) {
                if (entry.kind == Mapper::CampPieceKind::Tent && entry.grade == Mapper::ShelterGrade::Especial
                    && entry.material == Mapper::ShelterMaterial::Forrada) {
                    const auto id = forms.grounded_lined_tent->GetFormID();
                    forms.placed_local_by_id[id] = entry.own_placed_local; // same kit, including strike and pack ownership
                    forms.tent_bases[id] = { entry.grade, entry.material, Mapper::TentModel::Proprio };
                    forms.tent_activators.insert(id);
                    forms.ghost_bases.insert(forms.grounded_lined_ghost->GetFormID());
                    spdlog::info("Camp: grounded lined shell={:08X} ghost={:08X} legacy={:03X}", id,
                        forms.grounded_lined_ghost->GetFormID(), entry.own_placed_local);
                    break;
                }
            }
        } else {
            spdlog::warn("Camp: grounded lined tent or blueprint is missing from the Core");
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
            // Fase 12 F2 (D354, D355): the GLOBs of the further pieces.
            const bool maior = entry.kind == Mapper::ConjuredShelter::Maior;
            const std::uint32_t first = maior ? LW_GLOB_CONJURED_MAIOR_PIECE_FIRST : LW_GLOB_CONJURED_MENOR_PIECE_FIRST;
            const int count = maior ? LW_CONJURED_MAIOR_PIECES : LW_CONJURED_MENOR_PIECES;
            c.pieces.clear();
            for (int i = 0; i < count; ++i) {
                if (RE::TESGlobal* g = global(first + static_cast<std::uint32_t>(i))) {
                    c.pieces.push_back(g);
                }
            }
            c.ready = c.tent && c.placed_at && c.tent_ref && (entry.bed_local == 0 || (c.bed && c.bed_ref))
                && (!entry.campfire || c.fire_ref) && static_cast<int>(c.pieces.size()) == count;
            if (!c.ready) {
                ++conjured_missing;
                spdlog::warn("Camp: conjured {} (tent {:03X}) not resolved in {}.", Mapper::ToString(entry.kind),
                    entry.tent_local, LW_CORE_PLUGIN_NAME);
                continue;
            }
            forms.tent_bases[c.tent->GetFormID()] = { entry.grade, entry.material, Mapper::TentModel::Conjurado }; // D354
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
        forms.camp_bed_player = bound(LW_CAMP_BEDROLL_PLAYER, LW_CORE_PLUGIN_NAME);
        forms.lantern = bound(LW_CAMP_LANTERN, LW_CORE_PLUGIN_NAME);
        forms.lantern_light = bound(LW_CAMP_LANTERN_LIGHT, LW_CORE_PLUGIN_NAME);
        forms.cooking_stand = bound(LW_CAMP_COOKING_STAND, LW_CORE_PLUGIN_NAME); // D333
        spdlog::info("Camp: cooking_stand={}.", forms.cooking_stand != nullptr);
        spdlog::info("Camp: lantern={} light={}.", forms.lantern != nullptr, forms.lantern_light != nullptr);
        forms.camp_taught = handler->LookupForm<RE::TESGlobal>(LW_GLOB_CAMP_TAUGHT, LW_CORE_PLUGIN_NAME);
        spdlog::info("Camp: bedroll={} player_bedroll={} lesson={} tent activators={}.", forms.camp_bed != nullptr,
            forms.camp_bed_player != nullptr, forms.camp_taught != nullptr, forms.tent_activators.size());
        InstallBedHook();

        // Fase 12 F (D350): the invisible beds, the Codex art, the stations it stands over.
        forms.bed_marker = bound(LW_CAMP_BED_MARKER, LW_CORE_PLUGIN_NAME);
        forms.bed_marker_player = bound(LW_CAMP_BED_MARKER_PLAYER, LW_CORE_PLUGIN_NAME);
        for (RE::TESBoundObject* marker : { forms.bed_marker, forms.bed_marker_player }) {
            if (marker) {
                forms.marker_bases.insert(marker->GetFormID());
            }
        }
        const std::uint32_t bed_arts[8] = { LW_CAMP_ART_BED_WAXED_PLAYER, LW_CAMP_ART_BED_WAXED, LW_CAMP_ART_BED_WAXED_SMALL_PLAYER,
            LW_CAMP_ART_BED_WAXED_SMALL, LW_CAMP_ART_BED_FUR_PLAYER, LW_CAMP_ART_BED_FUR, LW_CAMP_ART_BED_FUR_SMALL_PLAYER,
            LW_CAMP_ART_BED_FUR_SMALL };
        for (std::size_t i = 0; i < forms.bed_art.size(); ++i) {
            forms.bed_art[i] = bound(bed_arts[i], LW_CORE_PLUGIN_NAME);
            if (forms.bed_art[i]) {
                forms.bed_art_bases.insert(forms.bed_art[i]->GetFormID());
                forms.art_bases.insert(forms.bed_art[i]->GetFormID());
            }
        }
        forms.table_art_waxed = bound(LW_CAMP_ART_TABLE_WAXED, LW_CORE_PLUGIN_NAME);
        forms.table_art_fur = bound(LW_CAMP_ART_TABLE_FUR, LW_CORE_PLUGIN_NAME);
        forms.clutter_waxed = bound(LW_CAMP_CLUTTER_WAXED, LW_CORE_PLUGIN_NAME);
        forms.clutter_fur = bound(LW_CAMP_CLUTTER_FUR, LW_CORE_PLUGIN_NAME);
        for (RE::TESBoundObject* table : { forms.table_art_waxed, forms.table_art_fur }) {
            if (table) {
                forms.table_art_bases.insert(table->GetFormID());
                forms.art_bases.insert(table->GetFormID());
            }
        }
        for (RE::TESBoundObject* clutter : { forms.clutter_waxed, forms.clutter_fur }) {
            if (clutter) {
                forms.art_bases.insert(clutter->GetFormID());
            }
        }
        for (const auto& entry : Mapper::CampCatalog()) {
            if (entry.kind == Mapper::CampPieceKind::Station && entry.station == Mapper::StationKind::Alchemy) {
                if (const auto it = forms.placed_by_local.find(entry.placed_local); it != forms.placed_by_local.end() && it->second) {
                    forms.alchemy_bases.insert(it->second->GetFormID());
                }
            }
        }
        // Fase 12 F2 (D354): the ethereal bedroll and table route as the D350
        // art - never in art_bases, so breaking camp leaves a conjured shelter
        // alone - to the conjured bed (a marker) and the own station (a bench
        // culled under its table). D355: the two vanilla barriers.
        constexpr RE::FormID kEyeBarrierSmall = 0x10F817; // MGEyeBarrierSmall
        constexpr RE::FormID kEyeBarrierLarge = 0x10F818; // MGEyeBarrierLarge
        forms.conjured_art_bed = bound(LW_CONJURED_ART_BED, LW_CORE_PLUGIN_NAME);
        forms.snow_probe = bound(LW_SNOW_PROBE_STAT, LW_CORE_PLUGIN_NAME);
        forms.snow_probe_ref = handler->LookupForm<RE::TESGlobal>(LW_SNOW_PROBE_GLOB, LW_CORE_PLUGIN_NAME);
        forms.conjured_art_table = bound(LW_CONJURED_ART_TABLE, LW_CORE_PLUGIN_NAME);
        forms.conjured_station = bound(LW_CONJURED_STATION_ALCHEMY, LW_CORE_PLUGIN_NAME);
        if (forms.conjured_art_bed) {
            forms.bed_art_bases.insert(forms.conjured_art_bed->GetFormID());
        }
        if (forms.conjured_art_table) {
            forms.table_art_bases.insert(forms.conjured_art_table->GetFormID());
        }
        if (forms.conjured_station) {
            forms.alchemy_bases.insert(forms.conjured_station->GetFormID());
        }
        if (RE::TESBoundObject* cbed = forms.conjured[static_cast<std::size_t>(Mapper::ConjuredShelter::Maior)].bed) {
            forms.marker_bases.insert(cbed->GetFormID());
        }
        forms.barrier[0] = bound(kEyeBarrierSmall, "Skyrim.esm");
        forms.barrier[1] = bound(kEyeBarrierLarge, "Skyrim.esm");
        spdlog::info("Camp: conjured art bed={} table={} station={} barriers={}/{}.", forms.conjured_art_bed != nullptr,
            forms.conjured_art_table != nullptr, forms.conjured_station != nullptr, forms.barrier[0] != nullptr,
            forms.barrier[1] != nullptr);
        spdlog::info("Camp: bed markers={} bed art={} table art={} clutter={} alchemy stations={}.", forms.marker_bases.size(),
            forms.bed_art_bases.size(), forms.table_art_bases.size(),
            (forms.clutter_waxed ? 1 : 0) + (forms.clutter_fur ? 1 : 0), forms.alchemy_bases.size());

        // Fase 12 A (D238): our fire's two bases and its slots.
        forms.fire_unlit = bound(LW_CAMPFIRE_UNLIT, LW_CORE_PLUGIN_NAME);
        forms.fire_lit = bound(LW_CAMPFIRE_LIT, LW_CORE_PLUGIN_NAME);
        int fire_slots = 0;
        for (std::size_t i = 0; i < forms.fire_slots.size(); ++i) {
            auto& s = forms.fire_slots[i];
            const auto global = [handler](std::uint32_t local) {
                return handler->LookupForm<RE::TESGlobal>(local, LW_CORE_PLUGIN_NAME);
            };
            const auto first = static_cast<std::uint32_t>(LW_GLOB_CAMPFIRE_FIRST + 3 * i);
            s.unlit = global(first);
            s.lit = global(first + 1);
            s.since = global(first + 2);
            if (s.unlit && s.lit && s.since) {
                ++fire_slots;
            }
        }
        forms.fires_ready = forms.fire_unlit && forms.fire_lit && fire_slots == static_cast<int>(forms.fire_slots.size());
        spdlog::info("Camp: campfire unlit={} lit={} slots={}/{} - {}.", forms.fire_unlit != nullptr, forms.fire_lit != nullptr,
            fire_slots, forms.fire_slots.size(), forms.fires_ready ? "ready" : "DISABLED");

        if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
            events->AddEventSink<RE::TESSpellCastEvent>(SpellCastSink::GetSingleton());
            events->AddEventSink<RE::TESEquipEvent>(KitEquipSink::GetSingleton());
            events->AddEventSink<RE::TESActivateEvent>(TentActivateSink::GetSingleton());
            events->AddEventSink<RE::TESContainerChangedEvent>(KitArrivedSink::GetSingleton());
            events->AddEventSink<RE::TESObjectLoadedEvent>(BenchLoadedSink::GetSingleton()); // D350
            spdlog::info("Camp: TESSpellCastEvent, TESEquipEvent, TESActivateEvent and TESContainerChangedEvent sinks registered.");
        }

        // Fase 10G (D155): the blueprint's ghosts and colors.
        const std::pair<Mapper::ShelterGrade, std::uint32_t> tents[] = {
            { Mapper::ShelterGrade::Improvisada, LW_GHOST_TENT_IMPROVISADA },
            { Mapper::ShelterGrade::Basica, LW_GHOST_TENT_BASICA },
            { Mapper::ShelterGrade::Avancada, LW_GHOST_TENT_AVANCADA },
            { Mapper::ShelterGrade::Especial, LW_GHOST_TENT_ESPECIAL },
        };
        const std::pair<Mapper::StationKind, std::uint32_t> stations[] = {
            { Mapper::StationKind::Alchemy, LW_GHOST_STATION_ALCHEMY },
            { Mapper::StationKind::Cooking, LW_GHOST_STATION_COOKING },
            { Mapper::StationKind::Tanning, LW_GHOST_STATION_TANNING },
            { Mapper::StationKind::Grindstone, LW_GHOST_STATION_GRINDSTONE },
            { Mapper::StationKind::Workbench, LW_GHOST_STATION_WORKBENCH },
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
        forms.ghost_lined_bed = bound(LW_GHOST_LINED_BED, LW_CORE_PLUGIN_NAME);
        if (forms.ghost_lined_bed) {
            forms.ghost_bases.insert(forms.ghost_lined_bed->GetFormID());
            ++ghosts;
        }
        forms.resized_bed_ghosts = {
            bound(LW_GHOST_RESIZED_BED_FUR_SMALL, LW_CORE_PLUGIN_NAME),
            bound(LW_GHOST_RESIZED_BED_WAXED, LW_CORE_PLUGIN_NAME),
            bound(LW_GHOST_RESIZED_BED_WAXED_SMALL, LW_CORE_PLUGIN_NAME)
        };
        forms.resized_waxed_alchemy_ghost = bound(LW_GHOST_RESIZED_TABLE_WAXED, LW_CORE_PLUGIN_NAME);
        for (auto* base : forms.resized_bed_ghosts) {
            if (base) {
                forms.ghost_bases.insert(base->GetFormID());
            }
        }
        if (forms.resized_waxed_alchemy_ghost) {
            forms.ghost_bases.insert(forms.resized_waxed_alchemy_ghost->GetFormID());
        }
        forms.lined_foundation = bound(LW_LINED_FOUNDATION, LW_CORE_PLUGIN_NAME);
        if (auto* legacy_ghost = bound(LW_GHOST_LINED_FOUNDATION, LW_CORE_PLUGIN_NAME)) {
            forms.ghost_bases.insert(legacy_ghost->GetFormID()); // sweep old previews on load
        }
        forms.shader_valid = handler->LookupForm<RE::TESEffectShader>(kGhostShaderValid, "Skyrim.esm");
        forms.shader_invalid = handler->LookupForm<RE::TESEffectShader>(kGhostShaderInvalid, "Skyrim.esm");
        forms.ghosts_ready = ghosts == 11 && forms.shader_valid && forms.shader_invalid;
        spdlog::info("Camp: blueprint {} of 11 ghosts, shaders valid={} invalid={} - {}.", ghosts,
            forms.shader_valid != nullptr, forms.shader_invalid != nullptr, forms.ghosts_ready ? "ready" : "DISABLED");
        if (auto* ui = RE::UI::GetSingleton()) {
            ui->AddEventSink<RE::MenuOpenCloseEvent>(&g_menu_sink);
            spdlog::info("Camp: MenuOpenCloseEvent sink registered.");
        }
    }

    void OnGameLoaded(const char* reason)
    {
        g_bed_menu = 0;
        g_bed_pass = 0;
        g_logged_native_bed = 0;
        g_bed_rest_menu = 0;
        g_last_player_furniture = 0;
        BedRest::Load();
        Wardrobe::OnLoad();
        for (auto& conjured : F().conjured) {
            conjured.expiry_deferred = false;
            conjured.rollback_pending = false;
        }
        auto& forms = F();
        g_pending_benches.clear();
        g_scan_saved_furnishings = true;
        ClearLegacySnowProbe("load");
        Magic::ReconcileShelterEffects(reason);
        auto& greater = ConjuredOf(Mapper::ConjuredShelter::Maior);
        greater.bed_load = {};
        if (greater.ready && greater.pieces.size() > 1) {
            NameConjuredPlayerBed(LoadRef(greater.pieces[1]));
            NameConjuredPlayerBed(LoadRef(greater.bed_ref));
        }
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
        // Conserto rodada 10 C (D348): a campfire kit in the pack goes back
        // to what its recipe cost; the wheel builds campfires from firewood.
        if (const auto kit_it = forms.kit_by_local.find(LW_CAMPFIRE_KIT); kit_it != forms.kit_by_local.end() && kit_it->second) {
            RE::TESBoundObject* kit = kit_it->second;
            const auto counts = player->GetInventoryCounts([kit](RE::TESBoundObject& object) { return &object == kit; });
            const auto found = counts.find(kit);
            const int kits = found == counts.end() ? 0 : found->second;
            if (kits > 0) {
                const Mapper::CampfireKitRefund refund = Mapper::RefundCampfireKits(kits);
                auto* handler = RE::TESDataHandler::GetSingleton();
                auto* strips = handler ? handler->LookupForm<RE::TESObjectMISC>(0x0800E4, "Skyrim.esm") : nullptr; // LeatherStrips
                player->RemoveItem(kit, kits, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                if (forms.firewood && refund.firewood > 0) {
                    player->AddObjectToContainer(forms.firewood, nullptr, refund.firewood, nullptr);
                }
                if (strips && refund.leather_strips > 0) {
                    player->AddObjectToContainer(strips, nullptr, refund.leather_strips, nullptr);
                }
                RE::SendHUDMessage::ShowHUDMessage("Your campfire kits are back as firewood and leather strips. Build campfires from firewood on the camp wheel.");
                spdlog::info("CAMP kit_refund kits={} firewood={} leather_strips={} strips_resolved={:d} ({})", kits, refund.firewood,
                    refund.leather_strips, strips != nullptr, reason);
            }
        }
        // Conserto rodada 9 A (D307): what each fire slot holds right after a
        // load, so a glow with no fire (rodada 9, after a death) can be read
        // against the refs the save carried.
        if (forms.fires_ready) {
            for (int i = 0; i < static_cast<int>(forms.fire_slots.size()); ++i) {
                const auto& s = forms.fire_slots[static_cast<std::size_t>(i)];
                RE::TESObjectREFR* unlit = LoadRef(s.unlit);
                RE::TESObjectREFR* lit = LoadRef(s.lit);
                if (!unlit && !lit) {
                    continue;
                }
                spdlog::info("CAMP campfire on_load slot={} unlit={:08X} unlit_disabled={:d} lit={:08X} lit_disabled={:d} lit_3d={:d} since_hours={:.3f} ({})",
                    i, unlit ? unlit->GetFormID() : 0, unlit && unlit->IsDisabled(), lit ? lit->GetFormID() : 0,
                    lit && lit->IsDisabled(), lit && lit->Get3D() != nullptr, s.since ? s.since->value : 0.0f, reason);
            }
        }
    }

    namespace
    {
        // Fase 12 E (D279): the comparison row the author looks at - each size
        // of tent (makeshift, small, medium, large) in four columns: the
        // Nordic tent and the own one, encerada, then forrada; every tent
        // opens toward the player and carries its bedrolls, table and
        // lantern where the camp would put them. Plain STATs and vanilla
        // furniture, never ours: the camp does not see them. fileira/N/limpar
        // (and every new montar) removes what the probe created within 60 m.
        // Fase 12 F2 (D358): the fifth row, 47 m ahead - the lesser and the
        // greater conjured shelter as the spell lays them (LayoutConjured):
        // the shell, the bedroll and table art, the barrier; no invisible bed
        // and no station, so the camp sees nothing of ours.
        int ProbeConjuredRow(RE::PlayerCharacter* player, const RE::NiPoint3& p, float h, float camp)
        {
            auto& forms = F();
            const auto& mapper = Config::Get().Mapper();
            const float fx = std::sin(h), fy = std::cos(h), rx = std::cos(h), ry = -std::sin(h);
            int placed = 0;
            for (const Mapper::ConjuredShelter kind : { Mapper::ConjuredShelter::Menor, Mapper::ConjuredShelter::Maior }) {
                const auto& c = ConjuredOf(kind);
                if (!c.entry) {
                    continue;
                }
                const float lateral = (kind == Mapper::ConjuredShelter::Menor ? -5.5f : 5.5f) * Mapper::kUnitsPerMeter;
                const float ahead = 47.0f * Mapper::kUnitsPerMeter;
                Mapper::SiteAnchor anchor;
                anchor.x = p.x + rx * lateral + fx * ahead;
                anchor.y = p.y + ry * lateral + fy * ahead;
                anchor.heading = camp;
                const Mapper::Shelter shelter{ c.entry->grade, c.entry->material, Mapper::TentModel::Conjurado };
                const Mapper::ConjuredLayout lay = Mapper::LayoutConjured(anchor, shelter, false, mapper);
                int pieces = 0;
                const auto put = [&](RE::TESBoundObject* b, const Mapper::LaidPiece& at, float lift) -> RE::TESObjectREFR* {
                    RE::TESObjectREFR* r = PlaceAt(player, b, at, false, lift);
                    if (r) {
                        forms.probe_refs.push_back(r->CreateRefHandle());
                        ++pieces;
                    }
                    return r;
                };
                RE::TESObjectREFR* shell = put(c.tent, lay.shell, 0.0f);
                if (shell && lay.shell.scale != 1.0f) {
                    shell->SetScale(lay.shell.scale);
                }
                for (const auto& art : lay.bed_art) {
                    put(forms.conjured_art_bed, art, lay.bed_art_lift_units);
                }
                if (lay.table_art) {
                    put(forms.conjured_art_table, lay.table_art.value(), lay.table_lift_units);
                }
                RE::TESObjectREFR* barrier = put(forms.barrier[lay.barrier_mesh == Mapper::BarrierMesh::Large ? 1 : 0], lay.barrier,
                    lay.barrier_lift_units);
                if (barrier) {
                    barrier->SetScale(lay.barrier.scale);
                    forms.probe_barriers.push_back({ barrier->CreateRefHandle(), nullptr });
                }
                placed += shell ? 1 : 0;
                spdlog::info("CAMP probe conjured kind={} base={:08X} ref={:08X} scale={:.2f} bed_art={} table={:d} barrier={:08X} mesh={} barrier_scale={:.3f} pieces={} at=({:.0f},{:.0f})",
                    Mapper::ToString(kind), c.tent ? c.tent->GetFormID() : 0, shell ? shell->GetFormID() : 0, lay.shell.scale,
                    lay.bed_art.size(), lay.table_art.has_value(), barrier ? barrier->GetFormID() : 0, Mapper::ToString(lay.barrier_mesh),
                    lay.barrier.scale, pieces, anchor.x, anchor.y);
            }
            return placed;
        }

        void ProbeRow(RE::PlayerCharacter* player, bool mount)
        {
            auto* handler = RE::TESDataHandler::GetSingleton();
            if (!player || !handler) {
                return;
            }
            const auto in = [handler](RE::FormID local, std::string_view plugin) -> RE::TESBoundObject* {
                auto* form = handler->LookupForm(local, plugin);
                return form ? form->As<RE::TESBoundObject>() : nullptr;
            };
            RE::TESBoundObject* bed = in(0x036ED3, "Skyrim.esm");     // Bedroll01 furniture
            RE::TESBoundObject* lantern = in(0x02D847, "Skyrim.esm"); // CandleLanternwithCandle01
            RE::TESBoundObject* light = in(0x088238, "Skyrim.esm");   // DefaultCandleLight01NS
            RE::TESBoundObject* table = in(LW_GHOST_STATION_ALCHEMY, LW_CORE_PLUGIN_NAME);
            RE::TESBoundObject* norp = in(LW_GHOST_TENT_IMPROVISADA, LW_CORE_PLUGIN_NAME);
            RE::TESBoundObject* norg[2] = { in(LW_PROBE_TENT_NORG_ENCERADA, LW_CORE_PLUGIN_NAME),
                in(LW_PROBE_TENT_NORG_FORRADA, LW_CORE_PLUGIN_NAME) };
            struct Size
            {
                Mapper::ShelterGrade grade;
                float scale;
                int beds;
                RE::FormID own[2];
            };
            const Size sizes[] = {
                { Mapper::ShelterGrade::Improvisada, 1.0f, 1,
                    { LW_TENT_MODEL_ART_ENCERADA_DESCARTAVEL, LW_TENT_MODEL_ART_FORRADA_DESCARTAVEL } },
                { Mapper::ShelterGrade::Basica, 1.0f, 1, { LW_TENT_MODEL_ART_ENCERADA_PEQUENA, LW_TENT_MODEL_ART_FORRADA_PEQUENA } },
                { Mapper::ShelterGrade::Avancada, 1.3f, 2, { LW_TENT_MODEL_ART_ENCERADA_MEDIA, LW_TENT_MODEL_ART_FORRADA_MEDIA } },
                { Mapper::ShelterGrade::Especial, 1.5f, 4, { LW_TENT_MODEL_ART_ENCERADA_GRANDE, LW_TENT_MODEL_ART_FORRADA_GRANDE } },
            };
            std::unordered_set<RE::FormID> bases;
            for (RE::TESBoundObject* b : { bed, lantern, light, table, norp, norg[0], norg[1] }) {
                if (b) {
                    bases.insert(b->GetFormID());
                }
            }
            for (const auto& sz : sizes) {
                for (const RE::FormID local : sz.own) {
                    if (RE::TESBoundObject* b = in(local, LW_CORE_PLUGIN_NAME)) {
                        bases.insert(b->GetFormID());
                    }
                }
            }
            std::vector<RE::TESObjectREFR*> old;
            if (auto* tes = RE::TES::GetSingleton()) {
                tes->ForEachReferenceInRange(player, 60.0f * Mapper::kUnitsPerMeter, [&](RE::TESObjectREFR* ref) {
                    const RE::TESBoundObject* b = ref ? ref->GetBaseObject() : nullptr;
                    if (b && bases.contains(b->GetFormID()) && ref->GetFormID() >= 0xFF000000u && !ref->IsDisabled()) {
                        old.push_back(ref);
                    }
                    return RE::BSContainer::ForEachResult::kContinue;
                });
            }
            // D358: and what the last montar of this session laid by handle (the art and the conjured row).
            auto& forms = F();
            for (const auto& h : forms.probe_refs) {
                const auto r = h.get();
                if (r && !r->IsDisabled() && std::find(old.begin(), old.end(), r.get()) == old.end()) {
                    old.push_back(r.get());
                }
            }
            forms.probe_refs.clear();
            forms.probe_barriers.clear();
            for (RE::TESObjectREFR* ref : old) {
                ref->Disable();
                ref->SetDelete(true);
            }
            spdlog::info("CAMP probe row cleared={} bases={}", old.size(), bases.size());
            if (!mount) {
                return;
            }
            const float h = player->data.angle.z;
            const float camp = h + 3.14159265f; // every tent opens toward the player
            const RE::NiPoint3 p = player->GetPosition();
            const float fx = std::sin(h), fy = std::cos(h), rx = std::cos(h), ry = -std::sin(h);
            int placed = 0;
            for (int row = 0; row < 4; ++row) {
                const Size& sz = sizes[row];
                for (int col = 0; col < 4; ++col) {
                    const bool own = col % 2 == 1;
                    const int mat = col / 2; // 0 encerada, 1 forrada
                    const Mapper::TentModel model = own ? Mapper::TentModel::Proprio : Mapper::TentModel::Atual;
                    RE::TESBoundObject* base = own ? in(sz.own[mat], LW_CORE_PLUGIN_NAME) : (row == 0 ? norp : norg[mat]);
                    const float lateral = (static_cast<float>(col) - 1.5f) * 11.0f * Mapper::kUnitsPerMeter;
                    const float ahead = (7.0f + 10.0f * static_cast<float>(row)) * Mapper::kUnitsPerMeter;
                    Mapper::LaidPiece at;
                    at.x = p.x + rx * lateral + fx * ahead;
                    at.y = p.y + ry * lateral + fy * ahead;
                    at.angle_z = camp + Mapper::TentArtTurn(model);
                    // Fase 12 F2 (D358): the grid point is the camp point; the ref of
                    // a large own tent goes off it (D349), the furniture stays on it.
                    const Mapper::Shelter shelter{ sz.grade, mat == 0 ? Mapper::ShelterMaterial::Encerada : Mapper::ShelterMaterial::Forrada,
                        model };
                    const Mapper::GroundPoint ref_at = Mapper::TentRefFromCenter(at.x, at.y, at.angle_z, shelter);
                    Mapper::LaidPiece tent_at = at;
                    tent_at.x = ref_at.x;
                    tent_at.y = ref_at.y;
                    RE::TESObjectREFR* tent = PlaceAt(player, base, tent_at, false);
                    const float shell_scale = own ? Mapper::OwnShellScale(sz.grade) : sz.scale;
                    if (tent && shell_scale != 1.0f) {
                        tent->SetScale(shell_scale);
                    }
                    int pieces = 0;
                    const auto inside = [&](RE::TESBoundObject* b, const Mapper::BedSpot& s, float lift) -> RE::TESObjectREFR* {
                        Mapper::LaidPiece q;
                        q.x = at.x + s.x * std::cos(camp) + s.y * std::sin(camp);
                        q.y = at.y - s.x * std::sin(camp) + s.y * std::cos(camp);
                        q.angle_z = camp + s.angle;
                        if (RE::TESObjectREFR* r = PlaceAt(player, b, q, false)) {
                            if (lift > 0.0f) {
                                RE::NiPoint3 z = r->GetPosition();
                                z.z += lift;
                                r->SetPosition(z);
                                r->Update3DPosition(true);
                            }
                            ++pieces;
                            forms.probe_refs.push_back(r->CreateRefHandle());
                            return r;
                        }
                        return nullptr;
                    };
                    // D358: the F furniture - the Codex bedroll and table of the own tents.
                    const auto spots = Mapper::BedSpotsOf(sz.grade, model);
                    const Mapper::BedArt bed_art = Mapper::BedArtOf(sz.grade, model);
                    for (std::size_t i = 0; i < spots.size() && i < static_cast<std::size_t>(sz.beds); ++i) {
                        RE::TESBoundObject* art = bed_art == Mapper::BedArt::Vanilla
                            ? nullptr : forms.bed_art[BedArtIndex(mat == 1, bed_art == Mapper::BedArt::Compact, i == 0)];
                        inside(art ? art : bed, spots[i], art ? Mapper::BedSpotLiftUnits(sz.grade, model) : 0.0f);
                    }
                    if (own && sz.grade == Mapper::ShelterGrade::Especial) {
                        if (RE::TESBoundObject* clutter = mat == 1 ? forms.clutter_fur : forms.clutter_waxed) {
                            if (RE::TESObjectREFR* c = PlaceAt(player, clutter, tent_at, false)) {
                                c->SetScale(shell_scale);
                                forms.probe_refs.push_back(c->CreateRefHandle());
                                ++pieces;
                            }
                        }
                    }
                    if (row > 0) {
                        if (const auto s = Mapper::InsideStationSpot(sz.grade, model)) {
                            RE::TESBoundObject* table_art = own ? (mat == 1 ? forms.table_art_fur : forms.table_art_waxed) : nullptr;
                            if (table_art) {
                                const auto ahead = Mapper::AheadOf(s.value().x, s.value().y, s.value().angle, Mapper::kAlchemyArtForwardUnits);
                                inside(table_art, Mapper::BedSpot{ ahead.x, ahead.y, s.value().angle }, 0.0f);
                            } else {
                                inside(table, s.value(), 0.0f);
                            }
                        }
                        if (const auto s = Mapper::LanternSpotOf(sz.grade, model)) {
                            inside(lantern, *s, 0.0f);
                            inside(light, *s, 0.4f * Mapper::kUnitsPerMeter);
                        }
                    }
                    placed += tent ? 1 : 0;
                    spdlog::info("CAMP probe tent row={} col={} grade={} model={} material={} scale={:.2f} base={:08X} ref={:08X} pieces={} at=({:.0f},{:.0f})",
                        row, col, Mapper::ToString(sz.grade), Mapper::ToString(model), mat == 0 ? "Encerada" : "Forrada",
                        own ? 1.0f : sz.scale, base ? base->GetFormID() : 0, tent ? tent->GetFormID() : 0, pieces, at.x, at.y);
                }
            }
            placed += ProbeConjuredRow(player, p, h, camp);
            spdlog::info("CAMP probe row mounted tents={} of 18", placed);
        }
    }

    void PollDebugOrder(RE::PlayerCharacter* player, const std::string& order)
    {
        auto& forms = F();
        if (!forms.order_primed) {
            forms.last_order = order;
            forms.order_primed = true;
            if (order.starts_with("neve")) {
                spdlog::info("MAGIC snow probe held reason=initial_order order='{}' hint=bed_menu_or_change_order", order);
            }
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
            // tenda/N/<dormir|levantar|sair|companheiro>: the bedroll menu's answer, at the
            // nearest tent, without the box the harness cannot click.
            const std::string what = parts.size() >= 3 ? parts[2] : "";
            const auto choice = what == "dormir" ? Mapper::TentChoice::Sleep
                              : what == "levantar" ? Mapper::TentChoice::Strike
                                                   : Mapper::TentChoice::Leave;
            RE::TESObjectREFR* tent = NearestTent(player);
            const float radius = Config::Get().Mapper().acampamento_raio_metros;
            const auto player_beds = tent ? BedsNear(tent, radius, true) : std::vector<RE::TESObjectREFR*>{};
            spdlog::info("CAMP tent step=find tent={:08X} beds={} player_beds={}", tent ? tent->GetFormID() : 0,
                tent ? BedsNear(tent, radius).size() : 0, player_beds.size());
            if (!tent) {
                spdlog::info("CAMP tent refused source=debug reason=no_tent_nearby");
                return;
            }
            if (what == "companheiro") {
                // D274: the player activating a companion's bedroll - the hook refuses it.
                RE::TESObjectREFR* other = nullptr;
                for (RE::TESObjectREFR* bed : BedsNear(tent, radius)) {
                    if (IsCompanionBedBase(bed->GetBaseObject())) { // D350
                        other = bed;
                        break;
                    }
                }
                if (!other) {
                    spdlog::info("CAMP bed refused source=debug reason=no_companion_bedroll");
                    return;
                }
                const bool ok = other->ActivateRef(player, 0, nullptr, 0, false);
                spdlog::info("CAMP bed companion step=activate bed={:08X} activated={:d}", other->GetFormID(), ok);
                return;
            }
            // D248: sleeping is the player's bedroll's answer; the rest, the tent's.
            if (choice == Mapper::TentChoice::Sleep) {
                if (player_beds.empty()) {
                    spdlog::info("CAMP bed refused source=debug reason=no_player_bedroll");
                    return;
                }
                OnCampAnswer(Mapper::CampMenu::Bed, choice, player_beds.front()->CreateRefHandle(), "debug");
                return;
            }
            // Fase 12 D (D274): the tent has no menu; packing up is the bedroll's too.
            if (player_beds.empty()) {
                spdlog::info("CAMP bed refused source=debug reason=no_player_bedroll");
                return;
            }
            OnCampAnswer(Mapper::CampMenu::Bed, choice, player_beds.front()->CreateRefHandle(), "debug");
        } else if (verb == "neve") {
            if (parts.size() >= 3 && parts[2] == "controle") {
                LogSnowControl(player);
            }
        } else if (verb == "fileira") {
            // fileira/N/<montar|limpar> (Fase 12 E, D279): the comparison row.
            ProbeRow(player, parts.size() >= 3 && parts[2] == "montar");
        } else if (verb == "fogueira") {
            // fogueira/N/<acender|apagar|desfazer> (Fase 12 A): the fire
            // menu's answer, at our nearest fire, without the box.
            const std::string what = parts.size() >= 3 ? parts[2] : "";
            const auto choice = what == "acender" ? Mapper::CampfireChoice::Light
                              : what == "apagar"  ? Mapper::CampfireChoice::Douse
                              : what == "desfazer" ? Mapper::CampfireChoice::TakeApart
                              : what == "panela"  ? Mapper::CampfireChoice::TakePot
                                                   : Mapper::CampfireChoice::Leave;
            RE::TESObjectREFR* fire = NearestFire(player);
            spdlog::info("CAMP campfire step=find ref={:08X} lit={:d} slot={}", fire ? fire->GetFormID() : 0,
                fire && fire->GetBaseObject() == forms.fire_lit, fire ? FireSlotOf(fire) : -1);
            if (!fire) {
                spdlog::info("CAMP campfire refused source=debug reason=no_fire_nearby");
                return;
            }
            OnFireAnswer(choice, fire->CreateRefHandle(), "debug");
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
            spdlog::warn("CAMP order ignored: '{}' (expected montar/N, levantar/N, kit/N/<EditorID>, usar/N/<EditorID>, tenda/N/<dormir|levantar|sair|companheiro>, fogueira/N/<acender|apagar|desfazer|panela>, blueprint/N[/x/y/graus], girar/N/graus, confirmar/N or cancelar/N)", order);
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
        void MountAt(RE::PlayerCharacter* player, const char* source, std::uint32_t chosen_kit, Mapper::MountOption option)
        {
            const Gathered g = Gather(player, chosen_kit, option);
            if (g.plan.refusal != Mapper::MountRefusal::None) {
                LogAndNotifyRefusal(g, "CAMP mount", source);
                return;
            }
            if (!AllowPhysicalPitch(g.plan, source)) {
                return;
            }
            const RE::NiPoint3 at = player->GetPosition();
            const Mapper::SiteAnchor anchor{ at.x, at.y, player->GetAngleZ() };
            auto laid = Mapper::LayoutBlueprint(anchor, g.plan, Config::Get().Mapper());
            const auto floor = FloorFor(g.plan);
            const auto site = Survey(player, laid, anchor, floor);
            if (floor != SurveyFloor::None) {
                const auto verdict = Mapper::ValidateSite(site, Config::Get().Mapper());
                if (!verdict.Valid()) {
                    spdlog::info("CAMP mount refused source={} reason={} piece={} measured={:.2f}", source,
                        Mapper::ToString(verdict.refusal), verdict.piece, verdict.measured);
                    Notify(RefusalText(verdict.refusal));
                    return;
                }
            }
            Mapper::AssignSupports(laid, site, g.plan, Config::Get().Mapper());
            Execute(player, g, anchor, source, laid);
        }
    }

    void UpdateBlueprint(RE::PlayerCharacter* player, float frame_delta)
    {
        auto& b = BP();
        if (!player) {
            return;
        }
        // Keep the exact ref through a frame where the engine reports only a
        // non-normal furniture state, including the exit animation.
        const auto furniture = ObservePlayerFurniture(player);
        const auto sleeping = furniture.state == RE::SIT_SLEEP_STATE::kIsSleeping ? furniture.exact : 0;
        if (sleeping != g_logged_native_bed && Config::Get().Debug().dump_tick) {
            g_logged_native_bed = sleeping;
            auto* bed = sleeping ? RE::TESForm::LookupByID<RE::TESObjectREFR>(sleeping) : nullptr;
            if (IsOwnPlayerBed(bed)) {
                BedRest::LogFrame("native_sleep", *player, *bed, NativeBedArt(*bed));
            }
        }
        if (const auto next = BedRest::TakeContinuation()) {
            const auto bed = next->bed.get();
            const auto tent = next->tent.get();
            const bool live = LiveCampRef(bed.get()) && LiveCampRef(tent.get());
            if (next->choice == Mapper::TentChoice::Sleep) {
                bool accepted = false;
                if (live) {
                    auto* owner = ConjuredBedRole(bed.get()) == 1 ?
                        LoadOwnedRef(ConjuredOf(Mapper::ConjuredShelter::Maior).tent_ref,
                            ConjuredOf(Mapper::ConjuredShelter::Maior).tent) : BedCamp(bed.get());
                    if (owner == tent.get()) {
                        accepted = SleepOnBed(*player, *bed, "pose");
                    }
                }
                BedRest::ReportSleepActivation(bed ? bed->GetFormID() : 0, accepted);
            } else if (live) {
                StartBedRest(*player, *bed, next->choice, tent.get(), next->camera);
            }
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
                    const Mapper::MountOption option = KU().option;
                    KU().pending = 0;
                    KU().option = Mapper::MountOption::Full;
                    UseKit(player, kit, source.c_str(), option);
                } else {
                    ShowLesson("frame");
                }
                return;
            }
        }
        if (!b.active || b.confirming) {
            return;
        }
        if (b.suspended) {
            // D207: back once the game runs and the system menu is closed.
            auto* ui = RE::UI::GetSingleton();
            if (!ui || ui->GameIsPaused() || ui->IsMenuOpen(RE::JournalMenu::MENU_NAME)) {
                return;
            }
            b.suspended = false;
            spdlog::info("BLUEPRINT resume source={} turn={:.3f} kit={}", b.source, b.turn, b.chosen_kit ? KitName(b.chosen_kit) : "power");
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
            b.verdict_known = false;
            SpawnGhosts(player);
            spdlog::info("BLUEPRINT ghosts moved cell={:08X} ghosts={}", cell->GetFormID(), b.ghosts.size());
        }
        const auto& mapper = Config::Get().Mapper();
        const float dt = std::isfinite(frame_delta) ? (std::min)(frame_delta, 0.25f) : 0.0f;
        const float direction = (b.turn_right ? 1.0f : 0.0f) - (b.turn_left ? 1.0f : 0.0f);
        b.turn += direction * mapper.blueprint_giro_graus_por_segundo * kRadiansPerDegree * dt;
        b.since_survey += dt;
        const bool lined = FloorFor(b.plan) != SurveyFloor::None;
        const float survey_interval = lined ? kLinedSurveyIntervalSeconds : kSurveyIntervalSeconds;
        const bool survey_due = !b.verdict_known || b.since_survey >= survey_interval;
        // The lined preview uses the measured position and height together.
        // Confirmation takes a fresh snapshot, then uses the same survey.
        if (survey_due || !lined) {
            b.anchor = CurrentAnchor(player);
        }
        auto laid = Mapper::LayoutBlueprint(b.anchor, b.plan, mapper);
        if (survey_due) {
            b.since_survey = 0.0f;
            StyleGhosts(b.verdict.Valid() ? 0 : 1);
            Judge(player, laid);
        }
        Mapper::AssignSupports(laid, b.survey, b.plan, Config::Get().Mapper());
        MoveGhosts(player, laid);
        StyleGhosts(b.verdict.Valid() ? 0 : 1);
    }

    Mapper::MountRequest GatherForWheel(RE::PlayerCharacter* player)
    {
        if (!player || !F().ready) {
            return {};
        }
        return GatherGroup(player, 0).request;
    }

    void UseKitFromWheel(RE::PlayerCharacter* player, std::uint32_t kit_local, Mapper::MountOption option)
    {
        if (player && F().ready) {
            UseKit(player, kit_local, "wheel", option);
        }
    }

    void UseFirewoodFireFromWheel(RE::PlayerCharacter* player)
    {
        // D327: a campfire from firewood, no kit - the blueprint, or with
        // bBlueprint off the fire at once, as a kit would.
        if (!player || !F().ready) {
            return;
        }
        const bool blueprint = Config::Get().Mapper().blueprint_ligado;
        spdlog::info("CAMP firewood fire source=wheel blueprint={:d}", blueprint);
        if (blueprint) {
            Enter(player, "wheel_fire", std::nullopt, 0, Mapper::MountOption::FirewoodFire);
        } else {
            MountAt(player, "wheel_fire", 0, Mapper::MountOption::FirewoodFire);
        }
    }

    bool BlueprintActive()
    {
        return BP().active;
    }

    bool PackUpPowerHeld(RE::PlayerCharacter* player)
    {
        auto* power = F().power_break;
        return player && power && player->HasSpell(power);
    }

    void StrikeFromWheel(RE::PlayerCharacter* player)
    {
        RequestStrike(player, "wheel", NearestStrikeTent(player)); // D246: asks first, as the power
    }

    std::string KitDisplayName(std::uint32_t kit_local)
    {
        const auto& forms = F();
        const auto it = forms.kit_by_local.find(kit_local);
        if (it != forms.kit_by_local.end() && it->second) {
            const char* name = it->second->GetName();
            if (name && *name) {
                return name;
            }
        }
        return KitName(kit_local);
    }

    void EndBlueprint(const char* reason)
    {
        EndMode(reason);
    }

    void SuspendBlueprint(const char* reason)
    {
        Suspend(reason);
    }

    void Strike(RE::PlayerCharacter* player, const char* source, RE::TESObjectREFR* camp)
    {
        const auto& forms = F();
        if (!player || !forms.ready) {
            spdlog::info("CAMP strike refused source={} reason=forms_missing", source);
            return;
        }
        const auto& mapper = Config::Get().Mapper();
        if (camp && (!LiveCampRef(camp) || !camp->GetBaseObject()
            || !forms.tent_activators.contains(camp->GetBaseObject()->GetFormID()))) {
            return;
        }
        const RE::NiPointer<RE::TESObjectREFR> camp_handle{ camp };
        auto* center = camp ? camp_handle.get() : static_cast<RE::TESObjectREFR*>(player);
        auto placed = ScanPlaced(center, mapper, camp ? kBedCellScan : 0.0f);
        const float radius = mapper.acampamento_raio_metros * Mapper::kUnitsPerMeter;
        std::vector<std::pair<RE::TESObjectREFR*, Mapper::GroundPoint>> tents;
        Mapper::GroundPoint camp_center{};
        if (camp) {
            camp_center = CampCenter(camp);
            for (auto* tent : RefsNear(camp, 2.0f * radius + 700.0f, forms.tent_activators, kBedCellScan)) {
                if (tent != camp) {
                    tents.emplace_back(tent, CampCenter(tent));
                }
            }
            if (std::ranges::find(placed.refs, camp) == placed.refs.end()) {
                placed.pieces.push_back({ forms.placed_local_by_id.at(camp->GetBaseObject()->GetFormID()), 0.0f });
                placed.refs.push_back(camp);
            }
        }
        const auto belongs = [&](const RE::TESObjectREFR* ref) {
            if (!camp || ref == camp) {
                return true;
            }
            if (forms.tent_activators.contains(ref->GetBaseObject()->GetFormID())) {
                return false;
            }
            const auto pos = ref->GetPosition();
            const float distance = std::hypot(camp_center.x - pos.x, camp_center.y - pos.y);
            return distance <= radius && std::ranges::none_of(tents, [&](const auto& other) {
                return std::hypot(other.second.x - pos.x, other.second.y - pos.y) <= distance;
            });
        };
        if (camp) {
            for (std::size_t i = 0; i < placed.refs.size(); ++i) {
                const auto pos = placed.refs[i]->GetPosition();
                placed.pieces[i].distance_units = belongs(placed.refs[i]) ? std::hypot(camp_center.x - pos.x, camp_center.y - pos.y)
                    : std::numeric_limits<float>::infinity();
            }
        }
        const auto plan = Mapper::PlanStrike(placed.pieces, mapper);
        if (plan.Empty()) {
            spdlog::info("CAMP strike refused source={} reason=nothing_nearby", source);
            Notify("There is no camp of yours to break here.");
            return;
        }

        // Resolve both halves of the beds while their tents still exist,
        // including furniture indexed into the adjacent spawning cell.
        std::vector<std::pair<RE::TESObjectREFR*, RE::TESObjectREFR*>> beds_to_check, bed_art_to_check;
        for (auto* bed : BedsNear(center, mapper.acampamento_raio_metros + (camp ? 5.0f : 0.0f), false, kBedCellScan)) {
            beds_to_check.emplace_back(bed, BedCamp(bed));
        }
        for (auto* art : RefsNear(center, radius + (camp ? 350.0f : 0.0f), forms.bed_art_bases, kBedCellScan)) {
            if (const auto link = CampPersistence::FindBed(art->GetFormID())) {
                auto* tent = RE::TESForm::LookupByID<RE::TESObjectREFR>(link->tent);
                if (const auto slot = FindBedSlot(tent, art, false); slot && slot->slot == link->slot) {
                    bed_art_to_check.emplace_back(art, tent);
                    continue;
                }
            }
            const auto slot = FindLegacyBedSlot(art, false);
            bed_art_to_check.emplace_back(art, slot ? slot->tent : nullptr);
        }
        auto other_art = RefsNear(center, radius, forms.art_bases, kBedCellScan);
        std::erase_if(other_art, [&](auto* ref) { return forms.bed_art_bases.contains(ref->GetBaseObject()->GetFormID()); });
        const auto lantern_refs = LanternsNear(center, mapper.acampamento_raio_metros);
        const auto stand_refs = StandsNear(center, mapper.acampamento_raio_metros);

        const auto use = ObservePlayerFurniture(player);
        auto pose = BedRest::ReadUse(use.exact, use.Transitioning());
        if (use.exact || pose.marker) {
            std::vector<std::uint32_t> removal_ids;
            std::vector<std::uint32_t> tent_ids;
            const auto planned = [&](const auto& items) {
                for (const auto& item : items) {
                    auto* ref = placed.refs[item.index];
                    if (LiveCampRef(ref)) {
                        removal_ids.push_back(ref->GetFormID());
                        if (item.entry->kind == Mapper::CampPieceKind::Tent) {
                            tent_ids.push_back(ref->GetFormID());
                        }
                    }
                }
            };
            planned(plan.back_to_player);
            planned(plan.removed);
            const auto tent_in_plan = [&](const RE::TESObjectREFR* tent) {
                return LiveCampRef(tent) && std::ranges::find(tent_ids, tent->GetFormID()) != tent_ids.end();
            };
            for (const auto& [bed, tent] : beds_to_check) {
                if (tent_in_plan(tent) && LiveCampRef(bed)) {
                    removal_ids.push_back(bed->GetFormID());
                }
            }

            // The active furniture may be indexed across a cell boundary.
            // Resolve its own tent by the saved bed link or the legacy layout,
            // independently of the candidate list returned by the scan.
            auto* furniture = use.exact ? RE::TESForm::LookupByID<RE::TESObjectREFR>(use.exact) : nullptr;
            if (LiveCampRef(furniture) &&
                (IsPlayerBedBase(furniture->GetBaseObject()) || IsCompanionBedBase(furniture->GetBaseObject())) &&
                tent_in_plan(BedCamp(furniture))) {
                removal_ids.push_back(use.exact);
            }

            // The existing co-save stores only the auxiliary ref. Recover its
            // exact mat anchor until the pose finishes getting up after load.
            if (pose.marker && !pose.tent) {
                const auto* marker = RE::TESForm::LookupByID<RE::TESObjectREFR>(pose.marker);
                const auto matches = [&](RE::TESObjectREFR* mat, RE::TESObjectREFR* tent, bool art) {
                    if (!LiveCampRef(mat) || !tent_in_plan(tent)) {
                        return false;
                    }
                    const auto slot = FindBedSlot(tent, mat, !art);
                    if (!slot || slot->slot != 0 || (!art && slot->kind != Mapper::BedArt::Vanilla)) {
                        return false;
                    }
                    return MatchesBedRestAnchor(marker, mat, slot->kind);
                };
                for (const auto& [art, tent] : bed_art_to_check) {
                    if (matches(art, tent, true)) {
                        pose.tent = tent->GetFormID();
                        break;
                    }
                }
                if (!pose.tent) {
                    for (const auto& [bed, tent] : beds_to_check) {
                        if (matches(bed, tent, false)) {
                            pose.tent = tent->GetFormID();
                            break;
                        }
                    }
                }
            }
            if (Mapper::CampRemovalTouchesUse(use.exact, pose.tent, removal_ids, tent_ids)) {
                spdlog::info("CAMP strike refused source={} reason=furniture_in_use furniture={:08X} reported={:08X} sit_state={} pose={:08X} pose_tent={:08X}",
                    source, use.exact, use.reported, static_cast<int>(use.state), pose.marker, pose.tent);
                Notify("Get up before packing up this camp.");
                return;
            }
        }

        std::unordered_set<RE::TESObjectREFR*> removed_tents;
        std::string ids;
        int returned = 0;
        for (const auto& item : plan.back_to_player) {
            const RE::NiPointer<RE::TESObjectREFR> ref{ placed.refs[item.index] };
            if (ReturnPlacedKit(player, ref.get(), *item.entry, source)) {
                ++returned;
                if (item.entry->kind == Mapper::CampPieceKind::Tent) {
                    removed_tents.insert(ref.get());
                    RemoveLinedFoundation(ref.get());
                }
                ids += (ids.empty() ? "" : ",") + std::string(item.entry->editor_id);
            }
        }
        // D195: the single-use piece was spent - it goes, and no kit comes back.
        std::string removed_ids;
        for (const auto& item : plan.removed) {
            RE::TESObjectREFR* ref = placed.refs[item.index];
            if (item.entry->kind == Mapper::CampPieceKind::Tent) {
                removed_tents.insert(ref);
            }
            DeleteRef(ref);
            removed_ids += (removed_ids.empty() ? "" : ",") + std::string(item.entry->editor_id);
        }
        // The campfire stays where it was (not ours to take back); counted so
        // the log says what was left.
        int left = 0;
        if (auto* tes = RE::TES::GetSingleton(); tes && forms.campfire) {
            tes->ForEachReferenceInRange(player, mapper.acampamento_raio_metros * Mapper::kUnitsPerMeter, [&](RE::TESObjectREFR* ref) {
                if (ref && !ref->IsDisabled() && (ref->GetBaseObject() == forms.campfire || IsOurFire(ref->GetBaseObject()))) {
                    ++left;
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
        }
        int beds = 0;
        for (const auto& [bed, tent] : beds_to_check) {
            if (removed_tents.contains(tent)) {
                DeleteRef(bed);
                ++beds;
            }
        }
        int lanterns = 0;
        for (auto* lantern : lantern_refs) {
            if (belongs(lantern)) {
                DeleteRef(lantern);
                ++lanterns;
            }
        }
        for (auto* stand : stand_refs) {
            if (belongs(stand)) {
                DeleteRef(stand);
            }
        }
        int art = 0;
        for (const auto& [bed_art, tent] : bed_art_to_check) {
            if (removed_tents.contains(tent)) {
                DeleteRef(bed_art);
                ++art;
            }
        }
        for (auto* piece : other_art) {
            if ((!camp || removed_tents.contains(camp)) && belongs(piece)) {
                DeleteRef(piece);
                ++art;
            }
        }
        spdlog::info("CAMP strike art removed={}", art);
        spdlog::info("CAMP strike source={} back={} [{}] removed={} [{}] left={} beds={} lanterns={} furniture={:08X} reported={:08X} sit_state={}",
            source, returned, ids.empty() ? "-" : ids, plan.removed.size(), removed_ids.empty() ? "-" : removed_ids,
            left, beds, lanterns, use.exact, use.reported, static_cast<int>(use.state));
        Notify("You pack up camp.");
    }

    bool ShowInfoBox(const char* text)
    {
        // The answer changes nothing; the box only needs a callback to own.
        class InfoCallback final : public RE::IMessageBoxCallback
        {
        public:
            void Run(std::uint8_t) override {}
        };
        const RE::BSTSmartPointer<RE::IMessageBoxCallback> callback{ new InfoCallback() };
        return QueueBox(text, { "OK" }, callback);
    }

    bool ShowBox(const char* text, std::initializer_list<const char*> buttons,
        const RE::BSTSmartPointer<RE::IMessageBoxCallback>& callback)
    {
        return QueueBox(text, buttons, callback);
    }
}
