#include "Runtime/Config.h"

#include "Mapper/Clothing.h"
#include "Mapper/Food.h"

#include <fstream>
#include <sstream>
#include <system_error>

namespace Longwinter::Runtime
{
    Config& Config::Get()
    {
        static Config instance;
        return instance;
    }

    bool Config::ReloadIfChanged()
    {
        std::error_code ec;
        const bool exists = std::filesystem::exists(_path, ec);
        if (!exists || ec) {
            if (!_logged_missing) {
                spdlog::info("Config: {} not found - running on built-in defaults.", _path.string());
                _logged_missing = true;
            }
            return false;
        }

        const bool forced = _force.exchange(false);
        const auto stamp = std::filesystem::last_write_time(_path, ec);
        if (ec || (_seen_file && stamp == _stamp && !forced)) {
            return false;
        }

        std::ifstream file(_path, std::ios::binary);
        if (!file) {
            spdlog::warn("Config: could not open {}.", _path.string());
            return false;
        }
        std::stringstream buffer;
        buffer << file.rdbuf();

        // Recomeca dos padroes: chave que deixou de existir no arquivo volta
        // ao padrao, em vez de ficar com o valor da leitura anterior.
        _mapper = {};
        _thermal = {};
        _consequences = {};
        _debug = {};
        _visual = {};
        Mapper::ClearMaterialOverrides();

        const auto ini = Mapper::Ini::Parse(buffer.str());
        const auto result = Mapper::ApplyIni(ini, _mapper, _thermal, _consequences, _debug, _visual);

        if (!Mapper::kWarmMealsInRelease) {
            _mapper.comida_ligado = false;
            constexpr std::string_view legacy = " Put a cooking pot over it to cook hot food and drink, which keep you warm for a while.";
            auto& campfire = _visual.inicio.texto[static_cast<std::size_t>(Apply::IntroEvent::Campfire)];
            if (const auto offset = campfire.find(legacy); offset != std::string::npos) {
                campfire.erase(offset, legacy.size());
            }
        }

        _stamp = stamp;
        _seen_file = true;
        _logged_missing = false;

        spdlog::info("Config: loaded {} - {} value(s) applied, {} rejected, {} malformed line(s). dump_tick={} scan_nearby={} log_cost={} every={} nivel={}",
            _path.string(), result.applied, result.rejected, ini.MalformedLines(),
            _debug.dump_tick, _debug.scan_nearby, _debug.log_cost, _debug.cost_every_ticks, _mapper.nivel);
        // A marca do harness (D021): so quando muda, para cada linha MARCA
        // ser uma troca de passo e nao um eco de releitura.
        if (_debug.marca != _last_marca) {
            spdlog::info("MARCA {}", _debug.marca.empty() ? "-" : _debug.marca);
            _last_marca = _debug.marca;
        }
        if (result.rejected > 0 || ini.MalformedLines() > 0) {
            spdlog::warn("Config: {} rejected value(s) and {} malformed line(s) fell back to defaults.",
                result.rejected, ini.MalformedLines());
        }
        return true;
    }
}
