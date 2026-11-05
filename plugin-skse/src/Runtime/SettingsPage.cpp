#include "Runtime/SettingsPage.h"

#include "Mapper/IniWriter.h"
#include "Mapper/SettingsCatalog.h"
#include "Runtime/Settings.h"

// After the CommonLib headers (the precompiled header): SKSEMenuFramework.h
// names RE::InputEvent and std::filesystem without including them.
#include <filesystem>
#include "SKSEMenuFramework.h"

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
            ImGuiMCP::TextWrapped("%s", "Changes are saved to Longwinter.ini at once and apply on the next update.");
            if (Mapper::PageTier(pages[page_index]) == Mapper::SettingTier::Advanced) {
                ImGuiMCP::TextWrapped("%s", "Advanced: the numbers of the model. The defaults are the shipped balance.");
            }
            ImGuiMCP::Separator();
            const auto catalog = Mapper::SettingsCatalog();
            for (std::size_t i = 0; i < catalog.size(); ++i) {
                if (catalog[i].page == pages[page_index]) {
                    DrawEntry(i, catalog[i]);
                }
            }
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
                         "Longwinter.ini (D149).");
            return;
        }
        const auto pages = Mapper::SettingsPages();
        SKSEMenuFramework::SetSection("Longwinter");
        std::size_t added = 0;
        for (std::size_t i = 0; i < pages.size() && i < kRenderers.size(); ++i) {
            SKSEMenuFramework::AddSectionItem(std::string(pages[i]), kRenderers[i]);
            ++added;
        }
        if (added < pages.size()) {
            spdlog::warn("SettingsPage: {} of {} pages registered (raise kMaxPages).", added, pages.size());
        }
        spdlog::info("SettingsPage: {} pages registered in SKSE Menu Framework {}.", added,
            SKSEMenuFramework::GetMenuFrameworkVersion());
    }
}
