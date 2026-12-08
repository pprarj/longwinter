#pragma once

#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace Longwinter::Runtime
{
    enum class PreferenceSource
    {
        Defaults,
        Legacy,
        Personal
    };

    struct PreferenceStamp
    {
        PreferenceSource source = PreferenceSource::Defaults;
        std::filesystem::file_time_type time{};
        std::uintmax_t size = 0;
        bool operator==(const PreferenceStamp&) const = default;
    };

    struct PreferenceRead
    {
        PreferenceStamp stamp;
        std::optional<std::string> bytes; // absent on read failure; defaults have an empty string
    };

    struct PreferenceMigration
    {
        bool copied = false;
        std::error_code error;
    };

    class PreferenceFiles
    {
    public:
        explicit PreferenceFiles(const std::filesystem::path& plugin_directory);
        static PreferenceFiles& Get();

        const std::filesystem::path& Path(PreferenceSource source) const;
        PreferenceStamp Inspect() const;
        PreferenceRead Read() const;
        PreferenceMigration Migrate();
        std::error_code Store(const PreferenceRead& base, std::string_view text);

    private:
        PreferenceStamp InspectLocked() const;

        std::filesystem::path _legacy;
        std::filesystem::path _personal;
        mutable std::mutex _lock;
    };
}
