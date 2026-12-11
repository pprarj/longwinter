#include "Runtime/HotMeal.h"

#include "Mapper/CampPluginIds.inc"
#include "Mapper/Food.h"
#include "Runtime/Config.h"
#include "Runtime/Tick.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>
#include <unordered_set>
#include <mutex>

namespace Longwinter::Runtime::HotMeal
{
    namespace
    {
        std::mutex g_lists_mutex;
        struct Forms
        {
            bool resolved = false;
            RE::TESGlobal* food_until = nullptr;
            RE::TESGlobal* drink_until = nullptr;
            RE::TESGlobal* alcohol_until = nullptr;
            RE::SpellItem* legacy_spell = nullptr;
            RE::SpellItem* spell = nullptr;
            RE::EffectSetting* effect = nullptr;
            std::string text; // the description last written
            bool refresh_queued = false;
        };

        struct Lists
        {
            bool built = false;
            std::string food_text;
            std::string drink_text;
            std::string alcohol_text;
            std::string refreshing_text;
            std::unordered_set<RE::FormID> food;
            std::unordered_set<RE::FormID> drink;
            std::unordered_set<RE::FormID> alcohol;
            std::unordered_set<RE::FormID> refreshing;
            std::shared_ptr<const CardKinds> card_items;
        };

        struct Seen
        {
            bool food = false;
            bool drink = false;
            bool alcohol = false;
        };

        Forms& F()
        {
            static Forms forms;
            return forms;
        }

        Lists& L()
        {
            static Lists lists;
            return lists;
        }

        Seen& Was()
        {
            static Seen seen;
            return seen;
        }

        Forms& Resolve()
        {
            auto& f = F();
            if (f.resolved) {
                return f;
            }
            f.resolved = true;
            auto* handler = RE::TESDataHandler::GetSingleton();
            if (!handler) {
                spdlog::warn("FOOD: no data handler; hot food and drink stay off.");
                return f;
            }
            f.food_until = handler->LookupForm<RE::TESGlobal>(LW_GLOB_HOT_FOOD_UNTIL, LW_CORE_PLUGIN_NAME);
            f.drink_until = handler->LookupForm<RE::TESGlobal>(LW_GLOB_HOT_DRINK_UNTIL, LW_CORE_PLUGIN_NAME);
            f.alcohol_until = handler->LookupForm<RE::TESGlobal>(LW_GLOB_ALCOHOL_UNTIL, LW_CORE_PLUGIN_NAME);
            f.legacy_spell = handler->LookupForm<RE::SpellItem>(LW_HOT_SPELL, LW_CORE_PLUGIN_NAME);
            f.spell = handler->LookupForm<RE::SpellItem>(LW_HOT_TIMED_SPELL, LW_CORE_PLUGIN_NAME);
            f.effect = handler->LookupForm<RE::EffectSetting>(LW_HOT_TIMED_EFFECT, LW_CORE_PLUGIN_NAME);
            if (!f.spell || !f.effect) {
                f.spell = nullptr;
                f.effect = nullptr;
            }
            spdlog::info("FOOD forms food_clock={:d} drink_clock={:d} effect={:d} in {}", f.food_until != nullptr,
                f.drink_until != nullptr, f.spell != nullptr, LW_CORE_PLUGIN_NAME);
            spdlog::info("FOOD alcohol clock ready={}", f.alcohol_until != nullptr);
            return f;
        }

        float NowHours()
        {
            auto* calendar = RE::Calendar::GetSingleton();
            return calendar ? calendar->GetHoursPassed() : std::numeric_limits<float>::quiet_NaN();
        }

        RE::ActiveEffect* FindDisplay(RE::PlayerCharacter& player, const Forms& forms)
        {
            auto* target = player.AsMagicTarget();
            auto* effects = target ? target->GetActiveEffectList() : nullptr;
            if (!effects) {
                return nullptr;
            }
            for (auto* effect : *effects) {
                if (effect && effect->spell == forms.spell && effect->GetBaseObject() == forms.effect &&
                    !effect->flags.any(RE::ActiveEffect::Flag::kDispelled)) {
                    return effect;
                }
            }
            return nullptr;
        }

        void QueueDisplay()
        {
            auto* tasks = SKSE::GetTaskInterface();
            if (!tasks || F().refresh_queued) {
                return;
            }
            F().refresh_queued = true;
            tasks->AddTask([]() {
                F().refresh_queued = false;
                const auto& mapper = Config::Get().Mapper();
                RefreshDisplay(RE::PlayerCharacter::GetSingleton(), Read(), std::nullopt,
                    Mapper::HotCounts(static_cast<Engine::Thermal::Difficulty>(mapper.nivel), mapper));
            });
        }

        void BuildSet(std::string_view text, std::unordered_set<RE::FormID>& out, const char* what)
        {
            out.clear();
            auto* handler = RE::TESDataHandler::GetSingleton();
            const Mapper::HotList list = Mapper::ParseHotList(text);
            std::size_t missing = 0;
            for (const auto& ref : list.forms) {
                RE::AlchemyItem* item = handler ? handler->LookupForm<RE::AlchemyItem>(ref.local_id, ref.plugin) : nullptr;
                if (item) {
                    out.insert(item->GetFormID());
                } else {
                    ++missing;
                    spdlog::info("FOOD list {} entry {}|{:06X} not loaded or not an ingestible", what, ref.plugin, ref.local_id);
                }
            }
            spdlog::info("FOOD list {} entries={} resolved={} missing={} rejected={}", what, list.forms.size(), out.size(), missing,
                list.rejected);
        }

        const Lists& Current()
        {
            const auto& mapper = Config::Get().Mapper();
            auto& l = L();
            if (!l.built || l.food_text != mapper.comida_lista || l.drink_text != mapper.bebida_lista ||
                l.alcohol_text != mapper.alcool_lista || l.refreshing_text != mapper.comida_refrescante_lista) {
                l.built = true;
                l.card_items.reset();
                l.food_text = mapper.comida_lista;
                l.drink_text = mapper.bebida_lista;
                l.alcohol_text = mapper.alcool_lista;
                l.refreshing_text = mapper.comida_refrescante_lista;
                BuildSet(l.food_text, l.food, "food");
                BuildSet(l.drink_text, l.drink, "drink");
                BuildSet(std::string(Mapper::kVanillaAlcohol) + "," + l.alcohol_text, l.alcohol, "alcohol");
                BuildSet(l.refreshing_text, l.refreshing, "refreshing");
            }
            return l;
        }

        bool AlcoholKeyword(const RE::AlchemyItem& item)
        {
            constexpr std::array<std::string_view, 8> names{
                "VendorItemDrinkAlcohol", "VendorItemDrinkAlcoholWeak", "VendorItemDrinkAlcoholModerate",
                "VendorItemDrinkAlcoholStrong", "OCF_AlchDrinkAlcohol", "_SH_AlcoholDrinkKeyword",
                "MAG_FoodTypeAle", "MAG_FoodTypeWine"
            };
            bool found = false;
            item.ForEachKeyword([&](const RE::BGSKeyword* keyword) {
                if (keyword && std::ranges::find(names, std::string_view(keyword->formEditorID.c_str())) != names.end()) {
                    found = true;
                    return RE::BSContainer::ForEachResult::kStop;
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
            return found;
        }

        Mapper::HotKind KindOf(const RE::AlchemyItem& item, const Lists& l)
        {
            const auto id = item.GetFormID();
            if (l.food.contains(id)) {
                return Mapper::HotKind::Food;
            }
            if (l.drink.contains(id)) {
                return Mapper::HotKind::Drink;
            }
            if (l.alcohol.contains(id) || AlcoholKeyword(item)) {
                return Mapper::HotKind::Alcohol;
            }
            if (l.refreshing.contains(id)) {
                return Mapper::HotKind::Refreshing;
            }
            return Mapper::HotKind::None;
        }

        Mapper::HotKind EquippedKind(const RE::AlchemyItem& item)
        {
            const std::scoped_lock lock(g_lists_mutex);
            return KindOf(item, Current());
        }

        // The player consumed an ingestible of one of the lists.
        class EquipSink final : public RE::BSTEventSink<RE::TESEquipEvent>
        {
        public:
            static EquipSink* GetSingleton()
            {
                static EquipSink sink;
                return &sink;
            }

            RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent* a_event, RE::BSTEventSource<RE::TESEquipEvent>*) override
            {
                if (!a_event || !a_event->equipped || !a_event->actor || a_event->actor.get() != RE::PlayerCharacter::GetSingleton()) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                RE::TESForm* form = RE::TESForm::LookupByID(a_event->baseObject);
                auto* item = form ? form->As<RE::AlchemyItem>() : nullptr;
                if (!item) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                const Mapper::HotKind kind = EquippedKind(*item);
                if (kind == Mapper::HotKind::None) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                const auto& mapper = Config::Get().Mapper();
                if (!mapper.comida_ligado) {
                    spdlog::info("FOOD eat item={:08X} name=\"{}\" kind={} ignored=off", a_event->baseObject, item->GetName(),
                        Mapper::ToString(kind));
                    return RE::BSEventNotifyControl::kContinue;
                }
                if (mapper.comida_impulso_ligado &&
                    Mapper::HotCounts(static_cast<Engine::Thermal::Difficulty>(mapper.nivel), mapper)) {
                    Tick::QueueFoodImpulse(kind, a_event->baseObject);
                }
                if (kind == Mapper::HotKind::Refreshing) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                auto& f = Resolve();
                auto* clock = f.drink_until;
                const auto profile = Mapper::ProfileFor(kind, mapper);
                if (kind == Mapper::HotKind::Food) {
                    clock = f.food_until;
                } else if (kind == Mapper::HotKind::Alcohol) {
                    clock = f.alcohol_until;
                }
                const float now = NowHours();
                if (!clock || !std::isfinite(now)) {
                    spdlog::warn("FOOD eat item={:08X} kind={} no clock or calendar", a_event->baseObject, Mapper::ToString(kind));
                    return RE::BSEventNotifyControl::kContinue;
                }
                const float before = Mapper::HotHoursLeft(clock->value, now);
                clock->value = Mapper::RenewHotUntil(clock->value, now, profile.hours, profile.cap);
                const float after = Mapper::HotHoursLeft(clock->value, now);
                spdlog::info("FOOD eat item={:08X} name=\"{}\" kind={} effect=WarmInside warmth={:.1f} hours={:.2f} cap={:.2f}"
                             " left_before={:.2f} left_after={:.2f} now={:.3f} until={:.3f}",
                    a_event->baseObject, item->GetName(), Mapper::ToString(kind), profile.warmth,
                    profile.hours, profile.cap, before, after, now, clock->value);
                QueueDisplay();
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void Register()
    {
        Resolve();
        if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
            events->AddEventSink<RE::TESEquipEvent>(EquipSink::GetSingleton());
            spdlog::info("FOOD: TESEquipEvent sink registered.");
        }
    }

    std::shared_ptr<const CardKinds> CardItems()
    {
        const std::scoped_lock lock(g_lists_mutex);
        Current();
        auto& lists = L();
        if (!lists.card_items) {
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data) {
                return {};
            }
            auto kinds = std::make_shared<CardKinds>();
            for (const auto* item : data->GetFormArray<RE::AlchemyItem>()) {
                if (item) {
                    const auto kind = KindOf(*item, lists);
                    if (kind == Mapper::HotKind::Food || kind == Mapper::HotKind::Drink || kind == Mapper::HotKind::Alcohol) {
                        kinds->emplace(item->GetFormID(), kind);
                    }
                }
            }
            lists.card_items = std::move(kinds);
        }
        return lists.card_items;
    }

    Mapper::HotClocks CardClocks()
    {
        const auto& forms = Resolve();
        const auto until = [](const RE::TESGlobal* clock) -> std::optional<float> {
            return clock ? std::optional{clock->value} : std::nullopt;
        };
        return {NowHours(), until(forms.food_until), until(forms.drink_until), until(forms.alcohol_until)};
    }

    Now Read()
    {
        Now out;
        auto& f = Resolve();
        const bool enabled = Config::Get().Mapper().comida_ligado;
        const float now = NowHours();
        const auto left = [enabled, now](RE::TESGlobal* clock) {
            if (!clock) {
                return 0.0f;
            }
            const float hours = enabled ? Mapper::HotHoursLeft(clock->value, now) : 0.0f;
            if (hours == 0.0f && (!enabled || std::isfinite(now)) && clock->value != 0.0f) {
                clock->value = 0.0f;
            }
            return hours;
        };
        out.food_left = left(f.food_until);
        out.drink_left = left(f.drink_until);
        out.alcohol_left = left(f.alcohol_until);
        out.food = out.food_left > 0.0f;
        out.drink = out.drink_left > 0.0f;
        out.alcohol = out.alcohol_left > 0.0f;
        auto& was = Was();
        if (was.food && !out.food) {
            spdlog::info("FOOD end kind=food now={:.3f}", now);
        }
        if (was.drink && !out.drink) {
            spdlog::info("FOOD end kind=drink now={:.3f}", now);
        }
        if (was.alcohol && !out.alcohol) {
            spdlog::info("FOOD end kind=alcohol now={:.3f}", now);
        }
        was.food = out.food;
        was.drink = out.drink;
        was.alcohol = out.alcohol;
        return out;
    }

    void Reset()
    {
        Was() = {};
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto& forms = Resolve();
        if (player && forms.legacy_spell && player->HasSpell(forms.legacy_spell)) {
            player->RemoveSpell(forms.legacy_spell);
        }
        const Now hot = Read();
        QueueDisplay();
        spdlog::info("FOOD load food_left={:.2f} drink_left={:.2f} alcohol_left={:.2f}", hot.food_left, hot.drink_left,
            hot.alcohol_left);
    }

    void RefreshDisplay(RE::PlayerCharacter* player, const Now& hot, std::optional<float> warmth, bool counts)
    {
        if (!player) {
            return;
        }
        auto& f = Resolve();
        if (!f.spell) {
            return;
        }
        const float hours = (std::max)({ hot.food_left, hot.drink_left, hot.alcohol_left });
        auto* active = FindDisplay(*player, f);
        if (hours <= 0.0f || !Config::Get().Visual().efeito_estagio_ligado) {
            if (active) {
                active->Dispel(true);
            }
            return;
        }
        const auto* calendar = RE::Calendar::GetSingleton();
        const float seconds = Mapper::WarmInsideDisplaySeconds(hours, calendar ? calendar->GetTimescale() : 0.0f);
        const auto text = Mapper::WarmInsideText(hot.food_left, hot.drink_left, warmth, counts, hot.alcohol_left);
        if (f.text != text) {
            f.text = text;
            f.effect->magicItemDescription = f.text.c_str();
        }
        if (active) {
            if (std::abs((active->duration - active->elapsedSeconds) - seconds) > 0.5f) {
                active->duration = active->elapsedSeconds + seconds;
            }
            return;
        }
        auto* caster = player->GetMagicCaster(RE::MagicSystem::CastingSource::kInstant);
        if (caster && !f.spell->effects.empty() && f.spell->effects[0]) {
            f.spell->effects[0]->effectItem.duration = static_cast<std::uint32_t>((std::max)(1.0f, std::ceil(seconds)));
            caster->CastSpellImmediate(f.spell, false, player, 1.0f, false, 0.0f, player);
            spdlog::info("FOOD timed display cast {:08X} hours={:.3f} seconds={:.2f}",
                f.spell->GetFormID(), hours, seconds);
        }
    }
}
