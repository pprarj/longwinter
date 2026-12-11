#include "Runtime/FoodCard.h"

#include "Mapper/FoodCardPolicy.h"
#include "Runtime/HotMeal.h"
#include "Runtime/Tick.h"

#include <array>
#include <atomic>
#include <chrono>
#include <memory>
#include <utility>

#define NOMINMAX
#include <Windows.h>

namespace Longwinter::Runtime::FoodCard
{
    namespace
    {
        using Kind = Mapper::HotKind;
        using Clock = std::chrono::steady_clock;
        using namespace std::chrono_literals;

        struct Snapshot
        {
            std::uint64_t world;
            std::shared_ptr<const HotMeal::CardKinds> items;
            std::array<std::string, 3> text;

            std::string_view LineFor(RE::FormID form) const
            {
                const auto it = items->find(form);
                if (it == items->end()) {
                    return {};
                }
                switch (it->second) {
                case Kind::Food: return text[0];
                case Kind::Drink: return text[1];
                case Kind::Alcohol: return text[2];
                default: return {};
                }
            }
        };

        std::atomic<std::shared_ptr<const Snapshot>> g_preview;
        std::atomic<std::uint64_t> g_world = 0;
        std::atomic<std::uint64_t> g_menu = 0; // low bit: open; other bits: generation
        std::atomic<bool> g_hook = false;
        std::atomic<bool> g_task_pending = false;
        REL::Relocation<void(RE::InventoryMenu*, float, std::uint32_t)> g_next;

        void SetMenu(bool open)
        {
            auto prior = g_menu.load();
            const auto bit = static_cast<std::uint64_t>(open);
            while (!g_menu.compare_exchange_weak(prior, ((prior & ~std::uint64_t{1}) + 2) | bit)) {}
        }

        struct MenuSink final : RE::BSTEventSink<RE::MenuOpenCloseEvent>
        {
            RE::BSEventNotifyControl ProcessEvent(
                const RE::MenuOpenCloseEvent* event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
            {
                if (event && event->menuName == RE::InventoryMenu::MENU_NAME) {
                    SetMenu(event->opening);
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        } g_events;

        std::string Text(const RE::GFxValue& object, const char* key)
        {
            RE::GFxValue value;
            return object.IsObject() && object.GetMember(key, &value) && value.IsString() && value.GetString()
                ? value.GetString() : "";
        }

        std::optional<RE::FormID> Id(const RE::GFxValue& value)
        {
            return value.IsNumber() ? Mapper::FoodCard::FormId(value.GetNumber()) : std::nullopt;
        }

        bool UniqueRow(const RE::GFxValue& list, std::string_view name, RE::FormID form)
        {
            RE::GFxValue rows;
            if (!list.GetMember("entryList", &rows) || !rows.IsArray()) {
                return false;
            }
            const auto count = rows.GetArraySize();
            if (count == 0 || count > 4096) {
                return false;
            }
            bool found = false;
            for (std::uint32_t index = 0; index < count; ++index) {
                RE::GFxValue row;
                if (!rows.GetElement(index, &row) || !row.IsObject()) {
                    return false;
                }
                const auto text = Text(row, "text");
                if (text.empty()) {
                    return false;
                }
                if (text == name) {
                    RE::GFxValue id;
                    if (found || !row.GetMember("formId", &id) || Id(id) != form) {
                        return false;
                    }
                    found = true;
                }
            }
            return found;
        }

        std::string_view SelectLine(const Snapshot& snapshot, const RE::GFxValue& list, const RE::GFxValue& card)
        {
            RE::GFxValue row;
            RE::GFxValue selected_id;
            if (!list.GetMember("selectedEntry", &row) || !row.IsObject() || !row.GetMember("formId", &selected_id)) {
                return {};
            }
            const auto selected = Id(selected_id);
            if (!selected) {
                return {};
            }
            const auto line = snapshot.LineFor(*selected);
            if (line.empty()) {
                return {};
            }
            RE::GFxValue card_id;
            const bool exposes_id = card.GetMember("formId", &card_id) && !card_id.IsNull() && !card_id.IsUndefined();
            const auto listed_name = Text(row, "text");
            const auto card_name = Text(card, "name");
            const bool unique = !exposes_id && !listed_name.empty() && listed_name == card_name && UniqueRow(list, listed_name, *selected);
            return Mapper::FoodCard::Matches(*selected, exposes_id, Id(card_id), listed_name, card_name, unique) ? line : std::string_view{};
        }

        void RequestGameUpdate(std::uint64_t menu, std::uint64_t world)
        {
            const auto* tasks = SKSE::GetTaskInterface();
            if (!tasks || g_task_pending.exchange(true)) {
                return;
            }
            tasks->AddTask([menu, world] {
                if (menu == g_menu.load() && world == World()) {
                    Tick::RefreshFoodCard(world);
                }
                g_task_pending = false;
            });
        }

        void Advance(RE::InventoryMenu* menu, float interval, std::uint32_t time)
        {
            g_next(menu, interval, time);
            const auto generation = g_menu.load();
            if (!(generation & 1)) {
                return;
            }
            // UpdateItemCardInfo can call back into movie code. Keep GFx
            // handles local to the frame and allow only one editor at a time.
            static std::atomic_flag editing;
            if (editing.test_and_set()) {
                return;
            }
            struct Release
            {
                std::atomic_flag& flag;
                ~Release() { flag.clear(); }
            } release{editing};

            static std::uint64_t observed_menu = 0;
            static auto next_card = Clock::time_point{};
            static auto next_request = Clock::time_point{};
            const auto now = Clock::now();
            if (observed_menu != generation) {
                next_card = next_request = now;
                observed_menu = generation;
            }
            if (now < next_card) {
                return;
            }
            next_card = now + 100ms;
            auto* movie = menu->uiMovie.get();
            auto& runtime = menu->GetRuntimeData();
            auto& root = runtime.root;
            auto* card = runtime.itemCard;
            RE::GFxValue lists;
            RE::GFxValue list;
            RE::GFxValue refresh;
            if (!movie || !root.IsObject() || !card || !card->obj.IsObject() || card->view.get() != movie ||
                !root.GetMember("inventoryLists", &lists) || !lists.IsObject() ||
                !lists.GetMember("itemList", &list) || !list.IsObject() ||
                !root.GetMember("UpdateItemCardInfo", &refresh) || refresh.IsUndefined() || refresh.IsNull()) {
                return;
            }
            auto object = card->obj;
            RE::GFxValue original;
            if (!object.GetMember("effects", &original) || !original.IsString() || !original.GetString()) {
                return;
            }
            RE::GFxValue type;
            const bool ingestible = object.GetMember("type", &type) && type.IsNumber() &&
                                    (type.GetNumber() == 5 || type.GetNumber() == 6);
            const auto world = World();
            if (ingestible && now >= next_request) {
                next_request = now + 1s;
                RequestGameUpdate(generation, world);
            }
            const auto snapshot = g_preview.load();
            const auto wanted = ingestible && snapshot && snapshot->world == world
                ? SelectLine(*snapshot, list, object) : std::string_view{};
            const auto edit = Mapper::FoodCard::ReplaceLine(original.GetString(), wanted);
            if (!edit || g_menu.load() != generation || World() != world) {
                return;
            }
            RE::GFxValue value;
            movie->CreateString(&value, edit->c_str());
            if (!value.IsString() || !object.SetMember("effects", value)) {
                return;
            }
            if (!root.Invoke("UpdateItemCardInfo", std::array{object})) {
                RE::GFxValue current;
                if (object.GetMember("effects", &current) && current.IsString() && current.GetString() && *edit == current.GetString()) {
                    object.SetMember("effects", original);
                }
                return;
            }
            if (!wanted.empty()) {
                static bool reported = false;
                RE::GFxValue current;
                if (!reported && object.GetMember("effects", &current) && current.IsString() &&
                    current.GetString() && *edit == current.GetString()) {
                    reported = true;
                    spdlog::info("Food card: SkyUI inventory warmth text written.");
                }
            }
        }
    }

    void Install()
    {
        auto* ui = RE::UI::GetSingleton();
        if (!ui || g_hook.load()) {
            return;
        }
        REL::Relocation<std::uintptr_t> table{RE::VTABLE_InventoryMenu[0]};
        // InventoryMenu inherits the flat IMenu::AdvanceMovie slot.
        constexpr std::size_t slot = 0x05;
        const auto target = reinterpret_cast<const std::uintptr_t*>(table.address())[slot];
        HMODULE owner = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(target), &owner) || owner != GetModuleHandleW(nullptr)) {
            spdlog::info("Food card: inventory callback already owned by another module.");
            return;
        }
        g_next = target;
        ui->AddEventSink<RE::MenuOpenCloseEvent>(&g_events);
        table.write_vfunc(slot, Advance);
        g_hook = true;
    }

    void Reset()
    {
        ++g_world;
        SetMenu(false);
        g_preview.store(nullptr);
    }

    std::uint64_t World()
    {
        return g_world.load();
    }

    void Clear(std::uint64_t world)
    {
        if (world == World() && g_preview.load()) {
            g_preview.store(nullptr);
        }
    }

    bool WantsPreview(const Mapper::MapperParams& params)
    {
        return g_hook.load() && params.comida_cartao && params.comida_ligado;
    }

    void Publish(std::uint64_t world, const Mapper::FoodCardContext& context, const Mapper::MapperParams& params)
    {
        if (world != World()) {
            return;
        }
        if (!WantsPreview(params) || !Mapper::HotCounts(context.difficulty, params)) {
            Clear(world);
            return;
        }
        const auto items = HotMeal::CardItems();
        if (!items || items->empty()) {
            Clear(world);
            return;
        }
        g_preview.store(std::make_shared<const Snapshot>(Snapshot{world, items, {
            Mapper::FoodCardLine(Kind::Food, context, params),
            Mapper::FoodCardLine(Kind::Drink, context, params),
            Mapper::FoodCardLine(Kind::Alcohol, context, params)
        }}));
    }
}
