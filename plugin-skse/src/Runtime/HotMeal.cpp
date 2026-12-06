#include "Runtime/HotMeal.h"

#include "Mapper/CampPluginIds.inc"
#include "Mapper/Food.h"
#include "Runtime/Config.h"

#include <cmath>
#include <limits>
#include <unordered_set>

namespace Longwinter::Runtime::HotMeal
{
    namespace
    {
        struct Forms
        {
            bool resolved = false;
            RE::TESGlobal* food_until = nullptr;
            RE::TESGlobal* drink_until = nullptr;
            RE::SpellItem* spell = nullptr;
            RE::EffectSetting* effect = nullptr;
            std::string text; // the description last written
        };

        struct Lists
        {
            bool built = false;
            std::string food_text;
            std::string drink_text;
            std::unordered_set<RE::FormID> food;
            std::unordered_set<RE::FormID> drink;
        };

        struct Seen
        {
            bool food = false;
            bool drink = false;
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
            f.spell = handler->LookupForm<RE::SpellItem>(LW_HOT_SPELL, LW_CORE_PLUGIN_NAME);
            f.effect = handler->LookupForm<RE::EffectSetting>(LW_HOT_EFFECT, LW_CORE_PLUGIN_NAME);
            if (!f.spell || !f.effect) {
                f.spell = nullptr;
                f.effect = nullptr;
            }
            spdlog::info("FOOD forms food_clock={:d} drink_clock={:d} effect={:d} in {}", f.food_until != nullptr,
                f.drink_until != nullptr, f.spell != nullptr, LW_CORE_PLUGIN_NAME);
            return f;
        }

        float NowHours()
        {
            auto* calendar = RE::Calendar::GetSingleton();
            return calendar ? calendar->GetHoursPassed() : std::numeric_limits<float>::quiet_NaN();
        }

        void BuildSet(const std::string& text, std::unordered_set<RE::FormID>& out, const char* what)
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
            if (!l.built || l.food_text != mapper.comida_lista || l.drink_text != mapper.bebida_lista) {
                l.built = true;
                l.food_text = mapper.comida_lista;
                l.drink_text = mapper.bebida_lista;
                BuildSet(l.food_text, l.food, "food");
                BuildSet(l.drink_text, l.drink, "drink");
            }
            return l;
        }

        Mapper::HotKind KindOf(RE::FormID id)
        {
            const Lists& l = Current();
            if (l.food.contains(id)) {
                return Mapper::HotKind::Food;
            }
            if (l.drink.contains(id)) {
                return Mapper::HotKind::Drink;
            }
            return Mapper::HotKind::None;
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
                const Mapper::HotKind kind = KindOf(a_event->baseObject);
                if (kind == Mapper::HotKind::None) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                const auto& mapper = Config::Get().Mapper();
                if (!mapper.comida_ligado) {
                    spdlog::info("FOOD eat item={:08X} name=\"{}\" kind={} ignored=off", a_event->baseObject, item->GetName(),
                        Mapper::ToString(kind));
                    return RE::BSEventNotifyControl::kContinue;
                }
                auto& f = Resolve();
                RE::TESGlobal* clock = kind == Mapper::HotKind::Food ? f.food_until : f.drink_until;
                const float now = NowHours();
                if (!clock || !std::isfinite(now)) {
                    spdlog::warn("FOOD eat item={:08X} kind={} no clock or calendar", a_event->baseObject, Mapper::ToString(kind));
                    return RE::BSEventNotifyControl::kContinue;
                }
                const bool food = kind == Mapper::HotKind::Food;
                const float hours = food ? mapper.comida_horas : mapper.bebida_horas;
                const float cap = food ? mapper.comida_teto_horas : mapper.bebida_teto_horas;
                const float before = Mapper::HotHoursLeft(clock->value, now);
                clock->value = Mapper::RenewHotUntil(clock->value, now, hours, cap);
                const float after = Mapper::HotHoursLeft(clock->value, now);
                spdlog::info("FOOD eat item={:08X} name=\"{}\" kind={} effect=WarmInside warmth={:.1f} hours={:.2f} cap={:.2f}"
                             " left_before={:.2f} left_after={:.2f} now={:.3f} until={:.3f}",
                    a_event->baseObject, item->GetName(), Mapper::ToString(kind), food ? mapper.comida_calor : mapper.bebida_calor,
                    hours, cap, before, after, now, clock->value);
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void Register()
    {
        Resolve();
        if (!Mapper::kWarmMealsInRelease) {
            spdlog::info("FOOD disabled in this release.");
            return;
        }
        if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
            events->AddEventSink<RE::TESEquipEvent>(EquipSink::GetSingleton());
            spdlog::info("FOOD: TESEquipEvent sink registered.");
        }
    }

    Now Read()
    {
        Now out;
        auto& f = Resolve();
        if (!Mapper::kWarmMealsInRelease) {
            if (f.food_until) {
                f.food_until->value = 0.0f;
            }
            if (f.drink_until) {
                f.drink_until->value = 0.0f;
            }
            return out;
        }
        const float now = NowHours();
        if (std::isfinite(now)) {
            out.food_left = f.food_until ? Mapper::HotHoursLeft(f.food_until->value, now) : 0.0f;
            out.drink_left = f.drink_until ? Mapper::HotHoursLeft(f.drink_until->value, now) : 0.0f;
        }
        out.food = out.food_left > 0.0f;
        out.drink = out.drink_left > 0.0f;
        auto& was = Was();
        if (was.food && !out.food) {
            spdlog::info("FOOD end kind=food now={:.3f}", now);
        }
        if (was.drink && !out.drink) {
            spdlog::info("FOOD end kind=drink now={:.3f}", now);
        }
        was.food = out.food;
        was.drink = out.drink;
        return out;
    }

    void Show(RE::PlayerCharacter* player, const std::string& text)
    {
        if (!player) {
            return;
        }
        auto& f = Resolve();
        if (!f.spell) {
            return;
        }
        const bool has = player->HasSpell(f.spell);
        if (!Mapper::kWarmMealsInRelease || text.empty()) {
            if (has) {
                player->RemoveSpell(f.spell);
                spdlog::info("FOOD effect off {:08X}", f.spell->GetFormID());
            }
            return;
        }
        // The description is read when the menu draws: written before the
        // ability goes on, and whenever the text changes (D170).
        if (f.text != text) {
            f.text = text;
            f.effect->magicItemDescription = f.text.c_str();
        }
        if (!has) {
            player->AddSpell(f.spell);
            spdlog::info("FOOD effect on {:08X} \"{}\"", f.spell->GetFormID(), f.text);
        }
    }
}