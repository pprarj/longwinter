#include "Runtime/ClothingPage.h"

#include "Mapper/Clothing.h"
#include "Runtime/Config.h"
#include "Runtime/Reader.h"
#include "Runtime/SliderArrows.h"

#include "SKSEMenuFramework.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <format>
#include <memory>

namespace Longwinter::Runtime::ClothingPage
{
    namespace
    {
        using namespace Mapper;
        using Clock = std::chrono::steady_clock;
        using namespace std::chrono_literals;

        struct Row
        {
            std::optional<ClothingKey> key;
            std::optional<ClothingOverride> saved;
            std::string label;
            PieceReading reading;
            bool equipped = false;
            bool cloak_accessory = false;
            bool using_cloak = false;
        };

        struct PageReading
        {
            std::vector<Row> rows;
            ClothingTotals total;
            bool player_ready = false;
        };

        struct Edit
        {
            ClothingKey key;
            std::optional<ClothingOverride> expected;
            std::optional<ClothingOverride> desired;
        };

        struct Publication
        {
            PageReading reading;
            const char* message = "";
            std::uint64_t edit_sequence = 0;
            bool edit_applied = false;
        };

        std::atomic<std::shared_ptr<const Publication>> g_reading;
        std::atomic<bool> g_pending{ false };

        std::string IdentityLabel(const ClothingKey& key)
        {
            return std::format("{} | {:06X}", key.plugin, key.local_id);
        }

        PageReading ReadPage()
        {
            PageReading reading;
            auto* player = RE::PlayerCharacter::GetSingleton();
            reading.player_ready = player && player->GetParentCell() && player->Is3DLoaded();
            const auto& config = Config::Get();
            if (reading.player_ready) {
                auto worn = Reader::Get().ReadWornClothing(player, true, true);
                for (const auto& piece : worn) {
                    auto label = piece.name.empty() ? std::string("Unnamed armor") : piece.name;
                    if (piece.key) {
                        label += std::format(" ({})", IdentityLabel(*piece.key));
                    }
                    reading.rows.push_back({ piece.key, piece.personal, std::move(label),
                        ReadPiece(piece, config.Mapper()), true, IsCloakAccessory(piece.slot_mask), UsesCloakLayer(piece) });
                }
                std::vector<ClothingPiece> selected;
                for (const auto index : SelectWornClothing(worn)) {
                    selected.push_back(std::move(worn[index]));
                }
                reading.total = MapClothing(selected, config.Mapper());
                std::ranges::sort(reading.rows, {}, &Row::label);
            }
            for (const auto& [key, saved] : config.Clothing()) {
                if (!Reader::ClothingAvailable(key)) {
                    reading.rows.push_back({ key, saved, "Unavailable: " + IdentityLabel(key), {}, false });
                }
            }
            return reading;
        }

        std::optional<ClothingOverride> Entry(const ClothingOverrides& values, const ClothingKey& key)
        {
            const auto entry = values.find(key);
            return entry == values.end() ? std::nullopt : std::optional{entry->second};
        }

        const char* WriteEdit(const Edit& edit, const PageReading& current)
        {
            if (edit.desired) {
                const auto row = std::ranges::find_if(current.rows,
                    [&](const Row& item) { return item.equipped && item.key == edit.key; });
                if (row == current.rows.end()) {
                    return "Equip the item before applying an adjustment.";
                }
                if (edit.desired->cloak == ClothingCloak::Yes && !row->cloak_accessory) {
                    return "Only an accessory can count as a separate cloak.";
                }
            }
            auto& files = PreferenceFiles::Get();
            const auto base = files.Read();
            if (!base.bytes) {
                return "Could not read your preferences. No change applied.";
            }
            const auto written_before = Entry(ReadClothingOverrides(Ini::Parse(*base.bytes)), edit.key);
            if (written_before != edit.expected) {
                return "This adjustment changed on disk. Reload the item before editing again.";
            }
            if (written_before == edit.desired) {
                return "There is no change to save.";
            }
            std::string text = *base.bytes;
            if (!EditClothingOverride(text, edit.key, edit.desired) ||
                Entry(ReadClothingOverrides(Ini::Parse(text)), edit.key) != edit.desired) {
                return "The adjustment could not be saved in your preferences.";
            }
            if (const auto error = files.Store(base, text)) {
                spdlog::warn("Clothing: preference write failed for {} ({})", IdentityLabel(edit.key), error.message());
                return "Could not save your preferences. No change applied.";
            }
            const auto saved = files.Read();
            auto& config = Config::Get();
            config.RequestReload();
            if (!saved.bytes || saved.stamp.source != PreferenceSource::Personal ||
                Entry(ReadClothingOverrides(Ini::Parse(*saved.bytes)), edit.key) != edit.desired ||
                !config.ReloadIfChanged() || Entry(config.Clothing(), edit.key) != edit.desired) {
                return "Could not confirm the saved adjustment. Check your preferences.";
            }
            return nullptr;
        }

        bool QueueRead(std::optional<Edit> edit = std::nullopt)
        {
            auto* tasks = SKSE::GetTaskInterface();
            if (!tasks || g_pending.exchange(true)) {
                return false;
            }
            tasks->AddTask([edit = std::move(edit)] {
                Config::Get().ReloadIfChanged();
                auto current = ReadPage();
                const auto last = g_reading.load();
                const char* message = last ? last->message : "";
                auto edit_sequence = last ? last->edit_sequence : 0;
                bool edit_applied = last && last->edit_applied;
                if (edit) {
                    ++edit_sequence;
                    const auto before = current.total;
                    const auto error = WriteEdit(*edit, current);
                    edit_applied = !error;
                    Config::Get().ReloadIfChanged();
                    current = ReadPage();
                    if (error) {
                        message = error;
                    } else {
                        message = edit->desired ? "Adjustment applied." : "Automatic reading restored.";
                        spdlog::info("Clothing: {} {} insulation={:.2f}->{:.2f} sealing={:.3f}->{:.3f} volume={:.2f}->{:.2f}",
                            edit->desired ? "applied" : "restored", IdentityLabel(edit->key),
                            before.insulation, current.total.insulation, before.sealing, current.total.sealing,
                            before.volume, current.total.volume);
                    }
                }
                g_reading.store(std::make_shared<const Publication>(Publication{
                    std::move(current), message, edit_sequence, edit_applied }));
                g_pending.store(false);
            });
            return true;
        }

        const char* SourceName(ClothingSource source)
        {
            switch (source) {
            case ClothingSource::Personal: return "Personal adjustment";
            case ClothingSource::SharedMaterial: return "Shared material profile";
            default: return "Automatic reading";
            }
        }

        void ShowValues(const MaterialValues& values)
        {
            ImGuiMCP::Text("Insulation %.1f   Wind blocked %.0f%%   Bulk %.1f",
                values.insulation, values.sealing * 100.0f, values.volume);
        }
    }

    void __stdcall Render()
    {
        static auto next = Clock::time_point{};
        const auto refresh = [] {
            if (const auto now = Clock::now(); now >= next && !g_pending.load()) {
                next = now + 500ms;
                QueueRead();
            }
        };
        ImGuiMCP::TextWrapped("%s", "Review equipped items and save personal adjustments to Longwinter.user.ini.");
        const auto snapshot = g_reading.load();
        if (!snapshot) {
            ImGuiMCP::Text("%s", "Reading equipped items...");
            refresh();
            return;
        }
        if (*snapshot->message) {
            ImGuiMCP::TextWrapped("%s", snapshot->message);
        }
        const auto& reading = snapshot->reading;
        if (reading.player_ready) {
            ImGuiMCP::Text("%s", "Total clothing");
            ShowValues({ reading.total.insulation, reading.total.sealing, reading.total.volume });
        }
        if (reading.rows.empty()) {
            ImGuiMCP::Text("%s", reading.player_ready ? "No equipped armor or clothing." : "Load a game to read your clothing.");
            refresh();
            return;
        }
        ImGuiMCP::Separator();

        static std::optional<ClothingKey> selected_key;
        static int selected = 0;
        static std::optional<ClothingOverride> expected;
        static ClothingOverride draft;
        static bool dirty = false;
        static std::uint64_t awaiting = 0;
        if (selected_key) {
            const auto found = std::ranges::find_if(reading.rows, [&](const Row& row) { return row.key == selected_key; });
            selected = found == reading.rows.end() ? 0 : static_cast<int>(found - reading.rows.begin());
        }
        selected = std::clamp(selected, 0, static_cast<int>(reading.rows.size()) - 1);
        std::vector<const char*> labels;
        for (const auto& row : reading.rows) {
            labels.push_back(row.label.c_str());
        }
        const bool changed = ImGuiMCP::Combo("Item", &selected, labels.data(), static_cast<int>(labels.size()));
        const auto& row = reading.rows[static_cast<std::size_t>(selected)];
        const bool edit_ended = awaiting != 0 && snapshot->edit_sequence >= awaiting;
        if (edit_ended) {
            awaiting = 0;
        }
        const bool pending = g_pending.load() || awaiting != 0;
        if (changed || row.key != selected_key || ((!dirty || (edit_ended && snapshot->edit_applied)) && row.saved != expected)) {
            selected_key = row.key;
            expected = row.saved;
            draft = row.saved.value_or(ClothingOverride{});
            if (draft.material != ClothingMaterial::Custom) {
                draft.custom = row.reading.values;
            }
            dirty = false;
        }
        if (row.equipped) {
            ImGuiMCP::Text("%s", SourceName(row.reading.source));
            ShowValues(row.reading.values);
            if (row.using_cloak) {
                ImGuiMCP::Text("%s", "Eligible as an outer cloak.");
            } else if (!row.reading.covers) {
                ImGuiMCP::Text("%s", "This item does not cover a body zone.");
            }
        } else {
            ImGuiMCP::TextWrapped("%s", "This item is unavailable. Its adjustment will return with its plugin.");
        }
        if (!row.key) {
            ImGuiMCP::Text("%s", "This item has no persistent plugin identity.");
            refresh();
            return;
        }
        if (row.equipped) {
            constexpr const char* materials[]{ "Automatic material", "Light cloth", "Wool", "Fur", "Waxed cloth", "Customize" };
            int material = static_cast<int>(draft.material);
            if (ImGuiMCP::Combo("Use a material", &material, materials, static_cast<int>(std::size(materials)))) {
                draft.material = static_cast<ClothingMaterial>(material);
                dirty = true;
            }
            ImGuiMCP::TextWrapped("%s", "Wool insulates more than Light cloth and less than Fur.");
            if (draft.material == ClothingMaterial::Custom) {
                const auto insulation = SliderArrows::Float("Insulation", draft.custom.insulation, 0.0f, 100.0f, 1);
                const auto sealing = SliderArrows::Float("Wind sealing", draft.custom.sealing, 0.0f, 1.0f, 2);
                const auto bulk = SliderArrows::Float("Bulk", draft.custom.volume, 0.0f, 100.0f, 1);
                dirty |= insulation.Changed() || sealing.Changed() || bulk.Changed();
            } else if (draft.material != ClothingMaterial::Automatic) {
                ShowValues(ClothingPreset(draft.material));
            }
            if (row.cloak_accessory) {
                constexpr const char* cloaks[]{ "Automatic", "Use as a cloak", "Do not use as a cloak" };
                int cloak = static_cast<int>(draft.cloak);
                if (ImGuiMCP::Combo("Cloak treatment", &cloak, cloaks, static_cast<int>(std::size(cloaks)))) {
                    draft.cloak = static_cast<ClothingCloak>(cloak);
                    dirty = true;
                }
            }
            if (!pending && ImGuiMCP::Button("Apply")) {
                auto desired = draft;
                if (desired.material != ClothingMaterial::Custom) {
                    desired.custom = {};
                }
                if (!row.cloak_accessory) {
                    desired.cloak = ClothingCloak::Automatic;
                }
                const bool automatic = desired.material == ClothingMaterial::Automatic && desired.cloak == ClothingCloak::Automatic;
                if (QueueRead(Edit{ *row.key, expected, automatic ? std::nullopt : std::optional{desired} })) {
                    awaiting = snapshot->edit_sequence + 1;
                }
            }
        }
        if (row.saved && !pending && ImGuiMCP::Button("Restore automatic reading")) {
            if (QueueRead(Edit{ *row.key, row.saved, std::nullopt })) {
                awaiting = snapshot->edit_sequence + 1;
            }
        }
        if (!pending && dirty && ImGuiMCP::Button("Reload item from preferences")) {
            expected = row.saved;
            draft = row.saved.value_or(ClothingOverride{});
            if (draft.material != ClothingMaterial::Custom) {
                draft.custom = row.reading.values;
            }
            dirty = false;
        }
        refresh();
    }
}
