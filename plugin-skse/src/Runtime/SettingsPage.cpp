#include "Runtime/SettingsPage.h"
#include "Runtime/Shortcut.h"

#include "Apply/Thermometer.h"
#include "Mapper/IniWriter.h"
#include "Mapper/KeyNames.h"
#include "Mapper/SettingsCatalog.h"
#include "Runtime/Contract.h"
#include "Runtime/Intro.h"
#include "Runtime/Settings.h"
#include "Runtime/Thermometer.h"
#include "Version.h"

// After the CommonLib headers (the precompiled header): SKSEMenuFramework.h
// names RE::InputEvent and std::filesystem without including them.
#include <filesystem>
#include "SKSEMenuFramework.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace Longwinter::Runtime::SettingsPage
{
    namespace
    {
        using Mapper::SettingKind;

        // One AddSectionItem per catalog page; the SMF calls a plain function,
        // so each page gets its own instantiation.
        constexpr std::size_t kMaxPages = 24;

        // D180: the SMF holds every page, Status included, and the MCM
        // takes itself off SkyUI's list when this is set.
        std::atomic<bool> g_active{ false };

        // D180: the page the MCM opened on, now in the SMF too.
        constexpr std::string_view kStatusPage = "Survival Status";

        // What the widget holds while the player drags or types: the file is
        // written once, when the widget is released (Honest Work D194 does
        // the same with IsAnyItemActive).
        struct Pending
        {
            bool editing = false;
            float number = 0.0f;
            std::string text;
        };

        std::vector<Pending>& PendingValues()
        {
            static std::vector<Pending> values(Mapper::SettingsCatalog().size());
            return values;
        }

        // An ini edited with the game running reaches the page within a
        // second: the file time is checked at most once a second.
        void RefreshFromDisk()
        {
            using clock = std::chrono::steady_clock;
            static std::atomic<long long> last{ 0 };
            const long long now = std::chrono::duration_cast<std::chrono::milliseconds>(
                clock::now().time_since_epoch()).count();
            if (now - last.load() < 1000) {
                return;
            }
            last = now;
            Settings::ReloadIfFileChanged();
        }

        float Number(std::string_view text)
        {
            try {
                return std::stof(std::string(text));
            } catch (...) {
                return 0.0f;
            }
        }

        float Round(const Mapper::SettingEntry& entry, float value)
        {
            const float scale = std::pow(10.0f, static_cast<float>(entry.decimals));
            return std::floor(value * scale + 0.5f) / scale;
        }

        void Save(const Mapper::SettingEntry& entry, const std::string& value)
        {
            Settings::Write(entry.section, entry.key, value);
        }

        constexpr int kCaptureWaiting = -2;
        constexpr int kCaptureCancel = -1;
        std::atomic<int> g_captured_key = kCaptureWaiting;
        std::optional<std::size_t> g_capture_entry;
        std::chrono::steady_clock::time_point g_capture_started;

        bool __stdcall CaptureKey(RE::InputEvent* event)
        {
            if (!Shortcut::Capturing()) {
                return false;
            }
            for (auto* e = event; e; e = e->next) {
                auto* button = e->AsButtonEvent();
                if (!button || button->device != RE::INPUT_DEVICE::kKeyboard || !button->IsDown()) {
                    continue;
                }
                const int code = static_cast<int>(button->GetIDCode());
                switch (code) {
                case 0x1D: case 0x9D: // Control
                case 0x38: case 0xB8: // Alt
                case 0x2A: case 0x36: // Shift
                    continue;
                default:
                    break;
                }
                if (code > 0 && code <= Mapper::kShortcutKeyMask) {
                    int waiting = kCaptureWaiting;
                    g_captured_key.compare_exchange_strong(waiting, code == 1 ? kCaptureCancel : code | Shortcut::Modifiers());
                    return true;
                }
            }
            return false;
        }

        void DrawEntry(std::size_t index, const Mapper::SettingEntry& entry)
        {
            auto& pending = PendingValues()[index];
            const std::string label(entry.label);
            const std::string section(entry.section);
            const std::string key(entry.key);
            ImGuiMCP::PushID(static_cast<int>(index));

            switch (entry.kind) {
            case SettingKind::Bool:
                {
                    bool value = Settings::BoolOr(section, key, Number(entry.def) != 0.0f);
                    if (ImGuiMCP::Checkbox(label.c_str(), &value)) {
                        Save(entry, Mapper::FormatIniBool(value));
                    }
                    break;
                }
            case SettingKind::Choice:
                {
                    // D171: the value is the index of the name.
                    const auto names = Mapper::SettingChoices(entry);
                    std::vector<std::string> owned(names.begin(), names.end());
                    std::vector<const char*> items;
                    for (const auto& name : owned) {
                        items.push_back(name.c_str());
                    }
                    int value = Settings::IntOr(section, key, static_cast<int>(Number(entry.def)));
                    if (value < 0 || value >= static_cast<int>(items.size())) {
                        value = static_cast<int>(Number(entry.def));
                    }
                    if (!items.empty() && ImGuiMCP::Combo(label.c_str(), &value, items.data(), static_cast<int>(items.size()))) {
                        Save(entry, Mapper::FormatIniInt(value));
                    }
                    break;
                }
            case SettingKind::Key:
                {
                    const int code = Settings::IntOr(section, key, static_cast<int>(Number(entry.def)));
                    const auto now = std::chrono::steady_clock::now();
                    if (g_capture_entry == index) {
                        const int result = g_captured_key.load();
                        if (result != kCaptureWaiting || now - g_capture_started >= std::chrono::seconds(15)) {
                            g_capture_entry.reset();
                            Shortcut::capture_until.store(0);
                            if (result > 0) {
                                Save(entry, Mapper::FormatIniInt(result));
                            }
                        } else {
                            Shortcut::capture_until.store((now + std::chrono::milliseconds(500)).time_since_epoch().count());
                        }
                    }
                    const std::string button = label + ": " + (g_capture_entry == index ?
                        "Press a key or Esc to cancel" : Mapper::ShortcutName(code));
                    if (ImGuiMCP::Button(button.c_str())) {
                        if (g_capture_entry == index) {
                            g_capture_entry.reset();
                            Shortcut::capture_until.store(0);
                        } else {
                            g_captured_key.store(kCaptureWaiting);
                            g_capture_started = now;
                            g_capture_entry = index;
                            Shortcut::capture_until.store((now + std::chrono::milliseconds(500)).time_since_epoch().count());
                        }
                    }
                    if (entry.def == "0" && code != 0) {
                        ImGuiMCP::SameLine();
                        if (ImGuiMCP::Button("Clear")) {
                            g_capture_entry.reset();
                            Shortcut::capture_until.store(0);
                            Save(entry, "0");
                        }
                    }
                    break;
                }
            case SettingKind::Int:
                {
                    int value = pending.editing ? static_cast<int>(pending.number)
                                                : Settings::IntOr(section, key, static_cast<int>(Number(entry.def)));
                    if (ImGuiMCP::SliderInt(label.c_str(), &value, static_cast<int>(entry.min),
                            static_cast<int>(entry.max))) {
                        pending.editing = true;
                        pending.number = static_cast<float>(value);
                    }
                    if (ImGuiMCP::IsItemDeactivatedAfterEdit()) {
                        Save(entry, Mapper::FormatIniInt(value));
                    }
                    if (!ImGuiMCP::IsItemActive()) {
                        pending.editing = false;
                    }
                    break;
                }
            case SettingKind::Float:
                {
                    float value = pending.editing ? pending.number : Settings::FloatOr(section, key, Number(entry.def));
                    char format[8];
                    std::snprintf(format, sizeof(format), "%%.%df", entry.decimals);
                    if (ImGuiMCP::SliderFloat(label.c_str(), &value, entry.min, entry.max, format)) {
                        pending.editing = true;
                        pending.number = value;
                    }
                    if (ImGuiMCP::IsItemDeactivatedAfterEdit()) {
                        Save(entry, Mapper::FormatIniFloat(Round(entry, value)));
                    }
                    if (!ImGuiMCP::IsItemActive()) {
                        pending.editing = false;
                    }
                    break;
                }
            case SettingKind::Text:
                {
                    if (!pending.editing) {
                        pending.text = Settings::Text(section, key).value_or(std::string(entry.def));
                    }
                    std::array<char, 256> buffer{};
                    pending.text.copy(buffer.data(), buffer.size() - 1);
                    if (ImGuiMCP::InputText(label.c_str(), buffer.data(), buffer.size())) {
                        pending.text = buffer.data();
                    }
                    if (ImGuiMCP::IsItemActive()) {
                        pending.editing = true;
                    }
                    if (ImGuiMCP::IsItemDeactivatedAfterEdit()) {
                        // Refused (empty, ; or #): the next frame shows the file again.
                        Save(entry, pending.text);
                    }
                    if (!ImGuiMCP::IsItemActive()) {
                        pending.editing = false;
                    }
                    break;
                }
            }
            if (ImGuiMCP::IsItemHovered()) {
                // D171: a player entry says what it changes in the game; an
                // advanced one keeps the ini line.
                if (!entry.help.empty()) {
                    ImGuiMCP::SetTooltip("%s", std::string(entry.help).c_str());
                } else {
                    ImGuiMCP::SetTooltip("[%s] %s, default %s", section.c_str(), key.c_str(), std::string(entry.def).c_str());
                }
            }
            ImGuiMCP::PopID();
        }

        void DrawPage(std::size_t page_index)
        {
            const auto pages = Mapper::SettingsPages();
            if (page_index >= pages.size()) {
                return;
            }
            RefreshFromDisk();
            // D181: each page says what it is; the save line is the same on all.
            const std::string intro(Mapper::PageIntro(pages[page_index]));
            if (!intro.empty()) {
                ImGuiMCP::TextWrapped("%s", intro.c_str());
            }
            ImGuiMCP::TextWrapped("%s", "Changes are saved to Longwinter.user.ini and apply on the next update.");
            ImGuiMCP::Separator();
            const auto catalog = Mapper::SettingsCatalog();
            for (std::size_t i = 0; i < catalog.size(); ++i) {
                if (catalog[i].page == pages[page_index]) {
                    DrawEntry(i, catalog[i]);
                }
            }
        }

        // D180: the level in play by the menu's name for it; a test run's
        // [Debug] iNivel wins over the menu, and the line says so (as the
        // MCM Status did).
        std::string DifficultyText()
        {
            const auto* entry = Mapper::FindSetting("Geral", "iDificuldade");
            const auto names = entry ? Mapper::SettingChoices(*entry) : std::vector<std::string_view>{};
            const auto name = [&](int a_value) {
                return a_value >= 0 && a_value < static_cast<int>(names.size()) ? std::string(names[static_cast<std::size_t>(a_value)])
                                                                                : std::to_string(a_value);
            };
            const int forced = Settings::IntOr("Debug", "iNivel", -1);
            if (forced >= 0 && forced <= 2) {
                return name(forced) + " (test setting)";
            }
            return name(Settings::IntOr("Geral", "iDificuldade", 1));
        }

        void __stdcall RenderStatus()
        {
            RefreshFromDisk();
            const auto reading = Contract::Read(0x14);
            const int stage = std::clamp(reading.stage, 0, 9);
            ImGuiMCP::Text("Mod version: %s", Version::kString);
            ImGuiMCP::Text("Body temperature: %.1f", reading.temperature);
            ImGuiMCP::Text("Current stage: %s", Apply::ThermometerStageName(static_cast<Engine::Thermal::Stage>(stage)));
            const auto snapshot = Thermometer::Snapshot();
            ImGuiMCP::Text("In a shelter: %s", Apply::ShelterStatus(snapshot.input.shelter, reading.sheltered));
            ImGuiMCP::Text("Difficulty level: %s", DifficultyText().c_str());
            // D255: the reading the power shows, and what each worn piece does.
            if (snapshot.valid) {
                ImGuiMCP::Separator();
                for (const auto& line : Apply::ReadingLines(snapshot.input, snapshot.params, snapshot.thermometer)) {
                    ImGuiMCP::TextWrapped("%s", line.c_str());
                }
                ImGuiMCP::Separator();
                if (snapshot.pieces.empty()) {
                    ImGuiMCP::Text("%s", "Worn: nothing that covers you.");
                } else {
                    ImGuiMCP::Text("%s", "Worn (warmth, wind blocked):");
                    for (const auto& piece : snapshot.pieces) {
                        const std::string line = Apply::PieceLine(
                            piece.name, piece.insulation, piece.sealing, snapshot.params, piece.outer_cloak);
                        ImGuiMCP::BulletText("%s", line.c_str());
                    }
                }
            }
            // Fase 18 (D323): another copy of the guide book.
            ImGuiMCP::Separator();
            if (ImGuiMCP::Button("Take a copy of Notes for the Long Winter")) {
                Intro::GiveGuide("smf");
            }
            // Conserto rodada 10 C (D343): the first run, off for good or back in this game.
            bool refused = Intro::Refused();
            if (ImGuiMCP::Checkbox("Never show the first-run messages (any game)", &refused)) {
                Intro::SetRefused(refused, "smf");
            }
            if (ImGuiMCP::Button("Show the first-run messages again in this game")) {
                Intro::ResetSeen("smf");
            }
            ImGuiMCP::Separator();
            ImGuiMCP::TextWrapped("%s", "Settings are saved at once and apply on the next update. The advanced pages come last.");
        }

        template <std::size_t N>
        void __stdcall RenderPage()
        {
            DrawPage(N);
        }

        template <std::size_t... N>
        constexpr std::array<SKSEMenuFramework::Model::RenderFunction, sizeof...(N)> MakeRenderers(
            std::index_sequence<N...>)
        {
            return { &RenderPage<N>... };
        }

        constexpr auto kRenderers = MakeRenderers(std::make_index_sequence<kMaxPages>{});
    }

    void Register()
    {
        if (!SKSEMenuFramework::IsInstalled()) {
            spdlog::info("SettingsPage: SKSE Menu Framework not installed - settings stay in the MCM and "
                         "Longwinter.user.ini.");
            return;
        }
        const auto pages = Mapper::SettingsPages();
        SKSEMenuFramework::SetSection("Longwinter");
        SKSEMenuFramework::AddSectionItem(std::string(kStatusPage), RenderStatus);
        std::size_t added = 0;
        for (std::size_t i = 0; i < pages.size() && i < kRenderers.size(); ++i) {
            SKSEMenuFramework::AddSectionItem(std::string(pages[i]), kRenderers[i]);
            ++added;
        }
        if (added < pages.size()) {
            spdlog::warn("SettingsPage: {} of {} pages registered (raise kMaxPages).", added, pages.size());
        }
        SKSEMenuFramework::AddInputEvent(&CaptureKey);
        g_active = added > 0;
        spdlog::info("SettingsPage: Status and {} pages registered in SKSE Menu Framework {}; the MCM steps aside.",
            added, SKSEMenuFramework::GetMenuFrameworkVersion());
    }

    bool Active()
    {
        return g_active.load();
    }
}
