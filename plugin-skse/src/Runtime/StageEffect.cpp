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

        struct Forms
        {
            bool resolved = false;
            bool usable = false;
            std::array<RE::SpellItem*, kStages> spell{};
            std::array<RE::EffectSetting*, kStages> effect{};
            std::array<std::string, kStages> text{}; // the description last written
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

    void Clear(RE::PlayerCharacter* player)
    {
        if (!player) {
            return;
        }
        auto& f = Resolve();
        if (!f.usable) {
            return;
        }
        Carry(player, kStages);
    }
}
