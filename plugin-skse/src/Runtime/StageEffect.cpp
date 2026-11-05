#include "Runtime/StageEffect.h"

#include "Mapper/CampPluginIds.inc"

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
            LW_COND_SPELL_FROSTBITE, LW_COND_SPELL_WET, LW_COND_SPELL_DEBT
        };
        constexpr std::array<std::uint32_t, kConditionCount> kConditionEffect = {
            LW_COND_EFFECT_FROSTBITE, LW_COND_EFFECT_WET, LW_COND_EFFECT_DEBT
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
            std::size_t missing = 0;
            for (std::size_t i = 0; i < kStages; ++i) {
                if (kSpell[i] == 0) {
                    continue;
                }
                f.spell[i] = handler->LookupForm<RE::SpellItem>(kSpell[i], LW_CORE_PLUGIN_NAME);
                f.effect[i] = handler->LookupForm<RE::EffectSetting>(kEffect[i], LW_CORE_PLUGIN_NAME);
                if (!f.spell[i] || !f.effect[i]) {
                    ++missing;
                    f.spell[i] = nullptr;
                    f.effect[i] = nullptr;
                }
            }
            f.usable = missing == 0;
            if (missing) {
                spdlog::warn("StageEffect: {} stage effect(s) missing from {} - an older plugin? The stage effects stay off.",
                    missing, LW_CORE_PLUGIN_NAME);
            } else {
                spdlog::info("StageEffect: 9 stage abilities resolved in {}.", LW_CORE_PLUGIN_NAME);
            }
            std::size_t cond_missing = 0;
            for (std::size_t i = 0; i < kConditionCount; ++i) {
                f.cond_spell[i] = handler->LookupForm<RE::SpellItem>(kConditionSpell[i], LW_CORE_PLUGIN_NAME);
                f.cond_effect[i] = handler->LookupForm<RE::EffectSetting>(kConditionEffect[i], LW_CORE_PLUGIN_NAME);
                if (!f.cond_spell[i] || !f.cond_effect[i]) {
                    ++cond_missing;
                    f.cond_spell[i] = nullptr;
                    f.cond_effect[i] = nullptr;
                }
            }
            f.conditions_usable = cond_missing == 0;
            if (cond_missing) {
                spdlog::warn("StageEffect: {} condition effect(s) missing from {} - an older plugin? The condition effects stay off.",
                    cond_missing, LW_CORE_PLUGIN_NAME);
            } else {
                spdlog::info("StageEffect: 3 condition abilities resolved in {}.", LW_CORE_PLUGIN_NAME);
            }
            return f;
        }

        // Keep the ability of `keep` (kStages = none) and drop every other.
        void Carry(RE::PlayerCharacter* player, std::size_t keep)
        {
            auto& f = F();
            for (std::size_t i = 0; i < kStages; ++i) {
                RE::SpellItem* spell = f.spell[i];
                if (!spell) {
                    continue;
                }
                const bool has = player->HasSpell(spell);
                if (i == keep && !has) {
                    player->AddSpell(spell);
                    spdlog::info("StageEffect: on {:08X} \"{}\"", spell->GetFormID(), f.text[i]);
                } else if (i != keep && has) {
                    player->RemoveSpell(spell);
                    spdlog::info("StageEffect: off {:08X}", spell->GetFormID());
                }
            }
        }

        // Carry condition i when `on[i]`, drop it otherwise.
        void CarryConditions(RE::PlayerCharacter* player, const std::array<bool, kConditionCount>& on)
        {
            auto& f = F();
            for (std::size_t i = 0; i < kConditionCount; ++i) {
                RE::SpellItem* spell = f.cond_spell[i];
                if (!spell) {
                    continue;
                }
                const bool has = player->HasSpell(spell);
                if (on[i] && !has) {
                    player->AddSpell(spell);
                    spdlog::info("StageEffect: condition on {:08X} \"{}\"", spell->GetFormID(), f.cond_text[i]);
                } else if (!on[i] && has) {
                    player->RemoveSpell(spell);
                    spdlog::info("StageEffect: condition off {:08X}", spell->GetFormID());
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
        if (f.text[index] != text) {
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
            on[i] = !texts[i].empty();
            // Written before the ability goes on, as for the stage.
            if (on[i] && f.cond_text[i] != texts[i]) {
                f.cond_text[i] = texts[i];
                f.cond_effect[i]->magicItemDescription = f.cond_text[i].c_str();
            }
        }
        CarryConditions(player, on);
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
}
