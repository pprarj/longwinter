#include "Runtime/Wardrobe.h"

#include "Mapper/CampPlan.h"
#include "Mapper/CampPluginIds.inc"
#include "Mapper/Clothing.h"
#include "Runtime/CampPersistence.h"
#include "Runtime/Config.h"
#include "Runtime/Reader.h"

#include <algorithm>
#include <array>

namespace Longwinter::Runtime::Wardrobe
{
    namespace
    {
        using CampPersistence::WardrobeLink;
        struct Art
        {
            RE::TESBoundObject* empty = nullptr;
            RE::TESBoundObject* hung = nullptr;
        };
        std::array<Art, 3> g_art;
        RE::TESObjectCONT* g_storage = nullptr;

        RE::TESObjectREFR* Find(RE::FormID id)
        {
            auto* ref = id ? RE::TESForm::LookupByID<RE::TESObjectREFR>(id) : nullptr;
            return ref && !ref->IsDeleted() && !ref->IsMarkedForDeletion() ? ref : nullptr;
        }

        RE::TESObjectREFR* Storage(const WardrobeLink& link)
        {
            auto* ref = Find(link.storage);
            return ref && g_storage && ref->GetBaseObject() == g_storage ? ref : nullptr;
        }

        RE::TESObjectREFR* RackArt(RE::FormID id)
        {
            auto* ref = Find(id);
            return ref && IsArt(ref->GetBaseObject()) ? ref : nullptr;
        }

        void Notify(const char* message)
        {
            RE::SendHUDMessage::ShowHUDMessage(message);
        }

        void Delete(RE::TESObjectREFR* ref)
        {
            if (ref) {
                ref->Disable();
                ref->SetDelete(true);
            }
        }

        void Display(const WardrobeLink& link, bool occupied)
        {
            auto* visible = RackArt(occupied ? link.hung : link.empty);
            auto* hidden = RackArt(occupied ? link.empty : link.hung);
            if (visible && hidden) {
                if (!hidden->IsDisabled()) {
                    hidden->Disable();
                }
                if (visible->IsDisabled()) {
                    visible->Enable(false);
                }
            } else if (auto* remaining = visible ? visible : hidden; remaining && remaining->IsDisabled()) {
                remaining->Enable(false);
            }
        }

        std::int32_t Count(RE::TESObjectREFR& ref, RE::TESBoundObject* item)
        {
            const auto counts = ref.GetInventoryCounts([item](const RE::TESBoundObject& base) { return &base == item; });
            const auto found = counts.find(item);
            return found == counts.end() ? 0 : found->second;
        }

        bool HasClothes(RE::TESObjectREFR& storage)
        {
            return std::ranges::any_of(storage.GetInventoryCounts(), [](const auto& item) { return item.second > 0; });
        }

        std::vector<RE::ExtraDataList*> Instances(RE::TESObjectREFR& ref, RE::TESBoundObject* item)
        {
            const auto inventory = ref.GetInventory([item](const RE::TESBoundObject& base) { return &base == item; });
            const auto it = inventory.find(item);
            std::vector<RE::ExtraDataList*> lists;
            if (it != inventory.end() && it->second.second && it->second.second->extraLists) {
                for (auto* list : *it->second.second->extraLists) {
                    if (list) {
                        lists.push_back(list);
                    }
                }
            }
            return lists;
        }

        bool Transfer(RE::TESObjectREFR& from, RE::TESObjectREFR& to, RE::TESBoundObject* item, RE::ExtraDataList* instance)
        {
            const auto old_from = Count(from, item);
            const auto old_to = Count(to, item);
            if (old_from < 1) {
                return false;
            }
            from.RemoveItem(item, 1, RE::ITEM_REMOVE_REASON::kStoreInContainer, instance, &to);
            const auto new_from = Count(from, item);
            const auto new_to = Count(to, item);
            if (new_from != old_from - 1 || new_to != old_to + 1) {
                spdlog::warn("CAMP wardrobe transfer item={:08X} from={}->{} to={}->{}",
                    item->GetFormID(), old_from, new_from, old_to, new_to);
                return false;
            }
            return true;
        }

        int Hang(RE::PlayerCharacter& player, RE::TESObjectREFR& storage)
        {
            const auto inventory = player.GetInventory([](const RE::TESBoundObject& item) { return item.IsArmor(); });
            int moved = 0;
            for (const auto& [item, stack] : inventory) {
                const auto& entry = stack.second;
                const auto* armor = item ? item->As<RE::TESObjectARMO>() : nullptr;
                if (!armor || !entry || !entry->extraLists || !entry->IsWorn() || entry->IsQuestObject()) {
                    continue;
                }
                const auto piece = Reader::Get().ReadClothingPiece(armor, true);
                if (!Mapper::CanHangClothing(piece, Config::Get().Mapper())) {
                    continue;
                }
                for (auto* instance : *entry->extraLists) {
                    if (instance && instance->HasType<RE::ExtraWorn>()) {
                        if (instance->GetCount() == 1 && Transfer(player, storage, item, instance)) {
                            ++moved;
                        }
                        break;
                    }
                }
            }
            return moved;
        }

        void WearReturned(RE::PlayerCharacter& player, RE::TESBoundObject* item,
            const std::vector<RE::ExtraDataList*>& before, std::int32_t old_count)
        {
            const auto* armor = item->As<RE::TESObjectARMO>();
            auto* inventory = player.GetInventoryChanges();
            auto* equip = RE::ActorEquipManager::GetSingleton();
            if (!armor || !inventory || !equip ||
                (inventory->GetWornMask() & armor->GetSlotMask().underlying()) != 0) {
                return;
            }
            RE::ExtraDataList* received = nullptr;
            for (auto* instance : Instances(player, item)) {
                if (std::ranges::find(before, instance) == before.end()) {
                    if (received) {
                        return; // Keep both instances in the pack if the engine merged or split a stack.
                    }
                    received = instance;
                }
            }
            if (received || old_count == 0) {
                equip->EquipObject(&player, item, received, 1, nullptr, false, false, false, true);
            }
        }

        int Collect(RE::PlayerCharacter& player, RE::TESObjectREFR& storage, bool wear)
        {
            const auto counts = storage.GetInventoryCounts();
            int moved = 0;
            for (const auto& [item, count] : counts) {
                for (int i = 0; i < count; ++i) {
                    const auto stored = Instances(storage, item);
                    const auto previous = wear ? Instances(player, item) : std::vector<RE::ExtraDataList*>{};
                    const auto old_count = wear ? Count(player, item) : 0;
                    if (!Transfer(storage, player, item, stored.empty() ? nullptr : stored.front())) {
                        break;
                    }
                    ++moved;
                    if (wear) {
                        WearReturned(player, item, previous, old_count);
                    }
                }
            }
            return moved;
        }

        bool Retire(const WardrobeLink& link)
        {
            auto* storage = Storage(link);
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!storage || !player) {
                return false;
            }
            const auto returned = Collect(*player, *storage, false);
            if (HasClothes(*storage)) {
                Display(link, true);
                return false;
            }
            Delete(RackArt(link.empty));
            Delete(RackArt(link.hung));
            Delete(storage);
            CampPersistence::ForgetWardrobe(link.storage);
            spdlog::info("CAMP wardrobe removed tent={:08X} returned={}", link.tent, returned);
            return true;
        }
    }

    void Resolve()
    {
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler) {
            return;
        }
        constexpr std::array ids{
            std::array{ LW_WARDROBE_FUR_EMPTY, LW_WARDROBE_FUR_HUNG },
            std::array{ LW_WARDROBE_WAX_EMPTY, LW_WARDROBE_WAX_HUNG },
            std::array{ LW_WARDROBE_SPIRIT_EMPTY, LW_WARDROBE_SPIRIT_HUNG }
        };
        for (std::size_t i = 0; i < g_art.size(); ++i) {
            g_art[i] = { handler->LookupForm<RE::TESObjectACTI>(ids[i][0], LW_CORE_PLUGIN_NAME),
                handler->LookupForm<RE::TESObjectACTI>(ids[i][1], LW_CORE_PLUGIN_NAME) };
        }
        g_storage = handler->LookupForm<RE::TESObjectCONT>(LW_WARDROBE_STORAGE, LW_CORE_PLUGIN_NAME);
    }

    bool IsArt(const RE::TESBoundObject* base)
    {
        return base && std::ranges::any_of(g_art, [base](const Art& art) { return art.empty == base || art.hung == base; });
    }

    void Place(RE::TESObjectREFR& tent, const Mapper::Shelter& shelter)
    {
        if (!g_storage || tent.IsDisabled() || CampPersistence::FindWardrobe(tent.GetFormID())) {
            return;
        }
        const auto origin = tent.GetPosition();
        const auto angles = tent.GetAngle();
        Mapper::LaidPiece shell;
        shell.x = origin.x;
        shell.y = origin.y;
        shell.support_z = origin.z;
        shell.angle_z = angles.z;
        shell.tilt = { angles.x, angles.y };
        shell.scale = tent.GetScale();
        const auto plan = Mapper::PlanWardrobe(shell, shelter);
        if (!plan) {
            return;
        }
        const auto [empty_base, hung_base] = g_art[static_cast<std::size_t>(plan->style)];
        if (!empty_base || !hung_base) {
            return;
        }
        const auto storage = tent.PlaceObjectAtMe(g_storage, true);
        const auto empty = tent.PlaceObjectAtMe(empty_base, true);
        const auto hung = tent.PlaceObjectAtMe(hung_base, true);
        if (!storage || !empty || !hung) {
            Delete(storage.get());
            Delete(empty.get());
            Delete(hung.get());
            return;
        }
        storage->Disable();
        hung->Disable();
        const auto& [x, y, z] = plan->position;
        for (auto* art : { empty.get(), hung.get() }) {
            art->SetPosition({ x, y, z });
            art->SetAngle({ plan->tilt.x, plan->tilt.y, plan->heading });
            art->Update3DPosition(true);
        }
        CampPersistence::Remember(WardrobeLink{ storage->GetFormID(), tent.GetFormID(),
            empty->GetFormID(), hung->GetFormID() });
        spdlog::info("CAMP wardrobe placed tent={:08X} empty={:08X} hung={:08X}", tent.GetFormID(),
            empty->GetFormID(), hung->GetFormID());
    }

    std::optional<Action> ReadAction(const RE::TESObjectREFR& art)
    {
        const auto link = CampPersistence::FindWardrobe(art.GetFormID());
        if (!link || art.IsDisabled() || !IsArt(art.GetBaseObject())) {
            return std::nullopt;
        }
        const auto* tent = Find(link->tent);
        auto* storage = Storage(*link);
        if (!tent || tent->IsDisabled() || !storage) {
            return std::nullopt;
        }
        return HasClothes(*storage) ? Action::Collect : Action::Hang;
    }

    void Use(RE::TESObjectREFR& art, Action action)
    {
        if (ReadAction(art) != action) {
            return;
        }
        const auto link = CampPersistence::FindWardrobe(art.GetFormID());
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* storage = link ? Storage(*link) : nullptr;
        if (!player || !storage || player->IsDead()) {
            return;
        }
        const int moved = action == Action::Hang ? Hang(*player, *storage) : Collect(*player, *storage, true);
        const bool occupied = HasClothes(*storage);
        Display(*link, occupied);
        spdlog::info("CAMP wardrobe {} tent={:08X} pieces={} occupied={}",
            action == Action::Hang ? "hang" : "collect", link->tent, moved, occupied);
        if (action == Action::Hang && moved == 0) {
            Notify("You have no warm gear to hang here.");
        } else if (action == Action::Collect && occupied) {
            Notify("Some gear is still on the clothes rack.");
        }
    }

    bool Remove(RE::FormID tent)
    {
        const auto link = CampPersistence::FindWardrobe(tent);
        return !link || Retire(*link);
    }

    void OnLoad()
    {
        for (const auto& link : CampPersistence::Wardrobes()) {
            const auto* tent = RE::TESForm::LookupByID<RE::TESObjectREFR>(link.tent);
            if (!link.tent || (tent && (tent->IsDisabled() || tent->IsDeleted() || tent->IsMarkedForDeletion()))) {
                Retire(link);
            } else if (auto* storage = Storage(link)) {
                Display(link, HasClothes(*storage));
            }
        }
    }
}
