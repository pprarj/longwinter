#pragma once

// Config.h
// Longwinter - Runtime (Fase 2)
//
// Applies the active personal or legacy preferences over the DLL defaults.
// The tick detects changes to the selected file without restarting the game.

#include "Apply/ConsequenceParams.h"
#include "Apply/Visual.h"
#include "Engine/Thermal/ThermalParams.h"
#include "Mapper/Ini.h"
#include "Mapper/ClothingOverrides.h"
#include "Mapper/MapperParams.h"
#include "Runtime/PreferenceFiles.h"

#include <atomic>
#include <optional>
#include <string>

namespace Longwinter::Runtime
{
    class Config
    {
    public:
        static Config& Get();
        void MigrateLegacyPreferences();

        // true se (re)carregou nesta chamada.
        bool ReloadIfChanged();

        // Any thread: the next ReloadIfChanged reads the file even if its date
        // did not move (the settings bridge just wrote it, D148).
        void RequestReload() { _force.store(true); }


        const Mapper::MapperParams& Mapper() const { return _mapper; }
        const Engine::Thermal::ThermalParams& Thermal() const { return _thermal; }
        const Apply::ConsequenceParams& Consequences() const { return _consequences; }
        const Mapper::DebugFlags& Debug() const { return _debug; }
        const Apply::VisualParams& Visual() const { return _visual; }
        const Mapper::ClothingOverrides& Clothing() const { return _clothing; }

    private:
        Config() = default;

        std::optional<PreferenceStamp> _stamp;
        std::optional<PreferenceStamp> _unreadable;
        std::atomic<bool> _force{ false };
        std::string _last_marca;

        Mapper::MapperParams _mapper;
        Engine::Thermal::ThermalParams _thermal;
        Apply::ConsequenceParams _consequences;
        Mapper::DebugFlags _debug;
        Apply::VisualParams _visual;
        Mapper::ClothingOverrides _clothing;
    };
}
