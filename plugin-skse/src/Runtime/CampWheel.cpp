#include "Runtime/CampWheel.h"
#include "Runtime/Shortcut.h"

#include "Mapper/CampWheel.h"
#include "Runtime/Camp.h"
#include "Runtime/Config.h"
#include "Runtime/Skill.h"
#include "Runtime/Thermometer.h"

// After the CommonLib headers (the precompiled header): SKSEMenuFramework.h
// names RE::InputEvent and std::filesystem without including them.
#include <filesystem>
#include "SKSEMenuFramework.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <numbers>
#include <string>
#include <vector>

namespace Longwinter::Runtime::CampWheel
{
    namespace
    {
        using ImGuiMCP::ImVec2;
        namespace DL = ImGuiMCP::ImDrawListManager;

        constexpr float kPi = std::numbers::pi_v<float>;
        constexpr std::uint32_t kEscape = 0x01;
        // The hub's radius, as a share of the wheel's.
        constexpr float kHubShare = 0.36f;

        struct Shown
        {
            Mapper::WheelSlice slice;
            std::string name;  // the plugin's name, for the hub
            std::string label; // the short line on the slice
            std::string reason;
        };

        MENU_WINDOW g_window = nullptr;
        bool g_registered = false;
        std::mutex g_lock;
        std::vector<Shown> g_shown;
        // D308: which of the ring powers the player held when the wheel opened.
        bool g_power_held[Mapper::kWheelPowers] = {};
        // The greyed slice last clicked: its refusal is logged once per click.
        int g_last_refused = -1;

        void PostTask(std::function<void()> task)
        {
            if (const auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask(std::move(task));
            }
        }

        // Conserto rodada 10 A: the entry a slice draws and logs - the kit, or
        // for the campfire from firewood (D327, no kit) the fire kit entry.
        const Mapper::CampCatalogEntry* IconEntry(const Mapper::WheelSlice& slice)
        {
            if (slice.entry) {
                return slice.entry;
            }
            for (const auto& entry : Mapper::CampCatalog()) {
                if (entry.kind == Mapper::CampPieceKind::Campfire) {
                    return &entry;
                }
            }
            return nullptr;
        }

        std::string SliceId(const Mapper::WheelSlice& slice)
        {
            if (slice.option == Mapper::MountOption::FirewoodFire || !slice.entry) {
                return "firewood_fire";
            }
            std::string id = slice.entry->editor_id;
            if (slice.option == Mapper::MountOption::TentOnly) {
                id += "/tent_only";
            }
            return id;
        }

        bool Open()
        {
            return g_window && g_window->IsOpen.load();
        }

        void Close(const char* reason)
        {
            if (!Open()) {
                return;
            }
            g_window->IsOpen = false;
            spdlog::info("CAMP wheel close reason={}", reason);
        }

        // A menu over the world takes the wheel away (the wheel is a world
        // tool; the inventory, the map and the rest have their own cursor).
        bool GameMenuOpen()
        {
            auto* ui = RE::UI::GetSingleton();
            if (!ui) {
                return false;
            }
            for (const std::string_view name :
                { RE::InventoryMenu::MENU_NAME, RE::MagicMenu::MENU_NAME, RE::MapMenu::MENU_NAME, RE::JournalMenu::MENU_NAME,
                    RE::TweenMenu::MENU_NAME, RE::FavoritesMenu::MENU_NAME, RE::ContainerMenu::MENU_NAME,
                    RE::BarterMenu::MENU_NAME, RE::DialogueMenu::MENU_NAME, RE::Console::MENU_NAME,
                    RE::LoadingMenu::MENU_NAME, RE::MessageBoxMenu::MENU_NAME, RE::SleepWaitMenu::MENU_NAME }) {
                if (ui->IsMenuOpen(name)) {
                    return true;
                }
            }
            return false;
        }

        // Conserto rodada 9 A (D308): the ring powers, held or not, and each
        // one doing what its power does when cast.
        bool PowerHeld(Mapper::WheelPower power, RE::PlayerCharacter* player)
        {
            switch (power) {
            case Mapper::WheelPower::PackUp: return Camp::PackUpPowerHeld(player);
            case Mapper::WheelPower::ReadElements: return Thermometer::PowerHeld();
            case Mapper::WheelPower::SurvivalSkill: return Skill::PowerHeld(Mapper::SkillTree::Survival);
            case Mapper::WheelPower::CampingSkill: return Skill::PowerHeld(Mapper::SkillTree::Camping);
            }
            return false;
        }

        void UsePower(Mapper::WheelPower power)
        {
            switch (power) {
            case Mapper::WheelPower::PackUp: Camp::StrikeFromWheel(RE::PlayerCharacter::GetSingleton()); break;
            case Mapper::WheelPower::ReadElements: Thermometer::ReadFromWheel(); break;
            case Mapper::WheelPower::SurvivalSkill: Skill::OpenMenuFromWheel(Mapper::SkillTree::Survival); break;
            case Mapper::WheelPower::CampingSkill: Skill::OpenMenuFromWheel(Mapper::SkillTree::Camping); break;
            }
        }

        // On the game thread (a task): gather, build, open.
        void OpenNow()
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!player || !g_window || Open()) {
                return;
            }
            if (GameMenuOpen()) {
                spdlog::info("CAMP wheel open refused reason=menu");
                return;
            }
            if (Camp::BlueprintActive()) {
                spdlog::info("CAMP wheel open refused reason=blueprint");
                return;
            }
            const auto& mapper = Config::Get().Mapper();
            const Mapper::MountRequest group = Camp::GatherForWheel(player);
            const auto slices = Mapper::BuildWheel(group, mapper);
            if (slices.empty()) {
                // D326: the wheel opens anyway - the powers ring is there.
                spdlog::info("CAMP wheel open empty kits=0");
            }
            std::vector<Shown> shown;
            int available = 0;
            std::string list;
            for (const auto& slice : slices) {
                Shown s;
                s.slice = slice;
                if (slice.option == Mapper::MountOption::FirewoodFire || !slice.entry) {
                    s.name = "Campfire"; // D327, D348: the one campfire of the wheel
                } else {
                    s.name = Camp::KitDisplayName(slice.kit_local);
                    if (slice.option == Mapper::MountOption::TentOnly) {
                        s.name += ", tent only"; // D328
                    }
                }
                s.label = Mapper::WheelSliceLabel(slice);
                s.reason = Mapper::WheelReason(slice);
                if (slice.Available()) {
                    ++available;
                }
                if (!list.empty()) {
                    list += ',';
                }
                list += SliceId(slice) + ":" + std::to_string(slice.count) + ":" +
                        Mapper::ToString(slice.block);
                shown.push_back(std::move(s));
            }
            {
                std::lock_guard lock(g_lock);
                g_shown = std::move(shown);
                g_last_refused = -1;
                std::string powers;
                for (int p = 0; p < Mapper::kWheelPowers; ++p) {
                    const auto power = Mapper::WheelPowerOf(p);
                    g_power_held[p] = PowerHeld(power, player);
                    powers += std::string(p ? "," : "") + Mapper::ToString(power) + ":" + (g_power_held[p] ? "1" : "0");
                }
                spdlog::info("CAMP wheel powers [{}]", powers);
            }
            g_window->BlockUserInput = true;
            g_window->IsOpen = true;
            spdlog::info("CAMP wheel open slices={} available={} group_firewood={} interior={:d} camp_near={:d} fire_near={:d} [{}]",
                slices.size(), available, [&] {
                    int n = 0;
                    for (const auto& f : group.firewood) {
                        n += f.count;
                    }
                    return n;
                }(),
                group.interior, group.camp_nearby, group.fire_nearby.has_value(), list);
        }

        void Choose(const Shown& s)
        {
            const std::uint32_t kit = s.slice.kit_local;
            const Mapper::MountOption option = s.slice.option;
            spdlog::info("CAMP wheel choice={} count={} holders={} player_has={:d}", SliceId(s.slice), s.slice.count,
                s.slice.holders, s.slice.player_has);
            Close("choice");
            PostTask([kit, option]() {
                if (option == Mapper::MountOption::FirewoodFire) {
                    Camp::UseFirewoodFireFromWheel(RE::PlayerCharacter::GetSingleton()); // D327
                } else {
                    Camp::UseKitFromWheel(RE::PlayerCharacter::GetSingleton(), kit, option);
                }
            });
        }

        ImVec2 At(ImVec2 c, float angle, float r)
        {
            return { c.x + std::sin(angle) * r, c.y - std::cos(angle) * r };
        }

        // Our own icons, drawn with lines and fills - nothing loaded.
        void DrawIcon(ImGuiMCP::ImDrawList* d, const Mapper::CampCatalogEntry& e, ImVec2 c, float s, ImGuiMCP::ImU32 col)
        {
            const float t = (std::max)(1.5f, s * 0.08f);
            switch (e.kind) {
            case Mapper::CampPieceKind::Tent: {
                const float w = e.grade == Mapper::ShelterGrade::Improvisada ? 0.65f
                                : e.grade == Mapper::ShelterGrade::Basica    ? 0.8f
                                : e.grade == Mapper::ShelterGrade::Avancada  ? 0.95f
                                                                             : 1.1f;
                const ImVec2 apex{ c.x, c.y - s * 0.5f };
                const ImVec2 left{ c.x - s * 0.55f * w, c.y + s * 0.4f };
                const ImVec2 right{ c.x + s * 0.55f * w, c.y + s * 0.4f };
                DL::AddTriangle(d, apex, left, right, col, t);
                DL::AddLine(d, apex, { c.x, c.y + s * 0.4f }, col, t);
                DL::AddLine(d, { c.x - s * 0.15f, c.y + s * 0.4f }, { c.x, c.y + s * 0.05f }, col, t);
                DL::AddLine(d, { c.x + s * 0.15f, c.y + s * 0.4f }, { c.x, c.y + s * 0.05f }, col, t);
                if (e.grade == Mapper::ShelterGrade::Especial) {
                    DL::AddLine(d, { c.x - s * 0.7f, c.y + s * 0.4f }, { c.x + s * 0.7f, c.y + s * 0.4f }, col, t);
                }
                break;
            }
            case Mapper::CampPieceKind::Campfire:
                DL::AddLine(d, { c.x - s * 0.45f, c.y + s * 0.45f }, { c.x + s * 0.45f, c.y + s * 0.15f }, col, t * 1.6f);
                DL::AddLine(d, { c.x + s * 0.45f, c.y + s * 0.45f }, { c.x - s * 0.45f, c.y + s * 0.15f }, col, t * 1.6f);
                DL::AddTriangleFilled(d, { c.x, c.y - s * 0.5f }, { c.x - s * 0.25f, c.y + s * 0.2f }, { c.x + s * 0.25f, c.y + s * 0.2f },
                    col);
                break;
            case Mapper::CampPieceKind::Station:
                switch (e.station) {
                case Mapper::StationKind::Cooking:
                    DL::AddCircle(d, { c.x, c.y + s * 0.05f }, s * 0.35f, col, 24, t);
                    DL::AddLine(d, { c.x - s * 0.5f, c.y - s * 0.25f }, { c.x + s * 0.5f, c.y - s * 0.25f }, col, t);
                    DL::AddLine(d, { c.x, c.y - s * 0.25f }, { c.x, c.y - s * 0.55f }, col, t);
                    break;
                case Mapper::StationKind::Alchemy:
                    DL::AddCircle(d, { c.x, c.y + s * 0.15f }, s * 0.32f, col, 24, t);
                    DL::AddRect(d, { c.x - s * 0.1f, c.y - s * 0.5f }, { c.x + s * 0.1f, c.y - s * 0.15f }, col, 0.0f, 0, t);
                    break;
                case Mapper::StationKind::Tanning:
                    DL::AddRect(d, { c.x - s * 0.45f, c.y - s * 0.45f }, { c.x + s * 0.45f, c.y + s * 0.45f }, col, 0.0f, 0, t);
                    DL::AddQuadFilled(d, { c.x - s * 0.25f, c.y - s * 0.3f }, { c.x + s * 0.25f, c.y - s * 0.3f },
                        { c.x + s * 0.3f, c.y + s * 0.3f }, { c.x - s * 0.3f, c.y + s * 0.3f }, col);
                    break;
                default:
                    DL::AddCircle(d, c, s * 0.42f, col, 24, t);
                    DL::AddCircleFilled(d, c, s * 0.1f, col, 12);
                    DL::AddLine(d, { c.x - s * 0.55f, c.y + s * 0.5f }, { c.x + s * 0.55f, c.y + s * 0.5f }, col, t);
                    break;
                }
                break;
            default:
                DL::AddCircle(d, c, s * 0.4f, col, 16, t);
                break;
            }
        }

        void Centered(ImGuiMCP::ImDrawList* d, ImVec2 c, ImGuiMCP::ImU32 col, const std::string& text)
        {
            if (text.empty()) {
                return;
            }
            const ImVec2 size = ImGuiMCP::CalcTextSize(text.c_str());
            DL::AddText(d, { c.x - size.x * 0.5f, c.y - size.y * 0.5f }, col, text.c_str());
        }

        void __stdcall Render()
        {
            auto* io = ImGuiMCP::GetIO();
            if (!io || !Open()) {
                return;
            }
            if (GameMenuOpen()) {
                Close("menu");
                return;
            }
            std::vector<Shown> shown;
            bool held[Mapper::kWheelPowers] = {};
            {
                std::lock_guard lock(g_lock);
                shown = g_shown;
                for (int p = 0; p < Mapper::kWheelPowers; ++p) {
                    held[p] = g_power_held[p];
                }
            }
            const int n = static_cast<int>(shown.size());
            // D326: no slice is no reason to close - the powers ring stays.

            ImGuiMCP::SetNextWindowPos({ 0.0f, 0.0f }, ImGuiMCP::ImGuiCond_Always);
            ImGuiMCP::SetNextWindowSize(io->DisplaySize, ImGuiMCP::ImGuiCond_Always);
            ImGuiMCP::SetNextWindowBgAlpha(0.0f);
            const int flags = ImGuiMCP::ImGuiWindowFlags_NoDecoration | ImGuiMCP::ImGuiWindowFlags_NoBackground |
                              ImGuiMCP::ImGuiWindowFlags_NoMove | ImGuiMCP::ImGuiWindowFlags_NoSavedSettings;
            if (ImGuiMCP::Begin("##LongwinterCampWheel", nullptr, flags)) {
                auto* d = ImGuiMCP::GetWindowDrawList();
                const auto& mapper = Config::Get().Mapper();
                const float scale = io->DisplaySize.y > 0.0f ? io->DisplaySize.y / 1080.0f : 1.0f;
                const float outer = (std::max)(60.0f, mapper.roda_raio_px * scale);
                const float inner = outer * kHubShare;
                const ImVec2 c{ io->DisplaySize.x * 0.5f, io->DisplaySize.y * 0.5f };
                const int hovered = Mapper::WheelSliceAt(io->MousePos.x - c.x, io->MousePos.y - c.y, n, inner, outer);
                // D308: the powers ring, just outside the kits.
                const float ring_in = outer + 10.0f * scale;
                const float ring_out = ring_in + (outer - inner) * 0.5f;
                const int hovered_power = Mapper::WheelPowerAt(io->MousePos.x - c.x, io->MousePos.y - c.y, ring_in, ring_out);

                const float step = 2.0f * kPi / static_cast<float>(n);
                const float gap = (std::min)(0.03f, step * 0.08f);
                constexpr int kSegments = 12;
                for (int i = 0; i < n; ++i) {
                    const bool ok = shown[i].slice.Available();
                    const bool hot = i == hovered;
                    const ImGuiMCP::ImU32 fill = ok ? (hot ? IM_COL32(74, 98, 122, 235) : IM_COL32(28, 33, 40, 215))
                                                    : (hot ? IM_COL32(58, 36, 34, 225) : IM_COL32(18, 18, 20, 175));
                    const float mid = Mapper::WheelSliceAngle(i, n);
                    const float a0 = mid - step * 0.5f + gap;
                    const float a1 = mid + step * 0.5f - gap;
                    for (int k = 0; k < kSegments; ++k) {
                        const float b0 = a0 + (a1 - a0) * static_cast<float>(k) / kSegments;
                        const float b1 = a0 + (a1 - a0) * static_cast<float>(k + 1) / kSegments;
                        DL::AddQuadFilled(d, At(c, b0, inner), At(c, b0, outer), At(c, b1, outer), At(c, b1, inner), fill);
                    }
                    const float icon_r = inner + (outer - inner) * 0.45f;
                    const ImGuiMCP::ImU32 ink = ok ? IM_COL32(236, 226, 206, 255) : IM_COL32(112, 108, 104, 230);
                    const float icon = (std::min)((outer - inner) * 0.34f, icon_r * step * 0.45f);
                    if (const auto* icon_entry = IconEntry(shown[i].slice)) {
                        DrawIcon(d, *icon_entry, At(c, mid, icon_r), icon, ink);
                    }
                    Centered(d, At(c, mid, inner + (outer - inner) * 0.82f), ink, shown[i].label);
                }

                const float pstep = 2.0f * kPi / static_cast<float>(Mapper::kWheelPowers);
                const float pgap = (std::min)(0.03f, pstep * 0.08f);
                for (int p = 0; p < Mapper::kWheelPowers; ++p) {
                    const bool ok = held[p];
                    const bool hot = p == hovered_power;
                    const ImGuiMCP::ImU32 fill = ok ? (hot ? IM_COL32(74, 98, 122, 235) : IM_COL32(28, 33, 40, 215))
                                                    : (hot ? IM_COL32(58, 36, 34, 225) : IM_COL32(18, 18, 20, 175));
                    const float mid = Mapper::WheelSliceAngle(p, Mapper::kWheelPowers);
                    const float a0 = mid - pstep * 0.5f + pgap;
                    const float a1 = mid + pstep * 0.5f - pgap;
                    for (int k = 0; k < kSegments; ++k) {
                        const float b0 = a0 + (a1 - a0) * static_cast<float>(k) / kSegments;
                        const float b1 = a0 + (a1 - a0) * static_cast<float>(k + 1) / kSegments;
                        DL::AddQuadFilled(d, At(c, b0, ring_in), At(c, b0, ring_out), At(c, b1, ring_out), At(c, b1, ring_in), fill);
                    }
                    const ImGuiMCP::ImU32 ink = ok ? IM_COL32(236, 226, 206, 255) : IM_COL32(112, 108, 104, 230);
                    Centered(d, At(c, mid, (ring_in + ring_out) * 0.5f), ink, Mapper::WheelPowerLabel(Mapper::WheelPowerOf(p)));
                }

                DL::AddCircleFilled(d, c, inner - 4.0f, IM_COL32(14, 16, 20, 230), 48);
                const float line = ImGuiMCP::GetFontSize();
                if (hovered >= 0) {
                    const auto& s = shown[hovered];
                    Centered(d, { c.x, c.y - line * 0.7f }, IM_COL32(236, 226, 206, 255), s.name);
                    std::string sub = s.reason;
                    if (sub.empty() && !s.slice.player_has) {
                        sub = "A follower carries it";
                    }
                    Centered(d, { c.x, c.y + line * 0.7f },
                        s.slice.Available() ? IM_COL32(190, 180, 160, 255) : IM_COL32(220, 120, 100, 255), sub);
                } else if (hovered_power >= 0) {
                    const bool ok = held[hovered_power];
                    Centered(d, { c.x, c.y - line * 0.7f }, IM_COL32(236, 226, 206, 255),
                        Mapper::WheelPowerLabel(Mapper::WheelPowerOf(hovered_power)));
                    Centered(d, { c.x, c.y + line * 0.7f }, ok ? IM_COL32(190, 180, 160, 255) : IM_COL32(220, 120, 100, 255),
                        ok ? "A power" : "You do not have this power");
                } else {
                    if (n == 0) {
                        // D326: nothing to mount, the powers still at hand.
                        Centered(d, { c.x, c.y - line * 0.7f }, IM_COL32(190, 180, 160, 255), "Make camp");
                        Centered(d, { c.x, c.y + line * 0.7f }, IM_COL32(220, 120, 100, 255), "Nothing to make camp with");
                    } else {
                        Centered(d, c, IM_COL32(190, 180, 160, 255), "Make camp");
                    }
                }

                if (ImGuiMCP::IsMouseClicked(ImGuiMCP::ImGuiMouseButton_Left)) {
                    if (hovered_power >= 0) {
                        const auto power = Mapper::WheelPowerOf(hovered_power);
                        spdlog::info("CAMP wheel power={} held={:d}", Mapper::ToString(power), held[hovered_power]);
                        if (held[hovered_power]) {
                            ImGuiMCP::End();
                            Close("power");
                            PostTask([power]() { UsePower(power); });
                            return;
                        }
                    }
                    if (hovered >= 0 && shown[hovered].slice.Available()) {
                        ImGuiMCP::End();
                        Choose(shown[hovered]);
                        return;
                    }
                    if (hovered >= 0) {
                        if (g_last_refused != hovered) {
                            spdlog::info("CAMP wheel refused={} kit={}", Mapper::ToString(shown[hovered].slice.block),
                                SliceId(shown[hovered].slice));
                        }
                        g_last_refused = hovered;
                    } else {
                        const float dx = io->MousePos.x - c.x;
                        const float dy = io->MousePos.y - c.y;
                        if (std::sqrt(dx * dx + dy * dy) > ring_out) { // D308: the powers ring is inside
                            ImGuiMCP::End();
                            Close("click_outside");
                            return;
                        }
                    }
                }
                if (ImGuiMCP::IsMouseClicked(ImGuiMCP::ImGuiMouseButton_Right)) {
                    ImGuiMCP::End();
                    Close("right_click");
                    return;
                }
            }
            ImGuiMCP::End();
        }

        // The SMF's input callback: the wheel's key and Esc. Returning true
        // keeps the key from the game.
        bool __stdcall OnInput(RE::InputEvent* event)
        {
            const auto& mapper = Config::Get().Mapper();
            bool swallow = false;
            for (auto* e = event; e; e = e->next) {
                if (e->eventType != RE::INPUT_EVENT_TYPE::kButton) {
                    continue;
                }
                auto* button = e->AsButtonEvent();
                if (!button || button->device != RE::INPUT_DEVICE::kKeyboard || !button->IsDown()) {
                    continue;
                }
                const auto code = static_cast<int>(button->GetIDCode());
                if (code == 0) {
                    continue;
                }
                if (Shortcut::Capturing()) {
                    continue;
                }
                if (Open()) {
                    if (code == static_cast<int>(kEscape)) {
                        Close("esc");
                        swallow = true;
                    } else if (Shortcut::Match(mapper.roda_tecla, code)) {
                        Close("key");
                        swallow = true;
                    }
                    continue;
                }
                if (!mapper.roda_ligada || !Shortcut::Match(mapper.roda_tecla, code)) {
                    continue;
                }
                if (auto* ui = RE::UI::GetSingleton(); ui && (ui->IsMenuOpen(RE::Console::MENU_NAME) || ui->GameIsPaused())) {
                    continue;
                }
                PostTask([]() { OpenNow(); });
                swallow = true;
            }
            return swallow;
        }
    }

    void Register()
    {
        if (g_registered) {
            return;
        }
        if (!SKSEMenuFramework::IsInstalled()) {
            spdlog::info("CAMP wheel unavailable reason=no_smf (the kits still work from the pack)");
            return;
        }
        g_window = SKSEMenuFramework::AddWindow(&Render, true);
        if (!g_window) {
            spdlog::info("CAMP wheel unavailable reason=add_window_failed");
            return;
        }
        SKSEMenuFramework::AddInputEvent(&OnInput);
        g_registered = true;
        spdlog::info("CAMP wheel registered key={}", Config::Get().Mapper().roda_tecla);
    }

    bool Available()
    {
        return g_registered;
    }
}