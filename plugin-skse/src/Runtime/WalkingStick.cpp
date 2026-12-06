#include "Runtime/WalkingStick.h"

#include "Apply/StageEffect.h"
#include "Apply/WalkingStick.h"
#include "Mapper/CampPluginIds.inc"

#include <optional>

namespace Longwinter::Runtime::WalkingStick
{
    namespace
    {
        struct Observation
        {
            RE::FormID matched = 0;
            RE::FormID shield = 0;
            RE::FormID hand = 0;
            bool drawn = false;
            bool combat = false;
            bool carried = false;
            int active = 0;
            bool operator==(const Observation&) const = default;
        };

        std::optional<Observation> last;
        int missing_samples = 0;

        struct StickForms
        {
            RE::FormID core = 0;
            RE::FormID studio = 0;
        };

        StickForms FindSticks(RE::TESDataHandler& handler)
        {
            // The author's preview profile can still carry the original
            // shield from Arts. Match the two exact FormKeys independently.
            const auto* core = handler.LookupForm<RE::TESObjectARMO>(LW_WALKING_STICK_ARMOR, LW_CORE_PLUGIN_NAME);
            const auto* studio = handler.LookupForm<RE::TESObjectARMO>(0x83C, "LW_Fur_Studio_Preview.esp");
            return { core ? core->GetFormID() : 0, studio ? studio->GetFormID() : 0 };
        }

        struct EffectReading : Apply::WalkingStickEffects
        {
            bool readable = false;
        };

        EffectReading ReadEffect(RE::PlayerCharacter* player, const RE::SpellItem* blessing)
        {
            EffectReading out;
            auto* target = player->AsMagicTarget();
            if (auto* effects = target ? target->GetActiveEffectList() : nullptr) {
                out.readable = true;
                for (const auto* effect : *effects) {
                    if (effect && effect->spell &&
                        !effect->flags.any(RE::ActiveEffect::Flag::kInactive, RE::ActiveEffect::Flag::kDispelled)) {
                        out.Observe(effect->spell->GetFormID(), blessing->GetFormID(), effect->magnitude);
                    }
                }
            }
            return out;
        }
    }

    void Update(RE::PlayerCharacter* player)
    {
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler || !player) {
            return;
        }
        static const StickForms sticks = FindSticks(*handler);
        static auto* const blessing = handler->LookupForm<RE::SpellItem>(LW_WALKING_STICK_SPELL, LW_CORE_PLUGIN_NAME);
        if (!sticks.core || !blessing) {
            return;
        }

        Observation observed;
        const auto* left = player->GetEquippedObject(true);
        observed.hand = left ? left->GetFormID() : 0;
        const auto* state = player->AsActorState();
        observed.drawn = state && state->IsWeaponDrawn();
        if (const auto& biped = player->GetBiped(false)) {
            const auto* shield = biped->GetShieldObject();
            observed.shield = shield && shield->item ? shield->item->GetFormID() : 0;
        }
        // Same count + worn-extra contract as OAR IsWorn. Biped and hand
        // are diagnostic because sheathing and 3D reload can defer that layer.
        const auto worn = player->GetInventory([](const RE::TESBoundObject& object) {
            return Apply::IsWalkingStick(object.GetFormID(), sticks.core, sticks.studio);
        });
        for (const auto& [item, data] : worn) {
            const auto& [count, entry] = data;
            const auto id = item->GetFormID();
            if (Apply::WornWalkingStick(id, sticks.core, sticks.studio, count, entry && entry->IsWorn())) {
                observed.matched = id;
                if (observed.matched == observed.shield || id == sticks.core) {
                    break;
                }
            }
        }
        const bool equipped = observed.matched != 0;
        observed.combat = player->IsInCombat();
        const bool wanted = equipped && !observed.combat && !player->IsDead();
        const bool owned = player->HasSpell(blessing);
        auto effect = (owned || wanted || (last && last->active)) ? ReadEffect(player, blessing) : EffectReading{};
        const auto action = Apply::PlanCarry(true, owned, wanted);
        bool repaired = false;
        constexpr int kWaitForEffectSamples = 5; // allow the VM/actor to restore a carried ability after load
        if (!wanted || !owned || effect.active) {
            missing_samples = 0;
        } else if (effect.readable && missing_samples < kWaitForEffectSamples && ++missing_samples == kWaitForEffectSamples) {
            player->RemoveSpell(blessing);
            player->AddSpell(blessing);
            repaired = true;
        }
        switch (action) {
        case Apply::CarryAction::Add: player->AddSpell(blessing); break;
        case Apply::CarryAction::Remove: player->RemoveSpell(blessing); break;
        default: break;
        }
        const bool changed = action == Apply::CarryAction::Add || action == Apply::CarryAction::Remove || repaired;
        if (changed) {
            effect = ReadEffect(player, blessing);
        }
        observed.carried = player->HasSpell(blessing);
        observed.active = effect.active;

        if (!last || *last != observed || changed) {
            const auto* owner = player->AsActorValueOwner();
            constexpr auto stamina = RE::ActorValue::kStamina;
            const float damage = player->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kDamage, stamina);
            const float temporary = player->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kTemporary, stamina);
            const float maximum = owner ? owner->GetActorValue(stamina) - damage : 0.0f;
            const float base = owner ? owner->GetBaseActorValue(stamina) : 0.0f;
            const float permanent = owner ? owner->GetPermanentActorValue(stamina) : 0.0f;
            spdlog::info("WALKING_STICK core={:08X} studio={:08X} worn={:08X} shield_biped={:08X} left={:08X} drawn={} combat={} "
                         "wanted={} carried={} active={} effect={:.2f} base={:.2f} permanent={:.2f} temporary={:.2f} maximum={:.2f} repaired={}",
                sticks.core, sticks.studio, observed.matched,
                observed.shield, observed.hand, observed.drawn, observed.combat, wanted, observed.carried,
                effect.active, effect.magnitude, base, permanent, temporary, maximum, repaired);
        }
        last = observed;
    }

    void ObserveEquip(RE::FormID item, bool equipped)
    {
        const auto* armor = RE::TESForm::LookupByID<RE::TESObjectARMO>(item);
        if (armor && armor->HasPartOf(RE::BGSBipedObjectForm::BipedObjectSlot::kShield)) {
            spdlog::info("WALKING_STICK shield event item={:08X} equipped={}", item, equipped);
        }
    }

    void Reset()
    {
        last.reset();
        missing_samples = 0;
    }
}
