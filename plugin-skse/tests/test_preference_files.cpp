#include "TestFramework.h"

#include "Mapper/Clothing.h"
#include "Mapper/ClothingOverrides.h"
#include "Mapper/Ini.h"
#include "Mapper/IniWriter.h"
#include "Runtime/PreferenceFiles.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <barrier>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <thread>

namespace
{
    namespace fs = std::filesystem;
    namespace M = Longwinter::Mapper;
    using Longwinter::Runtime::PreferenceFiles;
    using Longwinter::Runtime::PreferenceSource;

    constexpr std::string_view kLegacy =
        "\xEF\xBB\xBF[Geral]\r\niDificuldade = 2\r\n"
        "[Thermometer]\r\nbThermometerAlways = 1\r\n"
        "[Material]\r\nCustomFur = 48, 0.55, 29\r\n"
        "[PrivateManual]\r\nNote = preserve this\r\n; comment\r\n";

    struct TempFiles
    {
        TempFiles() :
            directory(fs::temp_directory_path() / (L"Longwinter-preferences-" + std::to_wstring(GetCurrentProcessId())
                + L"-" + std::to_wstring(std::chrono::steady_clock::now().time_since_epoch().count()))),
            preferences(directory)
        {
            if (!fs::create_directory(directory)) {
                throw std::runtime_error("Could not create preference fixture");
            }
        }

        ~TempFiles()
        {
            std::error_code error;
            for (const auto& item : fs::directory_iterator(directory, error)) {
                fs::remove(item.path(), error);
            }
            fs::remove(directory, error);
        }

        fs::path directory;
        PreferenceFiles preferences;
    };

    void WriteFixture(const fs::path& path, std::string_view text)
    {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file.write(text.data(), text.size());
        file.close();
        LW_CHECK(file.good());
    }

    std::string ReadFixture(const fs::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        return { std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
    }
}

LW_TEST(Preferences_MigratesBytesAndRetainsPersonalsAcrossReplacement)
{
    TempFiles temp;
    auto& files = temp.preferences;
    const auto& legacy = files.Path(PreferenceSource::Legacy);
    const auto& personal = files.Path(PreferenceSource::Personal);
    WriteFixture(legacy, kLegacy);
    const auto migration = files.Migrate();
    LW_CHECK(migration.copied && !migration.error);
    auto read = files.Read();
    LW_CHECK(read.stamp.source == PreferenceSource::Personal && read.bytes == kLegacy);
    LW_CHECK_EQ(ReadFixture(legacy), kLegacy);

    const auto ini = M::Ini::Parse(read.bytes.value());
    M::MapperParams mapper;
    Longwinter::Engine::Thermal::ThermalParams thermal;
    Longwinter::Apply::ConsequenceParams consequences;
    M::DebugFlags debug;
    Longwinter::Apply::VisualParams visual;
    M::ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(ini.MalformedLines(), 0);
    LW_CHECK_EQ(mapper.nivel, 2);
    LW_CHECK(ini.GetBool("Thermometer", "bThermometerAlways") == true);
    LW_CHECK_NEAR(M::LookupMaterial("CustomFur").value().insulation, 48.0f, 1e-5f);
    M::ClearMaterialOverrides();

    std::string edit = read.bytes.value();
    LW_CHECK(M::SetIniValue(edit, "Geral", "iDificuldade", "0") == M::IniWrite::Replaced);
    LW_CHECK(edit.starts_with("\xEF\xBB\xBF[Geral]\r\niDificuldade = 0\r\n"));
    LW_CHECK(!files.Store(read, edit));
    const auto second_boot = files.Migrate();
    LW_CHECK(!second_boot.copied && !second_boot.error);
    fs::remove(legacy);
    PreferenceFiles after_replace(temp.directory);
    LW_CHECK(after_replace.Read().bytes == edit);
    LW_CHECK(edit.find("[PrivateManual]\r\nNote = preserve this\r\n; comment\r\n") != std::string::npos);
    std::printf("PREFERENCES migrated %zu bytes with UTF-8 BOM/CRLF; retained personal after replacement\n",
        kLegacy.size());
}

LW_TEST(Preferences_ClothingPersistsAndPreservesAnEqualStampExternalEdit)
{
    TempFiles temp;
    auto& files = temp.preferences;
    const auto& personal = files.Path(PreferenceSource::Personal);
    const auto key = M::MakeClothingKey("Mod [cloth].esp", 0x823, true).value();
    const M::ClothingOverride coat{ M::ClothingMaterial::Wool, M::ClothingCloak::Automatic, {} };
    const std::string old = "[Unknown]\r\nNeighbor = old\r\n";
    WriteFixture(personal, old);
    const auto before = files.Read();
    std::string text = before.bytes.value();
    LW_CHECK(M::EditClothingOverride(text, key, coat));
    const std::string external = "[Unknown]\r\nNeighbor = new\r\n";
    WriteFixture(personal, external);
    fs::last_write_time(personal, before.stamp.time);
    LW_CHECK(files.Inspect() == before.stamp);
    LW_CHECK(files.Store(before, text) == std::make_error_code(std::errc::resource_unavailable_try_again));
    LW_CHECK_EQ(ReadFixture(personal), external);

    const auto fresh = files.Read();
    text = fresh.bytes.value();
    LW_CHECK(M::EditClothingOverride(text, key, coat));
    LW_CHECK(!files.Store(fresh, text));
    PreferenceFiles after_restart(temp.directory);
    const auto reloaded = after_restart.Read();
    LW_CHECK(reloaded.bytes->starts_with(external));
    LW_CHECK(M::ReadClothingOverrides(M::Ini::Parse(*reloaded.bytes)).at(key) == coat);
    std::string restored = *reloaded.bytes;
    LW_CHECK(M::EditClothingOverride(restored, key, std::nullopt));
    LW_CHECK(!after_restart.Store(reloaded, restored));
    LW_CHECK(M::ReadClothingOverrides(M::Ini::Parse(ReadFixture(personal))).empty());
    LW_CHECK(ReadFixture(personal).starts_with(external));
}

LW_TEST(Preferences_CleanDefaultsAndVisibleEdits)
{
    TempFiles temp;
    auto& files = temp.preferences;
    const auto& legacy = files.Path(PreferenceSource::Legacy);
    const auto& personal = files.Path(PreferenceSource::Personal);
    WriteFixture(temp.directory / "Longwinter.example.ini", kLegacy);
    const auto boot = files.Read();
    LW_CHECK(boot.stamp.source == PreferenceSource::Defaults && boot.bytes == "");
    LW_CHECK(!files.Migrate().copied && !fs::exists(personal));
    std::string created;
    LW_CHECK(M::SetIniValue(created, "Geral", "iDificuldade", "2") == M::IniWrite::AppendedSection);
    LW_CHECK(!files.Store(boot, created));
    const auto personal_before = files.Read();
    LW_CHECK(personal_before.stamp.source == PreferenceSource::Personal && personal_before.bytes == created);
    WriteFixture(legacy, kLegacy);
    LW_CHECK(!files.Migrate().copied && files.Read().bytes == created);
    WriteFixture(personal, "[Geral]\r\niDificuldade=0\r\n; externally edited\r\n");
    LW_CHECK(files.Inspect() != personal_before.stamp);
    LW_CHECK(M::Ini::Parse(files.Read().bytes.value()).GetFloat("Geral", "iDificuldade") == 0.0f);
    fs::remove(personal);
    LW_CHECK(files.Inspect().source == PreferenceSource::Legacy && files.Read().bytes == kLegacy);
    fs::remove(legacy);
    LW_CHECK(files.Read().stamp.source == PreferenceSource::Defaults && files.Read().bytes == "");
}

LW_TEST(Preferences_FailedMigrationSupportsFallbackAndFirstMenuWrite)
{
    TempFiles temp;
    auto& files = temp.preferences;
    const auto& legacy = files.Path(PreferenceSource::Legacy);
    const auto& personal = files.Path(PreferenceSource::Personal);
    WriteFixture(legacy, kLegacy);
    fs::create_directory(personal);
    const auto blocked = files.Migrate();
    LW_CHECK(!blocked.copied && blocked.error);
    const auto read = files.Read();
    LW_CHECK(read.stamp.source == PreferenceSource::Legacy && read.bytes == kLegacy);
    LW_CHECK(static_cast<bool>(files.Store(read, "[Geral]\r\niDificuldade=0\r\n")));
    LW_CHECK_EQ(ReadFixture(legacy), kLegacy);
    const auto remaining = std::distance(fs::directory_iterator(temp.directory), fs::directory_iterator{});
    LW_CHECK_EQ(remaining, 2); // legacy and the blocker, no partial or temporary file
    fs::remove(personal);
    std::string edit = read.bytes.value();
    LW_CHECK(M::SetIniValue(edit, "Thermometer", "bThermometerAlways", "0") == M::IniWrite::Replaced);
    LW_CHECK(!files.Store(read, edit));
    LW_CHECK(files.Read().bytes == edit && ReadFixture(legacy) == kLegacy);
    std::printf("PREFERENCES blocked migration kept legacy; first successful menu write kept manual sections\n");
}

LW_TEST(Preferences_UnreadablePersonalCannotBeOverwritten)
{
    TempFiles temp;
    auto& files = temp.preferences;
    const auto& personal = files.Path(PreferenceSource::Personal);
    WriteFixture(files.Path(PreferenceSource::Legacy), kLegacy);
    constexpr std::string_view existing = "[Geral]\r\niDificuldade=0\r\n";
    WriteFixture(personal, existing);
    HANDLE locked = CreateFileW(personal.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    LW_CHECK(locked != INVALID_HANDLE_VALUE);
    if (locked != INVALID_HANDLE_VALUE) {
        const auto read = files.Read();
        LW_CHECK(read.stamp.source == PreferenceSource::Personal && !read.bytes);
        LW_CHECK(static_cast<bool>(files.Store(read, "would erase the existing settings")));
        LW_CHECK(!files.Migrate().copied);
        CloseHandle(locked);
    }
    LW_CHECK_EQ(ReadFixture(personal), existing);
}

LW_TEST(Preferences_ConcurrentPersonalCreationWinsOverMigrationAndMenu)
{
    TempFiles temp;
    auto& files = temp.preferences;
    const auto& legacy = files.Path(PreferenceSource::Legacy);
    const auto& personal = files.Path(PreferenceSource::Personal);
    WriteFixture(legacy, kLegacy);
    const auto old = files.Read();
    constexpr std::string_view other = "[Geral]\r\niDificuldade = 0\r\n";
    WriteFixture(personal, other);
    LW_CHECK(static_cast<bool>(files.Store(old, "would overwrite a newer file")));
    LW_CHECK(!files.Migrate().copied && ReadFixture(personal) == other);
    fs::remove(personal);
    PreferenceFiles other_writer(temp.directory);
    std::barrier start(2);
    std::error_code write;
    std::thread writer([&] {
        start.arrive_and_wait();
        write = other_writer.Store(old, other);
    });
    start.arrive_and_wait();
    const auto migration = files.Migrate();
    writer.join();
    LW_CHECK(migration.copied == static_cast<bool>(write));
    LW_CHECK_EQ(ReadFixture(personal), migration.copied ? kLegacy : other);
    LW_CHECK_EQ(ReadFixture(legacy), kLegacy);
    std::printf("PREFERENCES concurrent migration and menu publishing: exactly one winner\n");
}

LW_TEST(Preferences_ResetAdoptsTheOwnerAndRejectsStaleOrLockedWrites)
{
    TempFiles temp;
    auto& files = temp.preferences;
    const auto& legacy = files.Path(PreferenceSource::Legacy);
    const auto& personal = files.Path(PreferenceSource::Personal);
    WriteFixture(legacy, kLegacy);
    auto initial = files.Read();
    LW_CHECK(!files.Store(initial, M::WithSettingDefaults(*initial.bytes).value()));
    LW_CHECK_EQ(ReadFixture(legacy), kLegacy);
    LW_CHECK(files.Read().stamp.source == PreferenceSource::Personal);

    const auto key = M::MakeClothingKey("My Coat.esp", 0x823, true).value();
    const M::ClothingOverride coat{ M::ClothingMaterial::Wool, M::ClothingCloak::Automatic, {} };
    std::string edited =
        "[Geral]\r\niDificuldade=2\r\n[Leitura]\r\niTecla=39\r\n"
        "[Thermometer]\r\nfBarX=0.70\r\n[Inicio]\r\nUncataloguedIntro=1\r\n"
        "[Comida]\r\nsBebidasAlcoolicas=Skyrim.esm|034C5D ; preserve\r\n";
    LW_CHECK(M::EditClothingOverride(edited, key, coat));
    WriteFixture(personal, edited);
    initial = files.Read();
    const auto reset = M::WithSettingDefaults(*initial.bytes).value();

    HANDLE locked = CreateFileW(personal.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    LW_CHECK(locked != INVALID_HANDLE_VALUE);
    if (locked != INVALID_HANDLE_VALUE) {
        const auto error = files.Store(initial, reset);
        CloseHandle(locked);
        LW_CHECK_EQ(error.value(), static_cast<int>(ERROR_SHARING_VIOLATION));
    }
    LW_CHECK_EQ(ReadFixture(personal), edited);
    constexpr std::string_view before_intro = "UncataloguedIntro=1";
    edited.replace(edited.find(before_intro), before_intro.size(), "UncataloguedIntro=2");
    WriteFixture(personal, edited);
    fs::last_write_time(personal, initial.stamp.time);
    LW_CHECK(files.Inspect() == initial.stamp);
    LW_CHECK(files.Store(initial, reset) == std::make_error_code(std::errc::resource_unavailable_try_again));
    LW_CHECK_EQ(ReadFixture(personal), edited);

    initial = files.Read();
    LW_CHECK(!files.Store(initial, M::WithSettingDefaults(*initial.bytes).value()));
    PreferenceFiles reopened(temp.directory);
    const auto readback = reopened.Read();
    const auto ini = M::Ini::Parse(readback.bytes.value());
    LW_CHECK_EQ(ini.GetFloat("Geral", "iDificuldade").value(), 1.0f);
    LW_CHECK_EQ(ini.GetFloat("Leitura", "iTecla").value(), 0.0f);
    LW_CHECK_EQ(ini.GetFloat("Thermometer", "fBarX").value(), 0.5f);
    LW_CHECK_EQ(ini.Get("Inicio", "UncataloguedIntro").value(), "2");
    LW_CHECK(!ini.Get("Comida", "sBebidasAlcoolicas"));
    LW_CHECK(M::ReadClothingOverrides(ini).at(key) == coat);
    LW_CHECK(readback.bytes->find("; preserve\r\n") != std::string::npos);
    LW_CHECK_EQ(M::WithSettingDefaults(*readback.bytes).value(), *readback.bytes);
}
