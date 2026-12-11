#include "Runtime/StageEffect.h"

#include "Apply/StageEffect.h"
#include "Mapper/CampPluginIds.inc"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace Longwinter::Runtime::StageEffect
{
    namespace
    {
        using Engine::Thermal::Stage;

        constexpr std::size_t kStages = 10; // Stage::Morte .. Stage::Desmaio

        // The ability of each stage, by Stage index; 0 = the stage has none (Morno).
        constexpr std::array<std::uint32_t, kStages> kSpell = {
            LW_STAGE_SPELL_MORTE, LW_STAGE_SPELL_HIPOTERMIA, LW_STAGE_SPELL_CONGELANDO, LW_STAGE_SPELL_COMFRIO,
            LW_STAGE_SPELL_FRESCO, 0, LW_STAGE_SPELL_QUENTE, LW_STAGE_SPELL_SUPERAQUECIDO, LW_STAGE_SPELL_EXAUSTAO,
            LW_STAGE_SPELL_DESMAIO
        };
        constexpr std::array<std::uint32_t, kStages> kEffect = {
            LW_STAGE_EFFECT_MORTE, LW_STAGE_EFFECT_HIPOTERMIA, LW_STAGE_EFFECT_CONGELANDO, LW_STAGE_EFFECT_COMFRIO,
            LW_STAGE_EFFECT_FRESCO, 0, LW_STAGE_EFFECT_QUENTE, LW_STAGE_EFFECT_SUPERAQUECIDO, LW_STAGE_EFFECT_EXAUSTAO,
            LW_STAGE_EFFECT_DESMAIO
        };

        // The condition abilities, by Condition index.
        constexpr std::array<std::uint32_t, kConditionCount> kConditionSpell = {
            LW_COND_SPELL_FROSTBITE, LW_COND_SPELL_WET, LW_COND_SPELL_DEBT, LW_COND_SPELL_FROST_HEAD, LW_COND_SPELL_FROST_BODY,
            LW_COND_SPELL_FROST_HANDS, LW_COND_SPELL_FROST_FEET, LW_COND_SPELL_DAMAGE, LW_COND_SPELL_HEATSTROKE
        };
        constexpr std::array<std::uint32_t, kConditionCount> kConditionEffect = {
            LW_COND_EFFECT_FROSTBITE, LW_COND_EFFECT_WET, LW_COND_EFFECT_DEBT, LW_COND_EFFECT_FROST_HEAD, LW_COND_EFFECT_FROST_BODY,
            LW_COND_EFFECT_FROST_HANDS, LW_COND_EFFECT_FROST_FEET, LW_COND_EFFECT_DAMAGE, LW_COND_EFFECT_HEATSTROKE
        };

        struct Forms
        {
            bool resolved = false;
            bool usable = false;
            std::array<RE::SpellItem*, kStages> spell{};
            std::array<RE::EffectSetting*, kStages> effect{};
            std::array<std::string, kStages> text{}; // the description last written
            // The conditions resolve on their own: a plugin from before them
            // keeps the stage effects working.
            bool conditions_usable = false;
            std::array<RE::SpellItem*, kConditionCount> cond_spell{};
            std::array<RE::EffectSetting*, kConditionCount> cond_effect{};
            std::array<std::string, kConditionCount> cond_text{};
        };

        Forms& F()
        {
            static Forms forms;
            return forms;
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
                spdlog::warn("StageEffect: no data handler; the stage effects stay off.");
                return f;
            }
            // D325: the log says how many resolved, counted, not a literal.
            std::array<bool, kStages> stage_ok{};
            std::size_t stage_wanted = 0;
            for (std::size_t i = 0; i < kStages; ++i) {
                if (kSpell[i] == 0) {
                    continue;
                }
                ++stage_wanted;
                f.spell[i] = handler->LookupForm<RE::SpellItem>(kSpell[i], LW_CORE_PLUGIN_NAME);
                f.effect[i] = handler->LookupForm<RE::EffectSetting>(kEffect[i], LW_CORE_PLUGIN_NAME);
                if (!f.spell[i] || !f.effect[i]) {
                    f.spell[i] = nullptr;
                    f.effect[i] = nullptr;
                }
                stage_ok[i] = f.spell[i] != nullptr;
            }
            const std::size_t stage_found = Apply::CountResolved(stage_ok);
            f.usable = stage_found == stage_wanted;
            spdlog::info("StageEffect: {} of {} stage abilities resolved in {}.", stage_found, stage_wanted,
                LW_CORE_PLUGIN_NAME);
            if (!f.usable) {
                spdlog::warn("StageEffect: {} stage effect(s) missing from {} - an older plugin? The stage effects stay off.",
                    stage_wanted - stage_found, LW_CORE_PLUGIN_NAME);
            }
            std::array<bool, kConditionCount> cond_ok{};
            for (std::size_t i = 0; i < kConditionCount; ++i) {
                f.cond_spell[i] = handler->LookupForm<RE::SpellItem>(kConditionSpell[i], LW_CORE_PLUGIN_NAME);
                f.cond_effect[i] = handler->LookupForm<RE::EffectSetting>(kConditionEffect[i], LW_CORE_PLUGIN_NAME);
                if (!f.cond_spell[i] || !f.cond_effect[i]) {
                    f.cond_spell[i] = nullptr;
                    f.cond_effect[i] = nullptr;
                }
                cond_ok[i] = f.cond_spell[i] != nullptr;
            }
            const std::size_t cond_found = Apply::CountResolved(cond_ok);
            constexpr auto before_heatstroke = static_cast<std::size_t>(Condition::Heatstroke);
            f.conditions_usable = std::all_of(cond_ok.begin(), cond_ok.begin() + before_heatstroke, [](bool ok) { return ok; });
            spdlog::info("StageEffect: {} of {} condition abilities resolved in {}.", cond_found, kConditionCount,
                LW_CORE_PLUGIN_NAME);
            if (!f.conditions_usable) {
                spdlog::warn("StageEffect: {} condition effect(s) missing from {} - an older plugin? The condition effects stay off.",
                    kConditionCount - cond_found, LW_CORE_PLUGIN_NAME);
            }
            return f;
        }

        // Keep the ability of `keep` (kStages = none) and drop every other.
        void Carry(RE::PlayerCharacter* player, std::size_t keep)
        {
            auto& f = F();
            for (std::size_t i = 0; i < kStages; ++i) {
                // D325: a form that did not resolve never reaches the engine.
                RE::SpellItem* spell = f.spell[i];
                const bool has = spell && player->HasSpell(spell);
                switch (Apply::PlanCarry(spell != nullptr, has, i == keep)) {
                case Apply::CarryAction::Add:
                    // D325: the intent first, so a crash inside the call has its line.
                    spdlog::info("StageEffect: add index={} form={:08X}", i, spell->GetFormID());
                    player->AddSpell(spell);
                    spdlog::info("StageEffect: on {:08X} \"{}\"", spell->GetFormID(), f.text[i]);
                    break;
                case Apply::CarryAction::Remove:
                    spdlog::info("StageEffect: remove index={} form={:08X}", i, spell->GetFormID());
                    player->RemoveSpell(spell);
                    spdlog::info("StageEffect: off {:08X}", spell->GetFormID());
                    break;
                default:
                    break;
                }
            }
        }

        // D312 (probe): the Active Effects menu does not list ours. Every 20th
        // tick, each ability of ours the player carries and the active effect
        // the engine keeps for it - a missing one, or kInactive, is the answer.
        // D324: the list comes through AsMagicTarget(). Called on the actor,
        // GetActiveEffectList() went through the compile-time MagicTarget base
        // (+0x80), which is not where the base lives (0x98 on SE, 0xA0 on
        // 1.6.629+): the call took a data word for a vtable and jumped into
        // the heap on the first tick (0.2.56). Same trap as D203.
        void ProbeActive(RE::PlayerCharacter* player)
        {
            static int calls = 0;
            if (++calls % 20 != 1) {
                return;
            }
            auto& f = F();
            int carried = 0;
            for (RE::SpellItem* spell : f.spell) {
                carried += spell && player->HasSpell(spell) ? 1 : 0;
            }
            for (RE::SpellItem* spell : f.cond_spell) {
                carried += spell && player->HasSpell(spell) ? 1 : 0;
            }
            int live = 0;
            RE::MagicTarget* target = player->AsMagicTarget();
            if (auto* list = target ? target->GetActiveEffectList() : nullptr) {
                for (RE::ActiveEffect* ae : *list) {
                    if (!ae || !ae->spell) {
                        continue;
                    }
                    bool ours = false;
                    for (RE::SpellItem* spell : f.spell) {
                        ours = ours || (spell && static_cast<RE::MagicItem*>(spell) == ae->spell);
                    }
                    for (RE::SpellItem* spell : f.cond_spell) {
                        ours = ours || (spell && static_cast<RE::MagicItem*>(spell) == ae->spell);
                    }
                    if (!ours) {
                        continue;
                    }
                    ++live;
                    const RE::EffectSetting* mgef = ae->GetBaseObject();
                    spdlog::info("STAGEFX active spell={:08X} mgef={:08X} mgef_flags={:08X} ae_flags={:08X} inactive={:d} dispelled={:d}"
                                 " elapsed={:.1f} duration={:.1f} magnitude={:.2f}",
                        ae->spell->GetFormID(), mgef ? mgef->GetFormID() : 0u,
                        mgef ? static_cast<std::uint32_t>(mgef->data.flags.underlying()) : 0u, ae->flags.underlying(),
                        ae->flags.any(RE::ActiveEffect::Flag::kInactive), ae->flags.any(RE::ActiveEffect::Flag::kDispelled),
                        ae->elapsedSeconds, ae->duration, ae->magnitude);
                }
            }
            spdlog::info("STAGEFX probe carried={} live={}", carried, live);
        }

        // Carry condition i when `on[i]`, drop it otherwise.
        void CarryConditions(RE::PlayerCharacter* player, const std::array<bool, kConditionCount>& on)
        {
            auto& f = F();
            for (std::size_t i = 0; i < kConditionCount; ++i) {
                // D325: a form that did not resolve never reaches the engine.
                RE::SpellItem* spell = f.cond_spell[i];
                const bool has = spell && player->HasSpell(spell);
                switch (Apply::PlanCarry(spell != nullptr, has, on[i])) {
                case Apply::CarryAction::Add:
                    // D325: the intent first, so a crash inside the call has its line.
                    spdlog::info("StageEffect: condition add index={} form={:08X}", i, spell->GetFormID());
                    player->AddSpell(spell);
                    spdlog::info("StageEffect: condition on {:08X} \"{}\"", spell->GetFormID(), f.cond_text[i]);
                    break;
                case Apply::CarryAction::Remove:
                    spdlog::info("StageEffect: condition remove index={} form={:08X}", i, spell->GetFormID());
                    player->RemoveSpell(spell);
                    spdlog::info("StageEffect: condition off {:08X}", spell->GetFormID());
                    break;
                default:
                    break;
                }
            }
        }
    }

    void Show(RE::PlayerCharacter* player, Stage stage, const std::string& text)
    {
        if (!player) {
            return;
        }
        auto& f = Resolve();
        if (!f.usable) {
            return;
        }
        const auto index = static_cast<std::size_t>(stage);
        if (index >= kStages || !f.spell[index] || text.empty()) {
            Carry(player, kStages);
            return;
        }
        // The description is read when the menu draws, so it is written
        // before the ability goes on and whenever the stage's numbers change.
        if (f.effect[index] && f.text[index] != text) {
            f.text[index] = text;
            f.effect[index]->magicItemDescription = text.c_str();
        }
        Carry(player, index);
    }

    void ShowConditions(RE::PlayerCharacter* player, const std::array<std::string, kConditionCount>& texts)
    {
        if (!player) {
            return;
        }
        auto& f = Resolve();
        if (!f.conditions_usable) {
            return;
        }
        std::array<bool, kConditionCount> on{};
        for (std::size_t i = 0; i < kConditionCount; ++i) {
            on[i] = f.cond_spell[i] && f.cond_effect[i] && !texts[i].empty();
            // Written before the ability goes on, as for the stage.
            if (on[i] && f.cond_effect[i] && f.cond_text[i] != texts[i]) {
                f.cond_text[i] = texts[i];
                f.cond_effect[i]->magicItemDescription = f.cond_text[i].c_str();
            }
        }
        CarryConditions(player, on);
        ProbeActive(player);
    }

    void Clear(RE::PlayerCharacter* player)
    {
        if (!player) {
            return;
        }
        auto& f = Resolve();
        if (f.usable) {
            Carry(player, kStages);
        }
        if (f.conditions_usable) {
            CarryConditions(player, {});
        }
    }

    namespace
    {
        // D340: every active effect on the player while the Magic menu opens.
        void LogMenuProbe()
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!player) {
                return;
            }
            auto& f = Resolve();
            RE::MagicTarget* target = player->AsMagicTarget();
            auto* list = target ? target->GetActiveEffectList() : nullptr;
            if (!list) {
                spdlog::info("STAGEFX menu=MagicMenu open list=none");
                return;
            }
            int total = 0;
            int ours = 0;
            for (RE::ActiveEffect* ae : *list) {
                if (!ae || !ae->spell) {
                    continue;
                }
                ++total;
                bool mine = false;
                for (RE::SpellItem* spell : f.spell) {
                    mine = mine || (spell && static_cast<RE::MagicItem*>(spell) == ae->spell);
                }
                for (RE::SpellItem* spell : f.cond_spell) {
                    mine = mine || (spell && static_cast<RE::MagicItem*>(spell) == ae->spell);
                }
                ours += mine ? 1 : 0;
                const RE::EffectSetting* mgef = ae->GetBaseObject();
                const char* name = mgef ? mgef->GetFullName() : nullptr;
                spdlog::info("STAGEFX menu effect ours={:d} spell={:08X} mgef={:08X} name=\"{}\" mgef_flags={:08X} ae_flags={:08X}"
                             " spell_type={} cast={}",
                    mine, ae->spell->GetFormID(), mgef ? mgef->GetFormID() : 0u, name ? name : "",
                    mgef ? static_cast<std::uint32_t>(mgef->data.flags.underlying()) : 0u, ae->flags.underlying(),
                    static_cast<int>(ae->spell->GetSpellType()), static_cast<int>(ae->castingSource));
            }
            spdlog::info("STAGEFX menu=MagicMenu open total={} ours={}", total, ours);
        }

        struct MagicMenuProbe final : RE::BSTEventSink<RE::MenuOpenCloseEvent>
        {
            RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event,
                RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
            {
                if (a_event && a_event->opening && std::string_view(a_event->menuName.c_str()) == RE::MagicMenu::MENU_NAME) {
                    if (auto* tasks = SKSE::GetTaskInterface()) {
                        tasks->AddTask([]() { LogMenuProbe(); });
                    }
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
        MagicMenuProbe g_magic_menu_probe;
    }

    void RegisterMenuProbe()
    {
        if (auto* ui = RE::UI::GetSingleton()) {
            ui->AddEventSink<RE::MenuOpenCloseEvent>(&g_magic_menu_probe);
            spdlog::info("StageEffect: Magic menu probe registered.");
        }
    }
}
