#pragma once

// Config.h
// Longwinter - Runtime (Fase 2)
//
// Le Data/SKSE/Plugins/Longwinter.ini e aplica sobre os padroes. O arquivo e
// relido quando a data de modificacao muda - o harness liga o despejo de
// tique sem reiniciar o jogo.

#include "Apply/ConsequenceParams.h"
#include "Apply/Visual.h"
#include "Engine/Thermal/ThermalParams.h"
#include "Mapper/Ini.h"
#include "Mapper/MapperParams.h"

#include <filesystem>
#include <string>

namespace Longwinter::Runtime
{
    class Config
    {
    public:
        static Config& Get();

        // true se (re)carregou nesta chamada.
        bool ReloadIfChanged();

        const Mapper::MapperParams& Mapper() const { return _mapper; }
        const Engine::Thermal::ThermalParams& Thermal() const { return _thermal; }
        const Apply::ConsequenceParams& Consequences() const { return _consequences; }
        const Mapper::DebugFlags& Debug() const { return _debug; }
        const Apply::VisualParams& Visual() const { return _visual; }

    private:
        Config() = default;

        std::filesystem::path _path{ "Data/SKSE/Plugins/Longwinter.ini" };
        std::filesystem::file_time_type _stamp{};
        bool _seen_file = false;
        bool _logged_missing = false;
        std::string _last_marca;

        Mapper::MapperParams _mapper;
        Engine::Thermal::ThermalParams _thermal;
        Apply::ConsequenceParams _consequences;
        Mapper::DebugFlags _debug;
        Apply::VisualParams _visual;
    };
}
