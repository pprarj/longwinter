#include "Runtime/Config.h"

#include "Mapper/Clothing.h"

namespace Longwinter::Runtime
{
    Config& Config::Get()
    {
        static Config instance;
        return instance;
    }

    void Config::MigrateLegacyPreferences()
    {
        auto& files = PreferenceFiles::Get();
        const auto result = files.Migrate();
        if (result.copied) {
            spdlog::info("Config: migrated {} to {}.", files.Path(PreferenceSource::Legacy).string(),
                files.Path(PreferenceSource::Personal).string());
        } else if (result.error) {
            spdlog::warn("Config: could not migrate {} to {} ({}). Using the visible preferences.",
                files.Path(PreferenceSource::Legacy).string(), files.Path(PreferenceSource::Personal).string(),
                result.error.message());
        }
    }

    bool Config::ReloadIfChanged()
    {
        auto& files = PreferenceFiles::Get();
        const bool forced = _force.exchange(false);
        if (!forced && !_unreadable && _stamp == files.Inspect()) {
            return false;
        }

        const auto read = files.Read();
        if (!read.bytes) {
            if (_unreadable != read.stamp) {
                spdlog::warn("Config: could not read {}. Retaining the last loaded settings.",
                    files.Path(read.stamp.source).string());
                _unreadable = read.stamp;
            }
            return false;
        }

        // Recomeca dos padroes: chave que deixou de existir no arquivo volta
        // ao padrao, em vez de ficar com o valor da leitura anterior.
        _mapper = {};
        _thermal = {};
        _consequences = {};
        _debug = {};
        _visual = {};
        _clothing.clear();
        Mapper::ClearMaterialOverrides();

        _stamp = read.stamp;
        _unreadable.reset();
        if (read.stamp.source == PreferenceSource::Defaults) {
            spdlog::info("Config: no personal or legacy preferences found - running on built-in defaults.");
        } else {
            const auto ini = Mapper::Ini::Parse(*read.bytes);
            _clothing = Mapper::ReadClothingOverrides(ini);
            const auto result = Mapper::ApplyIni(ini, _mapper, _thermal, _consequences, _debug, _visual);
            spdlog::info("Config: loaded {} - {} value(s) applied, {} rejected, {} malformed line(s). dump_tick={} scan_nearby={} log_cost={} every={} nivel={}",
                files.Path(read.stamp.source).string(), result.applied, result.rejected, ini.MalformedLines(),
                _debug.dump_tick, _debug.scan_nearby, _debug.log_cost, _debug.cost_every_ticks, _mapper.nivel);
            if (result.rejected > 0 || ini.MalformedLines() > 0) {
                spdlog::warn("Config: {} rejected value(s) and {} malformed line(s) fell back to defaults.",
                    result.rejected, ini.MalformedLines());
            }
        }
        // A marca do harness (D021): so quando muda, para cada linha MARCA
        // ser uma troca de passo e nao um eco de releitura.
        if (_debug.marca != _last_marca) {
            spdlog::info("MARCA {}", _debug.marca.empty() ? "-" : _debug.marca);
            _last_marca = _debug.marca;
        }
        return true;
    }
}
