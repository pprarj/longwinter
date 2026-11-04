// plugin.cpp
// Longwinter
//
// The player's thermal tick runs from a PlayerCharacter::Update hook
// (Runtime/Tick), reads the game through Runtime/Reader, maps through the
// pure Mapper, runs the Engine, and applies what the pure Apply layer decides
// through Runtime/Consequences.

#include "Runtime/Camp.h"
#include "Runtime/Config.h"
#include "Runtime/Consequences.h"
#include "Runtime/Contract.h"
#include "Runtime/Magic.h"
#include "Runtime/Reader.h"
#include "Runtime/Rescue.h"
#include "Runtime/Rest.h"
#include "Runtime/Settings.h"
#include "Runtime/SettingsPage.h"
#include "Runtime/Thermometer.h"
#include "Runtime/Tick.h"
#include "Mapper/CampPluginIds.inc"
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

    void OnMessage(SKSE::MessagingInterface::Message* a_message)
    {
        switch (a_message->type) {
        case SKSE::MessagingInterface::kDataLoaded:
            Longwinter::Runtime::Config::Get().ReloadIfChanged();
            Longwinter::Runtime::Reader::Get().ResolveHeatSeed();
            Longwinter::Runtime::Reader::Get().ResolvePerks();
            Longwinter::Runtime::Camp::Initialize();
            Longwinter::Runtime::Rest::Initialize();
            Longwinter::Runtime::Consequences::Initialize();
            Longwinter::Runtime::Rescue::Initialize();
            Longwinter::Runtime::Magic::Initialize();
            Longwinter::Runtime::Thermometer::Initialize();
            Longwinter::Runtime::SettingsPage::Register();
            WriteVersionGlobal("data loaded");
            break;
        case SKSE::MessagingInterface::kPreLoadGame:
            Longwinter::Runtime::Camp::EndBlueprint("pre_load_game");
            Longwinter::Runtime::Tick::Disarm();
            break;
        case SKSE::MessagingInterface::kSaveGame:
            // Fase 10G (D155): no save carries the blueprint's ghost.
            Longwinter::Runtime::Camp::EndBlueprint("save_game");
            break;
        case SKSE::MessagingInterface::kPostLoadGame:
            Longwinter::Runtime::Tick::Reset("post load game", false);
            Longwinter::Runtime::Camp::OnGameLoaded("post load game");
            WriteVersionGlobal("post load game");
            break;
        case SKSE::MessagingInterface::kNewGame:
            Longwinter::Runtime::Tick::Reset("new game", true);
            Longwinter::Runtime::Camp::OnGameLoaded("new game");
            WriteVersionGlobal("new game");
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

    spdlog::info("{} v{} loaded successfully.", Longwinter::Version::kProjectName, Longwinter::Version::kString);

    auto* messaging = SKSE::GetMessagingInterface();
    if (!messaging || !messaging->RegisterListener(OnMessage)) {
        spdlog::error("Could not register the SKSE message listener - the thermal tick stays disarmed.");
        return true;
    }
    Longwinter::Runtime::Tick::Install();
    // The public contract v1 (D140 P6): the four getters of Longwinter.psc.
    Longwinter::Runtime::Contract::Register();
    Longwinter::Runtime::Settings::Register();
    // The HUD bar installs from the tick, once the .ini says bBarra (D144).

    return true;
}
