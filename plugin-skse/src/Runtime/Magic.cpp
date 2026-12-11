#include "Runtime/Magic.h"

#include "Mapper/CampPluginIds.inc"
#include "Runtime/Camp.h"
#include "Runtime/ExternalMagic.h"
#include "Runtime/Visual.h"

#include <array>
#include <atomic>
#include <cmath>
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
            NativeMagicIndex by_effect;
            NativeMagicIndex by_spell;
            Mapper::ExternalMagicCatalog external;
            std::mutex relief_lock;
            std::vector<const Mapper::MagicCatalogEntry*> relief;
            Mapper::DraughtCooldown draught; // guarded by relief_lock
            // D288: the vanilla MagicDamageFire keyword, and the hits counted
            // since the tick took them (under relief_lock).
            const RE::BGSKeyword* fire_keyword = nullptr;
            int fire_hits = 0;
            // D292: each spell of ours, and what was last written on it.
            std::vector<std::pair<const Mapper::MagicCatalogEntry*, RE::SpellItem*>> spells;
            std::array<std::atomic_uint, 2> pending_shelters{};
            std::atomic_uint load_generation{ 0 };
            std::vector<Mapper::ShownValues> shown;
            // D314: the Soothe effects and the skill usage multiplier the
            // plugin gave each; whether they give experience now.
            std::vector<std::pair<RE::EffectSetting*, float>> soothe_xp;
            bool soothe_xp_on = true;
            // D346: the lasting lines' effects, their plugin multiplier and
            // line; what each line gives now.
            struct RecastEffect
            {
                RE::EffectSetting* effect = nullptr;
                float mult = 0.0f;
                Mapper::MagicLine line = Mapper::MagicLine::Skin;
            };
            std::vector<RecastEffect> recast_xp;
            Mapper::RecastXp recast_on{};
        };

        Forms& F()
        {
            static Forms forms;
            return forms;
        }

        // D290: the Resist Frost an active effect adds, when it comes from a
        // potion, a spell or an ingredient - the temporary kind. A race
        // ability, a worn enchantment or a disease is left out: those are the
        // balance the model was tuned with. Weakness to frost subtracts.
        float TemporaryResistFrost(const RE::ActiveEffect* effect, const RE::EffectSetting* base)
        {
            using Archetype = RE::EffectSetting::Archetype;
            const Archetype archetype = base->GetArchetype();
            if (archetype != Archetype::kValueModifier && archetype != Archetype::kPeakValueModifier
                && archetype != Archetype::kDualValueModifier) {
                return 0.0f;
            }
            if (base->data.primaryAV != RE::ActorValue::kResistFrost || !effect->spell) {
                return 0.0f;
            }
            switch (effect->spell->GetSpellType()) {
            case RE::MagicSystem::SpellType::kSpell:
            case RE::MagicSystem::SpellType::kPotion:
            case RE::MagicSystem::SpellType::kIngredient:
            case RE::MagicSystem::SpellType::kLeveledSpell:
                break;
            default:
                return 0.0f;
            }
            const float magnitude = std::isfinite(effect->magnitude) ? effect->magnitude : 0.0f;
            return base->data.flags.all(RE::EffectSetting::EffectSettingData::Flag::kDetrimental) ? -magnitude : magnitude;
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
                const auto* entry = it != forms.by_spell.end() ? it->second : forms.external.FindSpell(a_event->spell);
                if (!entry) {
                    return RE::BSEventNotifyControl::kContinue;
                }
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
                const bool native = it != forms.by_effect.end();
                if (!native) {
                    // D288: fire damage received dries - counted here, the
                    // wetness moves in the tick (lock, floor, water).
                    if (forms.fire_keyword) {
                        const auto* base = RE::TESForm::LookupByID<RE::EffectSetting>(a_event->magicEffect);
                        if (base && base->HasKeyword(forms.fire_keyword)) {
                            std::scoped_lock lock(forms.relief_lock);
                            ++forms.fire_hits;
                        }
                    }
                }
                const auto* entry = native ? it->second : forms.external.FindApplied(a_event->magicEffect);
                if (!entry) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                switch (entry->line) {
                case Mapper::MagicLine::Drink:
                case Mapper::MagicLine::Soothe:
                case Mapper::MagicLine::Dry: // D287: the steam dry moves the carried wetness in the tick
                    {
                        const bool draught = native && entry->line == Mapper::MagicLine::Drink;
                        unsigned int generation;
                        {
                            std::scoped_lock lock(forms.relief_lock);
                            if (draught && !forms.draught.TryAccept(Mapper::DraughtCooldown::Clock::now())) {
                                spdlog::info("MAGIC draught blocked cooldown=60s");
                                return RE::BSEventNotifyControl::kContinue;
                            }
                            forms.relief.push_back(entry);
                            generation = forms.load_generation.load();
                        }
                        // The animation can start before the tick, but must not cross a save load.
                        if (const auto* tasks = draught ? SKSE::GetTaskInterface() : nullptr) {
                            tasks->AddTask([generation] {
                                if (generation == F().load_generation.load()) {
                                    Visual::PlayDrinkOnGameThread();
                                }
                            });
                        }
                    }
                    break;
                case Mapper::MagicLine::Shelter:
                    // Outside the event dispatch, as the camp powers do:
                    // placing and deleting references in the middle of it is
                    // not the place.
                    if (const auto* tasks = SKSE::GetTaskInterface()) {
                        const Mapper::ConjuredShelter kind = Mapper::ShelterKindOf(*entry);
                        const auto slot = static_cast<std::size_t>(kind);
                        const auto generation = forms.load_generation.load();
                        ++forms.pending_shelters[slot];
                        tasks->AddTask([kind, slot, generation]() {
                            auto& runtime = F();
                            if (generation != runtime.load_generation.load()) {
                                return;
                            }
                            if (auto* p = RE::PlayerCharacter::GetSingleton()) {
                                Camp::ConjureShelter(p, kind, "spell");
                            }
                            --runtime.pending_shelters[slot];
                            ReconcileShelterEffects("cast_result");
                        });
                    }
                    break;
                case Mapper::MagicLine::Skin:
                case Mapper::MagicLine::Wind:
                case Mapper::MagicLine::Ward:
                    if (native) {
                        // D346: on at once, so a second cast before the next
                        // tick gives nothing either; the tick gives it back.
                        Mapper::RecastXp xp = forms.recast_on;
                        (entry->line == Mapper::MagicLine::Skin ? xp.skin : (entry->line == Mapper::MagicLine::Wind ? xp.cooling : xp.ward)) = false;
                        SetRecastXp(xp, "applied");
                    }
                    break; // the lasting lines are read off the active effects
                default:
                    break;
                }
                spdlog::info("MAGIC applied spell={} effect={:08X} line={} tier={}", entry->editor_id, a_event->magicEffect,
                    Mapper::ToString(entry->line), Mapper::ToString(entry->tier));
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
        {
            std::scoped_lock lock(forms.relief_lock);
            forms.relief.clear();
        }
        forms.external = {};
        forms.spells.clear();
        forms.shown.clear();
        forms.soothe_xp.clear();
        forms.soothe_xp_on = true;
        forms.recast_xp.clear();
        forms.recast_on = {};
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler) {
            spdlog::error("Magic: TESDataHandler unavailable - spells disabled.");
            return;
        }
        int missing = 0;
        for (const auto& entry : Mapper::MagicCatalog()) {
            auto* effect = handler->LookupForm<RE::EffectSetting>(entry.effect_local, LW_CORE_PLUGIN_NAME);
            auto* spell = handler->LookupForm<RE::SpellItem>(entry.spell_local, LW_CORE_PLUGIN_NAME);
            if (!effect || !spell) {
                ++missing;
                spdlog::warn("Magic: {} (effect {:03X}, spell {:03X}) not found in {}.", entry.editor_id, entry.effect_local,
                    entry.spell_local, LW_CORE_PLUGIN_NAME);
                continue;
            }
            forms.by_effect[effect->GetFormID()] = &entry;
            forms.by_spell[spell->GetFormID()] = &entry;
            forms.spells.emplace_back(&entry, spell);
            if (entry.line == Mapper::MagicLine::Shelter) {
                effect->data.skillUsageMult = 0.0f;
                spdlog::info("MAGIC shelter ritual spell={} two_handed={:d} charge={:.2f}",
                    entry.editor_id, spell->IsTwoHanded(), spell->data.chargeTime);
            }
            if (entry.line == Mapper::MagicLine::Skin || entry.line == Mapper::MagicLine::Wind
                || entry.line == Mapper::MagicLine::Ward) {
                if (auto* lasting = handler->LookupForm<RE::EffectSetting>(entry.effect_local, LW_CORE_PLUGIN_NAME)) {
                    forms.recast_xp.push_back({ lasting, lasting->data.skillUsageMult, entry.line });
                }
            }
            if (entry.line == Mapper::MagicLine::Soothe) {
                if (auto* soothe = handler->LookupForm<RE::EffectSetting>(entry.effect_local, LW_CORE_PLUGIN_NAME)) {
                    forms.soothe_xp.emplace_back(soothe, soothe->data.skillUsageMult);
                }
            }
        }
        // D288: MagicDamageFire, Skyrim.esm 01CEAD (read in the houseCARL DEV).
        forms.fire_keyword = handler->LookupForm<RE::BGSKeyword>(0x01CEAD, "Skyrim.esm");
        spdlog::info("Magic: fire keyword MagicDamageFire {} - fire damage {} dry you.",
            forms.fire_keyword ? "found" : "NOT found", forms.fire_keyword ? "will" : "will not");
        forms.ready = missing == 0;
        if (forms.ready) {
            ReadExternalCatalogs(*handler, forms.by_effect, forms.by_spell, forms.external);
        }
        spdlog::info("Magic: {} of {} spells resolved - {}.", Mapper::MagicCatalog().size() - missing,
            Mapper::MagicCatalog().size(), forms.ready ? "ready" : "DISABLED");

        if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
            events->AddEventSink<RE::TESMagicEffectApplyEvent>(EffectSink::GetSingleton());
            events->AddEventSink<RE::TESSpellCastEvent>(CastSink::GetSingleton());
            spdlog::info("Magic: TESMagicEffectApplyEvent and TESSpellCastEvent sinks registered.");
        }
    }

    void SetSootheXp(bool on)
    {
        auto& forms = F();
        if (on == forms.soothe_xp_on) {
            return;
        }
        forms.soothe_xp_on = on;
        for (auto& [effect, mult] : forms.soothe_xp) {
            effect->data.skillUsageMult = on ? mult : 0.0f;
        }
        spdlog::info("MAGIC soothe_xp on={:d} effects={}", on, forms.soothe_xp.size());
    }

    void SetRecastXp(const Mapper::RecastXp& xp, const char* source)
    {
        auto& forms = F();
        if (xp == forms.recast_on) {
            return;
        }
        forms.recast_on = xp;
        for (auto& r : forms.recast_xp) {
            const bool on = r.line == Mapper::MagicLine::Skin ? xp.skin : (r.line == Mapper::MagicLine::Wind ? xp.cooling : xp.ward);
            r.effect->data.skillUsageMult = on ? r.mult : 0.0f;
        }
        spdlog::info("MAGIC recast_xp skin={:d} wind={:d} ward={:d} effects={} source={}", xp.skin, xp.cooling, xp.ward,
            forms.recast_xp.size(), source ? source : "?");
    }

    void Reset()
    {
        SetSootheXp(true);
        SetRecastXp({}, "reset");
        auto& forms = F();
        std::scoped_lock lock(forms.relief_lock);
        ++forms.load_generation;
        for (auto& pending : forms.pending_shelters) {
            pending = 0;
        }
        forms.relief.clear();
        forms.draught = {};
        forms.fire_hits = 0;
    }

    void ReconcileShelterEffects(const char* source)
    {
        const auto& forms = F();
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* target = player ? player->AsMagicTarget() : nullptr;
        auto* effects = forms.ready && target ? target->GetActiveEffectList() : nullptr;
        if (!effects) {
            return;
        }
        std::vector<RE::ActiveEffect*> orphaned;
        for (auto* effect : *effects) {
            const auto* base = effect ? effect->GetBaseObject() : nullptr;
            if (!base || !effect->spell || effect->flags.any(RE::ActiveEffect::Flag::kDispelled)) {
                continue;
            }
            const auto entry = forms.by_effect.find(base->GetFormID());
            if (entry == forms.by_effect.end() || entry->second->line != Mapper::MagicLine::Shelter) {
                continue;
            }
            const auto spell = forms.by_spell.find(effect->spell->GetFormID());
            if (spell == forms.by_spell.end() || spell->second != entry->second) {
                continue;
            }
            const auto kind = Mapper::ShelterKindOf(*entry->second);
            if (!forms.pending_shelters[static_cast<std::size_t>(kind)].load() && !Camp::HasConjuredShelter(kind)) {
                orphaned.push_back(effect);
            }
        }
        for (auto* effect : orphaned) {
            spdlog::info("MAGIC shelter effect dispelled spell={:08X} effect={:08X} source={}", effect->spell->GetFormID(),
                effect->GetBaseObject()->GetFormID(), source);
            effect->Dispel(true);
        }
    }

    Mapper::ActiveMagic ReadActive(RE::Actor* actor, Mapper::RecastXp& native_recast)
    {
        native_recast = {};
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
        Mapper::ActiveMagic out;
        Mapper::ActiveMagic native;
        float resist_frost = 0.0f; // D290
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
                Mapper::AddActiveMagic(native, *it->second);
                Mapper::AddActiveMagic(out, *it->second);
            } else if (const auto* entry = forms.external.FindActive(base->GetFormID(),
                           effect->spell ? effect->spell->GetFormID() : 0)) {
                Mapper::AddActiveMagic(out, *entry);
            }
            resist_frost += TemporaryResistFrost(effect, base);
        }
        native_recast = Mapper::RecastGivesXp(native);
        out.resist_frost = resist_frost;
        return out;
    }

    std::vector<const Mapper::MagicCatalogEntry*> TakeRelief()
    {
        auto& forms = F();
        std::scoped_lock lock(forms.relief_lock);
        std::vector<const Mapper::MagicCatalogEntry*> out;
        out.swap(forms.relief);
        return out;
    }

    int TakeFireHits()
    {
        auto& forms = F();
        std::scoped_lock lock(forms.relief_lock);
        const int hits = forms.fire_hits;
        forms.fire_hits = 0;
        return hits;
    }

    void SyncShown(const Mapper::MapperParams& params)
    {
        auto& forms = F();
        if (!forms.ready) {
            return;
        }
        const auto* calendar = RE::Calendar::GetSingleton();
        const float timescale = calendar ? calendar->GetTimescale() : 20.0f;
        forms.shown.resize(forms.spells.size(), Mapper::ShownValues{ -2.0f, -2 });
        for (std::size_t i = 0; i < forms.spells.size(); ++i) {
            const auto [entry, spell] = forms.spells[i];
            if (!spell || spell->effects.empty() || !spell->effects[0]) {
                continue;
            }
            const Mapper::ShownValues values = Mapper::ShownValuesOf(*entry, params, timescale);
            if (values.magnitude == forms.shown[i].magnitude && values.duration == forms.shown[i].duration) {
                continue;
            }
            forms.shown[i] = values;
            RE::Effect* effect = spell->effects[0];
            if (values.magnitude >= 0.0f) {
                effect->effectItem.magnitude = values.magnitude;
            }
            if (values.duration >= 0) {
                effect->effectItem.duration = static_cast<std::uint32_t>(values.duration);
            }
            spdlog::info("MAGIC shown spell={} mag={:.0f} dur={} timescale={:.1f}", entry->editor_id, values.magnitude,
                values.duration, timescale);
        }
    }
}
