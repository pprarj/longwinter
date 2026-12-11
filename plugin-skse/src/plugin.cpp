// plugin.cpp
// Longwinter
//
// The player's thermal tick runs from a PlayerCharacter::Update hook
// (Runtime/Tick), reads the game through Runtime/Reader, maps through the
// pure Mapper, runs the Engine, and applies what the pure Apply layer decides
// through Runtime/Consequences.

#include "Runtime/HotMeal.h"
#include "Runtime/FoodCard.h"
#include "Runtime/Intro.h"
#include "Runtime/Camp.h"
#include "Runtime/CampPersistence.h"
#include "Runtime/Config.h"
#include "Runtime/HeatIdle.h"
#include "Runtime/Visual.h"
#include "Runtime/Consequences.h"
#include "Runtime/Contract.h"
#include "Runtime/Magic.h"
#include "Runtime/Reader.h"
#include "Runtime/Rescue.h"
#include "Runtime/Rest.h"
#include "Runtime/Settings.h"
#include "Runtime/SettingsPage.h"
#include "Runtime/CampWheel.h"
#include "Runtime/Skill.h"
#include "Runtime/StageEffect.h"
#include "Runtime/Thermometer.h"
#include "Runtime/Tick.h"
#include "Mapper/CampPluginIds.inc"
#include "Mapper/LoadArm.h"
#include "Version.h"

#include <spdlog/sinks/basic_file_sink.h>

#include <format>

namespace
{
    bool InitLog()
    {
        auto path = SKSE::log::log_directory();
        if (!path) {
            return false;
        }

        *path /= std::format("{}.log", Longwinter::Version::kProjectName);

        auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
        auto log = std::make_shared<spdlog::logger>("global log", std::move(sink));

#ifndef NDEBUG
        log->set_level(spdlog::level::trace);
        log->flush_on(spdlog::level::trace);
#else
        log->set_level(spdlog::level::info);
        log->flush_on(spdlog::level::info);
#endif

        spdlog::set_default_logger(std::move(log));
        spdlog::set_pattern("[%H:%M:%S.%e] [%l] %v");

        return true;
    }

    // D153: the version global answers the DLL that is loaded. The record is
    // Constant in the plugin; writing it on every load as well means no save,
    // however old, can hand the contract an older number.
    void WriteVersionGlobal(const char* when)
    {
        auto* handler = RE::TESDataHandler::GetSingleton();
        auto* global = handler ? handler->LookupForm<RE::TESGlobal>(LW_GLOB_VERSION, LW_CORE_PLUGIN_NAME) : nullptr;
        if (!global) {
            spdlog::warn("VERSION global {:03X} not found in {} ({}) - GetVersion() answers 0.", LW_GLOB_VERSION,
                LW_CORE_PLUGIN_NAME, when);
            return;
        }
        const float before = global->value;
        global->value = static_cast<float>(Longwinter::Version::kContract);
        spdlog::info("VERSION global {} -> {} ({})", before, global->value, when);
    }

    // Conserto 1.7.104: one arm per load, by the load message or, when it
    // does not arrive, by the fallback. Touched on the game thread only.
    Longwinter::Mapper::LoadArmGate g_loadArm;

    // The sequence that arms a loaded game - the same for both messages and
    // for the fallback.
    void ArmGame(const char* reason, bool new_game)
    {
        Longwinter::Runtime::Intro::BeginGame(new_game, reason); // D343
        Longwinter::Runtime::Tick::Reset(reason, new_game);
        Longwinter::Runtime::Skill::Reset(reason);
        Longwinter::Runtime::Camp::OnGameLoaded(reason);
        WriteVersionGlobal(reason);
    }

    void OnLoadMessage(const char* reason, bool new_game)
    {
        if (Longwinter::Mapper::OnLoadMessage(g_loadArm) == Longwinter::Mapper::ArmAction::AlreadyArmed) {
            spdlog::info("Tick: {} arrived after the fallback; this load was already set up, nothing repeated.", reason);
            return;
        }
        ArmGame(reason, new_game);
    }

    void BeginLoad(const char* why)
    {
        const bool was = g_loadArm.armed_this_load;
        Longwinter::Mapper::BeginLoad(g_loadArm);
        if (was) {
            spdlog::info("Tick: load boundary ({}), the fallback is valid again.", why);
        }
    }

    bool WorldReady()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* cell = player ? player->GetParentCell() : nullptr;
        auto* ui = RE::UI::GetSingleton();
        return cell && cell->IsAttached() && player->Is3DLoaded() && ui && !ui->GameIsPaused() &&
               !ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) && !ui->IsMenuOpen(RE::MainMenu::MENU_NAME);
    }

    void WatchFrame(float frame_delta)
    {
        if (g_loadArm.armed_this_load) {
            return;
        }
        if (Longwinter::Mapper::OnFrame(g_loadArm, WorldReady(), frame_delta) == Longwinter::Mapper::ArmAction::Arm) {
            ArmGame("fallback: no load message", false);
        }
    }

    // Quitting to the main menu ends the game in play; on a runtime without
    // kPreLoadGame this is the boundary the next load is counted from.
    struct MainMenuSink final : RE::BSTEventSink<RE::MenuOpenCloseEvent>
    {
        RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event,
            RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
        {
            if (a_event && a_event->opening && std::string_view(a_event->menuName.c_str()) == RE::MainMenu::MENU_NAME) {
                BeginLoad("main menu");
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    } g_mainMenuSink;

    void OnMessage(SKSE::MessagingInterface::Message* a_message)
    {
        switch (a_message->type) {
        case SKSE::MessagingInterface::kDataLoaded: {
            Longwinter::Runtime::Config::Get().MigrateLegacyPreferences();
            Longwinter::Runtime::Config::Get().ReloadIfChanged();
            const auto& visual = Longwinter::Runtime::Config::Get().Visual();
            Longwinter::Runtime::HeatIdle::ConfigureBoot(visual.sinal_calor_ligado, visual.sinal_calor_movimento_ligado);
            Longwinter::Runtime::Reader::Get().ResolveHeatSeed();
            Longwinter::Runtime::Reader::Get().ResolveIceBases();
            Longwinter::Runtime::Reader::Get().ResolveNaturalHeat();
            Longwinter::Runtime::Reader::Get().ResolveExternalColdTents();
            Longwinter::Runtime::Reader::Get().ResolvePerks();
            Longwinter::Runtime::Camp::Initialize();
            Longwinter::Runtime::Rest::Initialize();
            Longwinter::Runtime::Consequences::Initialize();
            Longwinter::Runtime::StageEffect::RegisterMenuProbe(); // D340
            Longwinter::Runtime::Rescue::Initialize();
            Longwinter::Runtime::Magic::Initialize();
            Longwinter::Runtime::HotMeal::Register(); // Fase 15
            Longwinter::Runtime::FoodCard::Install();
            Longwinter::Runtime::Thermometer::Initialize();
            Longwinter::Runtime::Skill::Initialize(); // Fase 17
            Longwinter::Runtime::Intro::Initialize(); // Fase 18
            Longwinter::Runtime::SettingsPage::Register();
            Longwinter::Runtime::CampWheel::Register();
            WriteVersionGlobal("data loaded");
            if (auto* ui = RE::UI::GetSingleton()) {
                ui->AddEventSink<RE::MenuOpenCloseEvent>(&g_mainMenuSink);
            }
            break;
        }
        case SKSE::MessagingInterface::kPreLoadGame:
            Longwinter::Runtime::Camp::EndBlueprint("pre_load_game");
            Longwinter::Runtime::Tick::Disarm();
            BeginLoad("pre load game");
            break;
        case SKSE::MessagingInterface::kSaveGame:
            // Fase 10G (D155): no save carries the blueprint's ghost. D207:
            // the mode itself survives the save and lays the ghost again.
            Longwinter::Runtime::Camp::SuspendBlueprint("save_game");
            Longwinter::Runtime::Visual::StopHeatIdle("save_game");
            break;
        case SKSE::MessagingInterface::kPostLoadGame:
            OnLoadMessage("post load game", false);
            break;
        case SKSE::MessagingInterface::kNewGame:
            OnLoadMessage("new game", true);
            break;
        default:
            break;
        }
    }
}

// SKSEPluginLoad is the modern CommonLibSSE-NG entry point. The version
// declaration (SKSEPlugin_Version) lives in PluginDeclaration.cpp, hand-written so
// it can set the Address Library v5 bit; the generated one is removed in CMakeLists.txt.
SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
    if (!InitLog()) {
        SKSE::stl::report_and_fail("SKSE log directory not provided.");
    }

    // a_log = false: with the default (true), CommonLibSSE-NG builds its own
    // logger on top of the one InitLog() just configured - it truncates the
    // file, replaces the pattern, and drops trace to info in release builds.
    // Same rationale as the sibling projects (campaign
    // 2026-09-04-skse-init-preserva-o-logger-do-plugin).
    SKSE::Init(a_skse, false);
    Longwinter::Runtime::CampPersistence::Install();

    spdlog::info("{} v{} loaded successfully.", Longwinter::Version::kProjectName, Longwinter::Version::kString);

    auto* messaging = SKSE::GetMessagingInterface();
    if (!messaging || !messaging->RegisterListener(OnMessage)) {
        spdlog::error("Could not register the SKSE message listener - the thermal tick stays disarmed.");
        return true;
    }
    Longwinter::Runtime::Tick::Install();
    Longwinter::Runtime::Tick::SetFrameWatcher(WatchFrame);
    // The public contract v1 (D140 P6): the four getters of Longwinter.psc.
    Longwinter::Runtime::Contract::Register();
    Longwinter::Runtime::Settings::Register();
    // The HUD bar installs from the tick, once the .ini says bBarra (D144).

    return true;
}
