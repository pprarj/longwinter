#include "Runtime/Magic.h"

#include "Mapper/CampPluginIds.inc"
#include "Runtime/Camp.h"
#include "Runtime/Visual.h"

#include <mutex>
#include <unordered_map>
#include <vector>

namespace Longwinter::Runtime::Magic
{
    namespace
    {
        struct Forms
        {
            bool ready = false;
            std::unordered_map<RE::FormID, const Mapper::MagicCatalogEntry*> by_effect;
            std::unordered_map<RE::FormID, const Mapper::MagicCatalogEntry*> by_spell;
            std::mutex relief_lock;
            std::vector<const Mapper::MagicCatalogEntry*> relief;
        };

        Forms& F()
        {
            static Forms forms;
            return forms;
        }

        // TESSpellCastEvent: `spell` is a FormID and `object` the caster
        // (TESSpellCastEvent.h:13-14, commonlib-scout 2026-09-25).
        //
        // LOG ONLY - it acts on nothing, so a cast that raises both events
        // applies once. It stays beside the effect sink as the witness of D107:
        // with it, a cast of ours by hand logs 'MAGIC cast' AND 'MAGIC applied',
        // and a Papyrus Spell.Cast logs only the second.
        class CastSink final : public RE::BSTEventSink<RE::TESSpellCastEvent>
        {
        public:
            static CastSink* GetSingleton()
            {
                static CastSink sink;
                return &sink;
            }

            RE::BSEventNotifyControl ProcessEvent(const RE::TESSpellCastEvent* a_event, RE::BSTEventSource<RE::TESSpellCastEvent>*) override
            {
                auto& forms = F();
                if (!a_event || !forms.ready || !a_event->object) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                const RE::FormID caster = a_event->object->GetFormID();
                const auto it = forms.by_spell.find(a_event->spell);
                if (it == forms.by_spell.end()) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                const Mapper::MagicCatalogEntry* entry = it->second;
                spdlog::info("MAGIC cast caster={:08X} spell={} form={:08X} line={} tier={}", caster, entry->editor_id,
                    a_event->spell, Mapper::ToString(entry->line), Mapper::ToString(entry->tier));
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        // TESMagicEffectApplyEvent: `target` and `caster` are references and
        // `magicEffect` a FormID (TESMagicEffectApplyEvent.h:13-15).
        //
        // The instant lines act on the EFFECT reaching the player, and not on
        // the spell cast event, and that was measured (Fase 5, Etapa C, D107):
        // a Spell.Cast from Papyrus applied the effect and no 'MAGIC cast' line
        // came out in five casts (the cast sink above is kept to tell that apart
        // from a sink that never receives). Anything that casts through
        // a script (another mod, a hotkey, the harness) would have left the
        // relief, the drink and the shelters silent. Every effect of ours is
        // Self, so the one who receives is the one who cast.
        class EffectSink final : public RE::BSTEventSink<RE::TESMagicEffectApplyEvent>
        {
        public:
            static EffectSink* GetSingleton()
            {
                static EffectSink sink;
                return &sink;
            }

            RE::BSEventNotifyControl ProcessEvent(const RE::TESMagicEffectApplyEvent* a_event,
                RE::BSTEventSource<RE::TESMagicEffectApplyEvent>*) override
            {
                auto& forms = F();
                if (!a_event || !forms.ready || !a_event->target) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                auto* player = RE::PlayerCharacter::GetSingleton();
                if (a_event->target.get() != player) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                const auto it = forms.by_effect.find(a_event->magicEffect);
                if (it == forms.by_effect.end()) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                const Mapper::MagicCatalogEntry* entry = it->second;
                spdlog::info("MAGIC applied spell={} effect={:08X} line={} tier={}", entry->editor_id, a_event->magicEffect,
                    Mapper::ToString(entry->line), Mapper::ToString(entry->tier));

                switch (entry->line) {
                case Mapper::MagicLine::Soothe:
                case Mapper::MagicLine::Drink:
                    {
                        std::scoped_lock lock(forms.relief_lock);
                        forms.relief.push_back(entry);
                    }
                    // The relief waits for the tick; the drinking animation
                    // plays when the effect lands, or it would come seconds late.
                    if (entry->line == Mapper::MagicLine::Drink) {
                        Visual::QueueDrink();
                    }
                    break;
                case Mapper::MagicLine::Shelter:
                    // Outside the event dispatch, as the camp powers do:
                    // placing and deleting references in the middle of it is
                    // not the place.
                    if (const auto* tasks = SKSE::GetTaskInterface()) {
                        const Mapper::ConjuredShelter kind = Mapper::ShelterKindOf(*entry);
                        tasks->AddTask([kind]() {
                            if (auto* p = RE::PlayerCharacter::GetSingleton()) {
                                Camp::ConjureShelter(p, kind, "spell");
                            }
                        });
                    }
                    break;
                default:
                    break; // the lasting lines are read off the active effects
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void Initialize()
    {
        auto& forms = F();
        forms.ready = false;
        forms.by_effect.clear();
        forms.by_spell.clear();
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler) {
            spdlog::error("Magic: TESDataHandler unavailable - spells disabled.");
            return;
        }
        int missing = 0;
        for (const auto& entry : Mapper::MagicCatalog()) {
            const auto* effect = handler->LookupForm<RE::EffectSetting>(entry.effect_local, LW_CORE_PLUGIN_NAME);
            const auto* spell = handler->LookupForm<RE::SpellItem>(entry.spell_local, LW_CORE_PLUGIN_NAME);
            if (!effect || !spell) {
                ++missing;
                spdlog::warn("Magic: {} (effect {:03X}, spell {:03X}) not found in {}.", entry.editor_id, entry.effect_local,
                    entry.spell_local, LW_CORE_PLUGIN_NAME);
                continue;
            }
            forms.by_effect[effect->GetFormID()] = &entry;
            forms.by_spell[spell->GetFormID()] = &entry;
        }
        forms.ready = missing == 0;
        spdlog::info("Magic: {} of {} spells resolved - {}.", Mapper::MagicCatalog().size() - missing,
            Mapper::MagicCatalog().size(), forms.ready ? "ready" : "DISABLED");

        if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
            events->AddEventSink<RE::TESMagicEffectApplyEvent>(EffectSink::GetSingleton());
            events->AddEventSink<RE::TESSpellCastEvent>(CastSink::GetSingleton());
            spdlog::info("Magic: TESMagicEffectApplyEvent and TESSpellCastEvent sinks registered.");
        }
    }

    void Reset()
    {
        auto& forms = F();
        std::scoped_lock lock(forms.relief_lock);
        forms.relief.clear();
    }

    Mapper::ActiveMagic ReadActive(RE::Actor* actor)
    {
        const auto& forms = F();
        if (!forms.ready || !actor) {
            return {};
        }
        RE::MagicTarget* target = actor->AsMagicTarget();
        if (!target) {
            return {};
        }
        RE::BSSimpleList<RE::ActiveEffect*>* list = target->GetActiveEffectList();
        if (!list) {
            return {};
        }
        // The list is the game's, and is not kept between ticks.
        std::vector<const Mapper::MagicCatalogEntry*> active;
        for (RE::ActiveEffect* effect : *list) {
            if (!effect || effect->flags.any(RE::ActiveEffect::Flag::kDispelled)
                || effect->flags.any(RE::ActiveEffect::Flag::kInactive)) {
                continue;
            }
            const RE::EffectSetting* base = effect->GetBaseObject();
            if (!base) {
                continue;
            }
            if (const auto it = forms.by_effect.find(base->GetFormID()); it != forms.by_effect.end()) {
                active.push_back(it->second);
            }
        }
        return Mapper::ActiveMagicOf(active);
    }

    std::vector<const Mapper::MagicCatalogEntry*> TakeRelief()
    {
        auto& forms = F();
        std::scoped_lock lock(forms.relief_lock);
        std::vector<const Mapper::MagicCatalogEntry*> out;
        out.swap(forms.relief);
        return out;
    }
}
