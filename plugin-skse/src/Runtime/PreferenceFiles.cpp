#include "Runtime/PreferenceFiles.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <fstream>

namespace Longwinter::Runtime
{
    namespace
    {
        std::error_code LastFileError()
        {
            return { static_cast<int>(GetLastError()), std::system_category() };
        }

        std::optional<PreferenceStamp> FileStamp(const std::filesystem::path& path, PreferenceSource source)
        {
            std::error_code error;
            const auto status = std::filesystem::status(path, error);
            if (status.type() == std::filesystem::file_type::not_found ||
                (!error && !std::filesystem::is_regular_file(status))) {
                return std::nullopt;
            }
            PreferenceStamp stamp{ .source = source };
            if (!error) {
                const auto time = std::filesystem::last_write_time(path, error);
                if (!error) {
                    stamp.time = time;
                }
                const auto size = std::filesystem::file_size(path, error);
                if (!error) {
                    stamp.size = size;
                }
            }
            return stamp;
        }

        std::optional<std::string> ReadBytes(const std::filesystem::path& path)
        {
            std::ifstream file(path, std::ios::binary);
            if (!file) {
                return std::nullopt;
            }
            std::string bytes;
            std::array<char, 4096> block;
            while (file.read(block.data(), block.size())) {
                bytes.append(block.data(), block.size());
            }
            if (!file.eof() || file.bad()) {
                return std::nullopt;
            }
            bytes.append(block.data(), static_cast<std::size_t>(file.gcount()));
            return bytes;
        }

        std::error_code WriteContents(HANDLE file, std::string_view bytes)
        {
            while (!bytes.empty()) {
                const auto count = static_cast<DWORD>(std::min<std::size_t>(bytes.size(), 65536));
                DWORD written = 0;
                if (!WriteFile(file, bytes.data(), count, &written, nullptr)) {
                    return LastFileError();
                }
                if (written == 0) {
                    return std::make_error_code(std::errc::io_error);
                }
                bytes.remove_prefix(written);
            }
            if (!SetEndOfFile(file) || !FlushFileBuffers(file)) {
                return LastFileError();
            }
            return {};
        }

        bool MatchesContents(HANDLE file, std::string_view bytes)
        {
            std::array<char, 4096> buffer;
            for (;;) {
                DWORD read = 0;
                if (!ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()), &read, nullptr)) {
                    return false;
                }
                if (!read) {
                    return bytes.empty();
                }
                if (!bytes.starts_with(std::string_view(buffer.data(), read))) {
                    return false;
                }
                bytes.remove_prefix(read);
            }
        }

        std::error_code PublishNew(const std::filesystem::path& target, std::string_view bytes)
        {
            static std::atomic<unsigned> next{ 0 };
            auto temporary = target;
            temporary += L".tmp." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(next++);
            HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE) {
                return LastFileError();
            }
            auto error = WriteContents(file, bytes);
            if (!CloseHandle(file) && !error) {
                error = LastFileError();
            }
            // A complete file becomes visible in one move. Windows refuses
            // this move if a personal file appeared after our initial read.
            if (!error && !MoveFileExW(temporary.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH)) {
                error = LastFileError();
            }
            if (error) {
                DeleteFileW(temporary.c_str());
            }
            return error;
        }
    }

    PreferenceFiles::PreferenceFiles(const std::filesystem::path& plugin_directory) :
        _legacy(plugin_directory / "Longwinter.ini"),
        _personal(plugin_directory / "Longwinter.user.ini")
    {}

    PreferenceFiles& PreferenceFiles::Get()
    {
        static PreferenceFiles files("Data/SKSE/Plugins");
        return files;
    }

    const std::filesystem::path& PreferenceFiles::Path(PreferenceSource source) const
    {
        return source == PreferenceSource::Legacy ? _legacy : _personal;
    }

    PreferenceStamp PreferenceFiles::InspectLocked() const
    {
        if (const auto personal = FileStamp(_personal, PreferenceSource::Personal)) {
            return *personal;
        }
        return FileStamp(_legacy, PreferenceSource::Legacy).value_or(PreferenceStamp{});
    }

    PreferenceStamp PreferenceFiles::Inspect() const
    {
        const std::scoped_lock guard(_lock);
        return InspectLocked();
    }

    PreferenceRead PreferenceFiles::Read() const
    {
        const std::scoped_lock guard(_lock);
        const auto stamp = InspectLocked();
        if (stamp.source == PreferenceSource::Defaults) {
            return { stamp, std::string{} };
        }
        auto bytes = ReadBytes(Path(stamp.source));
        if (stamp != InspectLocked()) {
            bytes.reset(); // an external edit or a new precedence during the read
        }
        return { stamp, std::move(bytes) };
    }

    PreferenceMigration PreferenceFiles::Migrate()
    {
        const std::scoped_lock guard(_lock);
        const auto stamp = InspectLocked();
        if (stamp.source != PreferenceSource::Legacy) {
            return {};
        }
        const auto bytes = ReadBytes(_legacy);
        if (!bytes) {
            return { false, std::make_error_code(std::errc::io_error) };
        }
        if (stamp != InspectLocked()) {
            return { false, std::make_error_code(std::errc::resource_unavailable_try_again) };
        }
        const auto error = PublishNew(_personal, *bytes);
        return { !error, error };
    }

    std::error_code PreferenceFiles::Store(const PreferenceRead& base, std::string_view text)
    {
        const std::scoped_lock guard(_lock);
        if (!base.bytes || base.stamp != InspectLocked()) {
            return std::make_error_code(std::errc::resource_unavailable_try_again);
        }
        if (base.stamp.source != PreferenceSource::Personal) {
            if (base.stamp.source == PreferenceSource::Legacy && ReadBytes(_legacy) != base.bytes) {
                return std::make_error_code(std::errc::resource_unavailable_try_again);
            }
            return PublishNew(_personal, text);
        }
        // Preserve the existing path's owner under MO2. A rename here would
        // send an edit to Overwrite even if a dedicated mod owns this file.
        // Hold exclusive access through the write and any rollback.
        HANDLE file = CreateFileW(_personal.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            return LastFileError();
        }
        std::error_code error;
        if (!MatchesContents(file, *base.bytes)) {
            error = std::make_error_code(std::errc::resource_unavailable_try_again);
        } else if (!SetFilePointerEx(file, LARGE_INTEGER{}, nullptr, FILE_BEGIN)) {
            error = LastFileError();
        } else {
            error = WriteContents(file, text);
            // An I/O failure can leave a partial in-place edit. Restore the
            // previous bytes when the destination is still writable.
            if (error && SetFilePointerEx(file, LARGE_INTEGER{}, nullptr, FILE_BEGIN)) {
                WriteContents(file, *base.bytes);
            }
        }
        if (!CloseHandle(file) && !error) {
            error = LastFileError();
        }
        return error;
    }
}
