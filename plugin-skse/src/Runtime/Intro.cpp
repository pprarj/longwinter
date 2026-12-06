// Intro.cpp
// Longwinter - Runtime (Fase 18, D317-D323). See Intro.h.

#include "Runtime/Intro.h"

#include "Apply/IntroMemory.h"
#include "Mapper/CampPluginIds.inc"
#include "Runtime/Camp.h"
#include "Runtime/Config.h"
#include "Runtime/Rescue.h"

#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <random>
#include <sstream>
#include <string>

namespace Longwinter::Runtime::Intro
{
    namespace
    {
        using Apply::IntroEvent;
        using Apply::kIntroEventCount;

        struct Forms
        {
            std::array<RE::TESGlobal*, kIntroEventCount> shown{};
            RE::TESObjectBOOK* book = nullptr;
            // D343: the game's id, two halves of 24 bits in the save.
            RE::TESGlobal* game_high = nullptr;
            RE::TESGlobal* game_low = nullptr;
            bool ready = false;
        };

        // D343: what each game has seen, in the player's file outside the
        // save, and the refusal. Under M().
        struct Memory
        {
            Apply::IntroMemory data;
            std::uint64_t game_id = 0;
            std::filesystem::path path;
            bool loaded = false;
            bool rewrite_logged = false;
        };

        struct State
        {
            Apply::IntroQueue queue;
            float since_load = 0.0f;
            float since_last = 1.0e9f;
            // The last wait logged, so a wait is one line and not one per tick.
            int last_wait_event = -1;
            Apply::IntroReason last_wait_reason = Apply::IntroReason::None;
            std::uint32_t noted_logged = 0;
        };

        Forms& F()
        {
            static Forms forms;
            return forms;
        }

        State& S()
        {
            static State state;
            return state;
        }

        std::mutex& M()
        {
            static std::mutex mutex;
            return mutex;
        }

        Memory& Mem()
        {
            static Memory memory;
            return memory;
        }

        // The player's file sits beside the SKSE logs (My Games), outside
        // the save and outside the mod's folder, so a reinstall keeps it.
        std::filesystem::path MemoryPath()
        {
            const auto dir = SKSE::log::log_directory();
            if (!dir) {
                return {};
            }
            return *dir / "Longwinter_Seen.txt";
        }

        // The caller holds M().
        void LoadMemory()
        {
            auto& m = Mem();
            m.loaded = true;
            m.path = MemoryPath();
            if (m.path.empty()) {
                spdlog::warn("INTRO memory path unknown; only the save keeps what was seen");
                return;
            }
            std::ifstream in(m.path, std::ios::binary);
            if (!in) {
                spdlog::info("INTRO memory none yet path={}", m.path.string());
                return;
            }
            std::stringstream text;
            text << in.rdbuf();
            m.data = Apply::ParseIntroMemory(text.str());
            spdlog::info("INTRO memory loaded path={} games={} refused={:d}", m.path.string(), m.data.seen.size(), m.data.refused);
        }

        // The caller holds M(). Written whole to a .tmp and renamed over, so
        // a crash mid-write leaves the old file.
        void SaveMemory(const char* why)
        {
            auto& m = Mem();
            if (m.path.empty()) {
                return;
            }
            std::filesystem::path tmp = m.path;
            tmp += ".tmp";
            {
                std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
                if (!out) {
                    spdlog::warn("INTRO memory not saved why={} reason=open_failed path={}", why, tmp.string());
                    return;
                }
                out << Apply::SerializeIntroMemory(m.data);
                if (!out) {
                    spdlog::warn("INTRO memory not saved why={} reason=write_failed", why);
                    return;
                }
            }
            std::error_code ec;
            std::filesystem::rename(tmp, m.path, ec);
            if (ec) {
                spdlog::warn("INTRO memory not saved why={} reason=rename_failed ({})", why, ec.message());
                return;
            }
            spdlog::info("INTRO memory saved why={} games={} refused={:d} game={:012X} seen=0x{:03X}", why, m.data.seen.size(),
                m.data.refused, m.game_id, Apply::SeenBits(m.data, m.game_id));
        }

        std::uint64_t ReadGameId()
        {
            const auto& f = F();
            if (!f.game_high || !f.game_low) {
                return 0;
            }
            const auto half = [](float v) -> std::uint32_t {
                return std::isfinite(v) && v > 0.0f ? static_cast<std::uint32_t>(std::lround(v)) & Apply::kGameIdHalfMask : 0u;
            };
            return Apply::ComposeGameId(half(f.game_high->value), half(f.game_low->value));
        }

        void WriteGameId(std::uint64_t id)
        {
            auto& f = F();
            if (f.game_high) {
                f.game_high->value = static_cast<float>(Apply::GameIdHigh(id));
            }
            if (f.game_low) {
                f.game_low->value = static_cast<float>(Apply::GameIdLow(id));
            }
        }

        bool AnyMenuOpen(RE::UI* ui)
        {
            if (!ui) {
                return false;
            }
            if (ui->GameIsPaused()) {
                return true;
            }
            static constexpr std::array kMenus = { RE::DialogueMenu::MENU_NAME, RE::MessageBoxMenu::MENU_NAME,
                RE::LoadingMenu::MENU_NAME, RE::MainMenu::MENU_NAME, RE::Console::MENU_NAME, RE::CraftingMenu::MENU_NAME,
                RE::BookMenu::MENU_NAME, RE::BarterMenu::MENU_NAME, RE::ContainerMenu::MENU_NAME,
                RE::InventoryMenu::MENU_NAME, RE::MapMenu::MENU_NAME, RE::LockpickingMenu::MENU_NAME,
                RE::SleepWaitMenu::MENU_NAME, RE::RaceSexMenu::MENU_NAME, RE::FaderMenu::MENU_NAME };
            for (const auto& name : kMenus) {
                if (ui->IsMenuOpen(name)) {
                    return true;
                }
            }
            return false;
        }

        bool ControlsLocked()
        {
            const auto* controls = RE::ControlMap::GetSingleton();
            return controls && (!controls->IsMovementControlsEnabled() || !controls->IsFightingControlsEnabled());
        }

        // The save's own flags (D317).
        std::array<bool, kIntroEventCount> SaveFlags()
        {
            std::array<bool, kIntroEventCount> shown{};
            const auto& forms = F();
            for (std::size_t i = 0; i < kIntroEventCount; ++i) {
                shown[i] = forms.shown[i] && forms.shown[i]->value >= 1.0f;
            }
            return shown;
        }

        // D343: shown in this game, by the file or by the save. Under M().
        std::array<bool, kIntroEventCount> ReadShown()
        {
            return Apply::MergeSeen(Apply::SeenBits(Mem().data, Mem().game_id), SaveFlags());
        }

        // D343: a box of the first run offers to turn the first run off.
        class IntroBoxCallback final : public RE::IMessageBoxCallback
        {
        public:
            void Run(std::uint8_t a_button) override
            {
                if (a_button == 1) {
                    SetRefused(true, "box");
                }
            }
        };

        int CopiesCarried(RE::PlayerCharacter* player, RE::TESObjectBOOK* book)
        {
            if (!player || !book) {
                return 0;
            }
            const auto counts = player->GetInventoryCounts([book](RE::TESBoundObject& object) { return &object == book; });
            const auto it = counts.find(book);
            return it == counts.end() ? 0 : it->second;
        }

        // Puts one copy in the pack; false when the book did not resolve.
        bool AddBook(RE::PlayerCharacter* player)
        {
            auto* book = F().book;
            if (!player || !book) {
                return false;
            }
            player->AddObjectToContainer(book, nullptr, 1, nullptr);
            return true;
        }

        void ShowText(const std::string& text, bool box, bool refusable = false)
        {
            if (box && refusable) {
                const RE::BSTSmartPointer<RE::IMessageBoxCallback> callback{ new IntroBoxCallback() };
                if (Camp::ShowBox(text.c_str(), { "OK", "Don't show these again" }, callback)) {
                    return;
                }
            } else if (box && Camp::ShowInfoBox(text.c_str())) {
                return;
            }
            RE::SendHUDMessage::ShowHUDMessage(text.c_str());
        }

        // Shows one event and writes its flag. The caller holds the mutex.
        void Show(RE::PlayerCharacter* player, IntroEvent event, const Apply::IntroParams& params)
        {
            const auto i = static_cast<std::size_t>(event);
            const std::string& text = params.texto[i];
            const char* form = "item";
            if (event == IntroEvent::Book) {
                const int before = CopiesCarried(player, F().book);
                if (!AddBook(player)) {
                    spdlog::warn("INTRO event=book not given reason=book_unresolved");
                    return;
                }
                RE::SendHUDMessage::ShowHUDMessage(text.c_str());
                spdlog::info("INTRO event=book shown form=item copies={}->{}", before, CopiesCarried(player, F().book));
            } else {
                const bool box = event == IntroEvent::Welcome || params.forma == Apply::IntroForm::Box;
                ShowText(text, box, true);
                form = box ? "box" : "notification";
                S().since_last = 0.0f;
                spdlog::info("INTRO event={} shown form={} since_load={:.1f}s", Apply::ToString(event), form, S().since_load);
            }
            if (auto* glob = F().shown[i]) {
                glob->value = 1.0f;
            }
            // D343: and the game's line in the player's file.
            if (Apply::MarkSeen(Mem().data, Mem().game_id, event)) {
                SaveMemory(std::string(Apply::ToString(event)).c_str());
            }
        }
    }

    void Initialize()
    {
        auto& forms = F();
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler) {
            spdlog::warn("INTRO init failed reason=no_data_handler");
            return;
        }
        int found = 0;
        for (std::size_t i = 0; i < kIntroEventCount; ++i) {
            forms.shown[i] = handler->LookupForm<RE::TESGlobal>(LW_GLOB_INTRO_FIRST + static_cast<RE::FormID>(i),
                LW_CORE_PLUGIN_NAME);
            found += forms.shown[i] != nullptr;
        }
        forms.book = handler->LookupForm<RE::TESObjectBOOK>(LW_BOOK_GUIDE, LW_CORE_PLUGIN_NAME);
        forms.game_high = handler->LookupForm<RE::TESGlobal>(LW_GLOB_GAME_ID_HIGH, LW_CORE_PLUGIN_NAME);
        forms.game_low = handler->LookupForm<RE::TESGlobal>(LW_GLOB_GAME_ID_LOW, LW_CORE_PLUGIN_NAME);
        forms.ready = found == static_cast<int>(kIntroEventCount);
        spdlog::info("INTRO init globals={}/{} book={:d} game_id_globals={:d} ready={:d}", found, kIntroEventCount,
            forms.book != nullptr, forms.game_high && forms.game_low, forms.ready);
        std::lock_guard lock(M());
        LoadMemory();
    }

    void BeginGame(bool new_game, const char* reason)
    {
        std::lock_guard lock(M());
        auto& m = Mem();
        if (!m.loaded) {
            LoadMemory();
        }
        std::uint64_t id = ReadGameId();
        const char* kind = "save";
        if (new_game) {
            // A new game has seen nothing, whatever the last one left in memory.
            for (auto* glob : F().shown) {
                if (glob) {
                    glob->value = 0.0f;
                }
            }
            std::random_device device;
            std::uint64_t random = (static_cast<std::uint64_t>(device()) << 32) ^ device();
            random ^= static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
            id = Apply::NewGameId(random);
            kind = "new";
            WriteGameId(id);
        } else if (id == 0) {
            const auto* player = RE::PlayerCharacter::GetSingleton();
            const char* name = player ? player->GetName() : nullptr;
            id = Apply::LegacyGameId(name ? name : "");
            kind = "legacy";
            WriteGameId(id);
        }
        m.game_id = id;
        m.rewrite_logged = false;
        // The save's own flags join the file: an old save's migration, and a
        // file deleted by hand rebuilt from what the save knows.
        const std::uint32_t save_bits = new_game ? 0u : Apply::BitsOf(SaveFlags());
        spdlog::info("INTRO game id={:012X} kind={} reason={} save_seen=0x{:03X} file_seen=0x{:03X} refused={:d} globals={:d}", id,
            kind, reason ? reason : "?", save_bits, Apply::SeenBits(m.data, id), m.data.refused,
            F().game_high && F().game_low);
        if (Apply::MarkSeenBits(m.data, id, save_bits)) {
            SaveMemory(kind);
        }
    }

    bool Refused()
    {
        std::lock_guard lock(M());
        if (!Mem().loaded) {
            LoadMemory();
        }
        return Mem().data.refused;
    }

    void SetRefused(bool refused, const char* source)
    {
        std::lock_guard lock(M());
        auto& m = Mem();
        if (!m.loaded) {
            LoadMemory();
        }
        const bool before = m.data.refused;
        m.data.refused = refused;
        spdlog::info("INTRO refused {:d}->{:d} source={}", before, refused, source ? source : "?");
        if (before != refused) {
            SaveMemory("refused");
        }
    }

    void ResetSeen(const char* source)
    {
        auto* tasks = SKSE::GetTaskInterface();
        const std::string from = source ? source : "?";
        const auto reset = [from]() {
            std::lock_guard lock(M());
            auto& m = Mem();
            const std::uint32_t before = Apply::SeenBits(m.data, m.game_id);
            const bool changed = Apply::ForgetSeen(m.data, m.game_id);
            for (std::size_t i = 0; i < kIntroEventCount; ++i) {
                if (i != static_cast<std::size_t>(IntroEvent::Book) && F().shown[i]) {
                    F().shown[i]->value = 0.0f;
                }
            }
            auto& s = S();
            s.noted_logged = 0;
            s.last_wait_event = -1;
            s.queue.Note(IntroEvent::Welcome);
            spdlog::info("INTRO seen reset source={} game={:012X} seen=0x{:03X}->0x{:03X}", from, m.game_id, before,
                Apply::SeenBits(m.data, m.game_id));
            if (changed) {
                SaveMemory("reset");
            }
        };
        if (tasks) {
            tasks->AddTask(reset);
        } else {
            reset();
        }
    }

    void Reset(const char* reason)
    {
        std::lock_guard lock(M());
        auto& s = S();
        s.queue = {};
        s.since_load = 0.0f;
        s.since_last = 1.0e9f;
        s.last_wait_event = -1;
        s.last_wait_reason = Apply::IntroReason::None;
        s.noted_logged = 0;
        s.queue.Note(IntroEvent::Book);
        s.queue.Note(IntroEvent::Welcome);
        const auto shown = ReadShown();
        spdlog::info("INTRO reset ({}) book_shown={:d} welcome_shown={:d} ready={:d}", reason,
            shown[static_cast<std::size_t>(IntroEvent::Book)], shown[static_cast<std::size_t>(IntroEvent::Welcome)],
            F().ready);
    }

    void Note(IntroEvent event, const char* source)
    {
        const auto i = static_cast<std::size_t>(event);
        if (i >= kIntroEventCount || !F().ready) {
            return;
        }
        std::lock_guard lock(M());
        if (ReadShown()[i]) {
            return; // shown in this game (D343): nothing to queue, nothing to log
        }
        auto& s = S();
        if (s.queue.Has(event)) {
            return;
        }
        s.queue.Note(event);
        const std::uint32_t bit = 1u << static_cast<std::uint32_t>(i);
        if ((s.noted_logged & bit) == 0) {
            s.noted_logged |= bit;
            spdlog::info("INTRO event={} noted source={}", Apply::ToString(event), source);
        }
    }

    void OnTick(RE::PlayerCharacter* player, float delta_seconds)
    {
        if (!player || !F().ready) {
            return;
        }
        std::lock_guard lock(M());
        auto& s = S();
        s.since_load += delta_seconds;
        s.since_last += delta_seconds;
        // D343: a game id the engine put back to the plugin's value after the
        // new game is written again; one line per game.
        auto& m = Mem();
        if (m.game_id != 0) {
            const std::uint64_t now = ReadGameId();
            if (now != m.game_id) {
                WriteGameId(m.game_id);
                if (!m.rewrite_logged) {
                    m.rewrite_logged = true;
                    spdlog::info("INTRO game id rewritten was={:012X} id={:012X}", now, m.game_id);
                }
            }
        }
        if (s.queue.Empty()) {
            return;
        }
        Apply::IntroParams params = Config::Get().Visual().inicio;
        params.recusado = m.data.refused; // D343
        Apply::IntroMoment moment;
        moment.in_combat = player->IsInCombat();
        moment.menu_open = AnyMenuOpen(RE::UI::GetSingleton());
        moment.controls_locked = ControlsLocked();
        moment.busy = Rescue::Active() || Camp::BlueprintActive();
        moment.seconds_since_load = s.since_load;
        moment.seconds_since_last = s.since_last;
        const Apply::IntroStep step = Apply::StepIntro(s.queue, ReadShown(), params, moment);
        if (step.dropped && step.dropped_reason != Apply::IntroReason::AlreadyShown) {
            spdlog::info("INTRO event={} skipped reason={}", Apply::ToString(*step.dropped),
                Apply::ToString(step.dropped_reason));
        }
        if (step.show) {
            Show(player, *step.show, params);
            s.last_wait_event = -1;
            s.last_wait_reason = Apply::IntroReason::None;
            return;
        }
        if (step.waiting) {
            const int event = static_cast<int>(*step.waiting);
            if (event != s.last_wait_event || step.waiting_reason != s.last_wait_reason) {
                s.last_wait_event = event;
                s.last_wait_reason = step.waiting_reason;
                spdlog::info("INTRO event={} waiting reason={} since_load={:.1f}s since_last={:.1f}s",
                    Apply::ToString(*step.waiting), Apply::ToString(step.waiting_reason), s.since_load,
                    (std::min)(s.since_last, 99999.0f));
            }
        }
    }

    bool KitLessonEnabled()
    {
        const auto& params = Config::Get().Visual().inicio;
        const bool refused = Refused(); // D343
        const bool on = !refused && params.ligado && params.avisos && params.aviso_kit;
        if (!on) {
            spdlog::info("INTRO event=kit_lesson skipped reason={}",
                refused ? "refused" : (!params.ligado ? "intro_off" : (!params.avisos ? "hints_off" : "event_off")));
        }
        return on;
    }

    void GiveGuide(const char* source)
    {
        auto* tasks = SKSE::GetTaskInterface();
        const std::string from = source ? source : "?";
        const auto give = [from]() {
            auto* player = RE::PlayerCharacter::GetSingleton();
            const int before = CopiesCarried(player, F().book);
            const bool given = AddBook(player);
            if (given) {
                RE::SendHUDMessage::ShowHUDMessage(Config::Get().Visual().inicio.texto[0].c_str());
            }
            spdlog::info("INTRO guide given={:d} source={} copies={}->{}", given, from, before, CopiesCarried(player, F().book));
        };
        if (tasks) {
            tasks->AddTask(give);
        } else {
            give();
        }
    }

    void ShowWarning(const std::string& text, const char* what)
    {
        const bool box = Config::Get().Visual().inicio.forma == Apply::IntroForm::Box;
        ShowText(text, box);
        spdlog::info("WARN {} shown form={}", what ? what : "?", box ? "box" : "notification");
    }
}
