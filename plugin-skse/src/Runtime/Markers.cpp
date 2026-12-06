#include "Runtime/Markers.h"

#include "Mapper/CampPluginIds.inc"
#include "Mapper/Dump.h"
#include "Runtime/Config.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace Longwinter::Runtime::Markers
{
    namespace
    {
        constexpr std::size_t kCount = 3;
        constexpr std::array<std::uint32_t, kCount> kSpell = { LW_MARKER_SPELL_COLD, LW_MARKER_SPELL_HOT, LW_MARKER_SPELL_SOAKED };
        constexpr std::array<const char*, kCount> kName = { "cold", "hot", "soaked" };

        struct State
        {
            bool resolved = false;
            bool usable = false;
            std::array<RE::SpellItem*, kCount> spell{};
            Apply::MarkerState last;
            std::array<int, kCount> checked{ -1, -1, -1 };
        };

        State& S()
        {
            static State state;
            return state;
        }

        State& Resolve()
        {
            auto& s = S();
            if (s.resolved) {
                return s;
            }
            s.resolved = true;
            auto* handler = RE::TESDataHandler::GetSingleton();
            if (!handler) {
                spdlog::warn("MARKERS: no data handler; the markers stay off.");
                return s;
            }
            std::size_t missing = 0;
            for (std::size_t i = 0; i < kCount; ++i) {
                s.spell[i] = handler->LookupForm<RE::SpellItem>(kSpell[i], LW_CORE_PLUGIN_NAME);
                missing += s.spell[i] ? 0 : 1;
            }
            s.usable = missing == 0;
            if (missing) {
                spdlog::warn("MARKERS: {} marker ability(ies) missing from {} - an older plugin? The markers stay off.", missing,
                    LW_CORE_PLUGIN_NAME);
                s.spell = {};
            } else {
                spdlog::info("MARKERS: 3 marker abilities resolved in {} (cold {:08X}, hot {:08X}, soaked {:08X}).",
                    LW_CORE_PLUGIN_NAME, s.spell[0]->GetFormID(), s.spell[1]->GetFormID(), s.spell[2]->GetFormID());
            }
            return s;
        }

        void Carry(RE::PlayerCharacter* player, const std::array<bool, kCount>& on, const char* why)
        {
            auto& s = S();
            // D226: what goes off goes first, so cold and hot are never held
            // together even between two calls.
            for (const bool adding : { false, true }) {
                for (std::size_t i = 0; i < kCount; ++i) {
                    RE::SpellItem* spell = s.spell[i];
                    if (!spell) {
                        continue;
                    }
                    const bool has = player->HasSpell(spell);
                    if (adding && on[i] && !has) {
                        player->AddSpell(spell);
                        spdlog::info("MARKERS {} on {:08X} ({})", kName[i], spell->GetFormID(), why);
                    } else if (!adding && !on[i] && has) {
                        player->RemoveSpell(spell);
                        spdlog::info("MARKERS {} off {:08X} ({})", kName[i], spell->GetFormID(), why);
                    }
                }
            }
        }

        // D236: what an OAR condition reads - the marker's effect on the
        // player and whether the engine holds it active. Logged on change.
        void Check(RE::PlayerCharacter* player)
        {
            auto& s = S();
            RE::MagicTarget* target = player->AsMagicTarget();
            auto* list = target ? target->GetActiveEffectList() : nullptr;
            for (std::size_t i = 0; i < kCount; ++i) {
                RE::SpellItem* spell = s.spell[i];
                if (!spell) {
                    continue;
                }
                int seen = 0; // 0 none, 1 inactive, 2 active
                if (list) {
                    for (RE::ActiveEffect* effect : *list) {
                        if (!effect || effect->spell != spell) {
                            continue;
                        }
                        const bool active = !effect->flags.any(RE::ActiveEffect::Flag::kInactive)
                                            && !effect->flags.any(RE::ActiveEffect::Flag::kDispelled);
                        seen = (std::max)(seen, active ? 2 : 1);
                    }
                }
                const int has = player->HasSpell(spell) ? 1 : 0;
                const int code = has * 4 + seen;
                if (code == s.checked[i]) {
                    continue;
                }
                s.checked[i] = code;
                const RE::EffectSetting* mgef = spell->effects.empty() || !spell->effects[0] ? nullptr : spell->effects[0]->baseEffect;
                spdlog::info("MARKERS check {} spell={:d} effect={} mgef={:08X}", kName[i], has,
                    seen == 2 ? "active" : (seen == 1 ? "inactive" : "none"), mgef ? mgef->GetFormID() : 0u);
            }
        }
    }

    void OnTick(RE::PlayerCharacter* player, const Apply::MarkerInput& in)
    {
        if (!player) {
            return;
        }
        auto& s = Resolve();
        if (!s.usable) {
            return;
        }
        const auto& params = Config::Get().Visual().marcadores;
        const Apply::MarkerState next = Apply::StepMarkers(in, s.last, params);
        if (!(next == s.last)) {
            spdlog::info("MARKERS state cold={:d} hot={:d} soaked={:d} thermometer={:.2f} body={:.2f} stage={} wetness={:.3f}", next.cold,
                next.hot, next.soaked, in.thermometer, in.body_temp, Mapper::ToString(in.stage), in.wetness);
        }
        s.last = next;
        Carry(player, { next.cold, next.hot, next.soaked }, params.ligado ? "tick" : "off");
        Check(player);
    }

    void Reset()
    {
        S().last = {};
        S().checked = { -1, -1, -1 };
    }
}
