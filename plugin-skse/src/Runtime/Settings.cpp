#include "Runtime/Settings.h"

#include "Runtime/Contract.h"
#include "Runtime/Thermometer.h"
#include "Runtime/Shortcut.h"
#include "Runtime/SettingsPage.h"

#include "Mapper/Ini.h"
#include "Mapper/IniWriter.h"
#include "Mapper/SettingsCatalog.h"
#include "Runtime/Config.h"
#include "Runtime/Hud.h"
#include "Runtime/Intro.h"

#include <cmath>
#include <mutex>
#include <string>
#include <vector>

namespace Longwinter::Runtime::Settings
{
    namespace
    {
        constexpr const char* kScript = "LW_Settings";

        struct Snapshot
        {
            std::mutex lock; // Papyrus calls come from VM threads, the SMF page from the render thread
            PreferenceRead file;
            Mapper::Ini parsed;
            bool loaded = false;
        };

        Snapshot& S()
        {
            static Snapshot snapshot;
            return snapshot;
        }

        // Caller holds the lock.
        bool LoadLocked(Snapshot& s)
        {
            s.file = PreferenceFiles::Get().Read();
            s.loaded = true;
            if (!s.file.bytes) {
                return false;
            }
            s.parsed = Mapper::Ini::Parse(*s.file.bytes);
            return true;
        }

        // Caller holds the lock.
        void EnsureLoadedLocked(Snapshot& s)
        {
            if (!s.loaded) {
                LoadLocked(s);
            }
        }

        // Publish a successful edit under the same lock as the readers.
        void ApplyStoredLocked(Snapshot& s, const std::string& text)
        {
            s.parsed = Mapper::Ini::Parse(text);
            LoadLocked(s);
            Config::Get().RequestReload();
            // The HUD also needs the update while a menu holds the thermal tick.
            Apply::ThermometerParams placement;
            Mapper::ApplyWidgetPlacement(s.parsed, placement);
            Hud::SetPlacement(placement);
        }
    }

    std::optional<std::string> Text(std::string_view a_section, std::string_view a_key)
    {
        auto& s = S();
        std::scoped_lock guard(s.lock);
        EnsureLoadedLocked(s);
        return s.parsed.Get(a_section, a_key);
    }

    float FloatOr(std::string_view a_section, std::string_view a_key, float a_default)
    {
        auto& s = S();
        std::scoped_lock guard(s.lock);
        EnsureLoadedLocked(s);
        const auto value = s.parsed.GetFloat(a_section, a_key);
        return value && std::isfinite(*value) ? *value : a_default;
    }

    std::int32_t IntOr(std::string_view a_section, std::string_view a_key, std::int32_t a_default)
    {
        auto& s = S();
        std::scoped_lock guard(s.lock);
        EnsureLoadedLocked(s);
        const auto value = s.parsed.GetFloat(a_section, a_key);
        // Same rule as the reader: an int key holds a whole number.
        if (!value || !std::isfinite(*value) || *value != std::trunc(*value)) {
            return a_default;
        }
        return static_cast<std::int32_t>(*value);
    }

    bool BoolOr(std::string_view a_section, std::string_view a_key, bool a_default)
    {
        auto& s = S();
        std::scoped_lock guard(s.lock);
        EnsureLoadedLocked(s);
        const auto value = s.parsed.GetBool(a_section, a_key);
        return value ? *value : a_default;
    }

    bool Write(std::string_view section, std::string_view key, const std::string& value)
    {
        auto& s = S();
        std::scoped_lock guard(s.lock);
        auto& files = PreferenceFiles::Get();
        if (!LoadLocked(s)) {
            spdlog::warn("Settings: could not read {}; refusing to write [{}] {}.",
                files.Path(s.file.stamp.source).string(), section, key);
            return false;
        }
        std::string text = *s.file.bytes;
        const auto kind = Mapper::SetIniValue(text, section, key, value);
        if (kind == Mapper::IniWrite::Rejected) {
            spdlog::warn("Settings: [{}] {} = \"{}\" refused (not a value the ini can hold).", section, key, value);
            return false;
        }
        if (const auto error = files.Store(s.file, text)) {
            spdlog::warn("Settings: writing {} failed at [{}] {} ({}).",
                files.Path(PreferenceSource::Personal).string(), section, key, error.message());
            return false;
        }
        ApplyStoredLocked(s, text);
        static constexpr const char* kKinds[] = { "replaced", "uncommented", "inserted", "section added", "refused" };
        spdlog::info("Settings: [{}] {} = {} ({}).", section, key, value, kKinds[static_cast<int>(kind)]);
        return true;
    }

    ResetResult ResetToDefaults()
    {
        auto& s = S();
        std::scoped_lock guard(s.lock);
        if (!LoadLocked(s)) {
            spdlog::warn("Settings: reset refused because the preferences could not be read.");
            return ResetResult::Failed;
        }
        const auto text = Mapper::WithSettingDefaults(*s.file.bytes);
        if (!text) {
            spdlog::warn("Settings: reset refused because a default could not be written to the INI.");
            return ResetResult::Failed;
        }
        if (*text == *s.file.bytes) {
            return ResetResult::AlreadyDefault;
        }
        if (const auto error = PreferenceFiles::Get().Store(s.file, *text)) {
            if (error == std::errc::resource_unavailable_try_again) {
                LoadLocked(s);
            }
            spdlog::warn("Settings: reset to defaults failed ({}).", error.message());
            return ResetResult::Failed;
        }
        ApplyStoredLocked(s, *text);
        spdlog::info("Settings: restored catalog defaults.");
        return ResetResult::Applied;
    }

    bool Reload()
    {
        auto& s = S();
        std::scoped_lock guard(s.lock);
        const bool loaded = LoadLocked(s);
        Config::Get().RequestReload();
        return loaded && s.file.stamp.source != PreferenceSource::Defaults;
    }

    bool ReloadIfFileChanged()
    {
        auto& s = S();
        std::scoped_lock guard(s.lock);
        if (s.loaded && s.file.bytes && s.file.stamp == PreferenceFiles::Get().Inspect()) {
            return false;
        }
        return LoadLocked(s);
    }

    namespace
    {
        bool Refresh(RE::StaticFunctionTag*)
        {
            return Reload();
        }

        RE::BSFixedString GetString(RE::StaticFunctionTag*, RE::BSFixedString a_section, RE::BSFixedString a_key,
            RE::BSFixedString a_default)
        {
            const auto raw = Text(a_section.c_str(), a_key.c_str());
            return raw ? RE::BSFixedString(raw->c_str()) : a_default;
        }

        float GetFloat(RE::StaticFunctionTag*, RE::BSFixedString a_section, RE::BSFixedString a_key, float a_default)
        {
            return FloatOr(a_section.c_str(), a_key.c_str(), a_default);
        }

        std::int32_t GetInt(RE::StaticFunctionTag*, RE::BSFixedString a_section, RE::BSFixedString a_key,
            std::int32_t a_default)
        {
            const int value = IntOr(a_section.c_str(), a_key.c_str(), a_default);
            const auto* entry = Mapper::FindSetting(a_section.c_str(), a_key.c_str());
            return entry && entry->kind == Mapper::SettingKind::Key ? value & Mapper::kShortcutKeyMask : value;
        }

        bool GetBool(RE::StaticFunctionTag*, RE::BSFixedString a_section, RE::BSFixedString a_key, bool a_default)
        {
            return BoolOr(a_section.c_str(), a_key.c_str(), a_default);
        }

        // D168: a section and key from Papyrus may arrive in another case; a
        // catalog key is written under the catalog's spelling, so a key the
        // file does not hold yet is inserted as the template writes it.
        bool WriteFromPapyrus(const RE::BSFixedString& a_section, const RE::BSFixedString& a_key, const std::string& a_value)
        {
            const char* section = a_section.c_str() ? a_section.c_str() : "";
            const char* key = a_key.c_str() ? a_key.c_str() : "";
            if (const auto* entry = Mapper::FindSetting(section, key)) {
                return Write(entry->section, entry->key, a_value);
            }
            return Write(section, key, a_value);
        }

        bool SetString(RE::StaticFunctionTag*, RE::BSFixedString a_section, RE::BSFixedString a_key,
            RE::BSFixedString a_value)
        {
            return WriteFromPapyrus(a_section, a_key, a_value.c_str() ? a_value.c_str() : "");
        }

        bool SetFloat(RE::StaticFunctionTag*, RE::BSFixedString a_section, RE::BSFixedString a_key, float a_value)
        {
            if (!std::isfinite(a_value)) {
                return false;
            }
            return WriteFromPapyrus(a_section, a_key, Mapper::FormatIniFloat(a_value));
        }

        bool SetInt(RE::StaticFunctionTag*, RE::BSFixedString a_section, RE::BSFixedString a_key, std::int32_t a_value)
        {
            const auto* entry = Mapper::FindSetting(a_section.c_str(), a_key.c_str());
            if (entry && entry->kind == Mapper::SettingKind::Key && a_value > 0 && a_value <= Mapper::kShortcutKeyMask) {
                a_value |= Shortcut::Modifiers();
            }
            return WriteFromPapyrus(a_section, a_key, Mapper::FormatIniInt(a_value));
        }

        bool SetBool(RE::StaticFunctionTag*, RE::BSFixedString a_section, RE::BSFixedString a_key, bool a_value)
        {
            return WriteFromPapyrus(a_section, a_key, Mapper::FormatIniBool(a_value));
        }

        // Catalog queries retained for callers of the legacy Papyrus bridge.

        const Mapper::SettingEntry* Entry(std::int32_t a_index)
        {
            const auto catalog = Mapper::SettingsCatalog();
            return a_index >= 0 && static_cast<std::size_t>(a_index) < catalog.size() ? &catalog[a_index] : nullptr;
        }

        RE::BSFixedString Fixed(std::string_view a_text)
        {
            return RE::BSFixedString(std::string(a_text).c_str());
        }

        std::vector<RE::BSFixedString> Pages(RE::StaticFunctionTag*)
        {
            std::vector<RE::BSFixedString> out;
            for (const auto& page : Mapper::SettingsPages()) {
                out.push_back(Fixed(page));
            }
            return out;
        }

        std::vector<std::int32_t> PageEntries(RE::StaticFunctionTag*, RE::BSFixedString a_page)
        {
            // D168: the page name comes back from Papyrus in whatever case
            // the VM met first - matched without case.
            return Mapper::PageEntryIndices(a_page.c_str());
        }

        RE::BSFixedString EntrySection(RE::StaticFunctionTag*, std::int32_t a_index)
        {
            const auto* e = Entry(a_index);
            return e ? Fixed(e->section) : RE::BSFixedString();
        }

        RE::BSFixedString EntryKey(RE::StaticFunctionTag*, std::int32_t a_index)
        {
            const auto* e = Entry(a_index);
            return e ? Fixed(e->key) : RE::BSFixedString();
        }

        RE::BSFixedString EntryLabel(RE::StaticFunctionTag*, std::int32_t a_index)
        {
            const auto* e = Entry(a_index);
            if (e && e->kind == Mapper::SettingKind::Key) {
                const int value = IntOr(e->section, e->key, 0);
                return Fixed(std::string(e->label) + " (" + Mapper::ShortcutName(value) + ")");
            }
            return e ? Fixed(e->label) : RE::BSFixedString();
        }

        RE::BSFixedString EntryDefault(RE::StaticFunctionTag*, std::int32_t a_index)
        {
            const auto* e = Entry(a_index);
            return e ? Fixed(e->def) : RE::BSFixedString();
        }

        std::int32_t EntryKind(RE::StaticFunctionTag*, std::int32_t a_index)
        {
            const auto* e = Entry(a_index);
            return e ? static_cast<std::int32_t>(e->kind) : -1;
        }

        float EntryMin(RE::StaticFunctionTag*, std::int32_t a_index)
        {
            const auto* e = Entry(a_index);
            return e ? e->min : 0.0f;
        }

        float EntryMax(RE::StaticFunctionTag*, std::int32_t a_index)
        {
            const auto* e = Entry(a_index);
            return e ? e->max : 0.0f;
        }

        float EntryStep(RE::StaticFunctionTag*, std::int32_t a_index)
        {
            const auto* e = Entry(a_index);
            return e ? e->step : 0.0f;
        }

        // D171: the help line of a player entry; empty for an advanced one.
        RE::BSFixedString EntryHelp(RE::StaticFunctionTag*, std::int32_t a_index)
        {
            const auto* e = Entry(a_index);
            return e ? Fixed(e->help) : RE::BSFixedString();
        }

        bool EntryAdvanced(RE::StaticFunctionTag*, std::int32_t a_index)
        {
            const auto* e = Entry(a_index);
            return !e || e->tier == Mapper::SettingTier::Advanced;
        }

        // D171: the names of a Choice entry, index = the value it writes.
        std::vector<RE::BSFixedString> EntryChoices(RE::StaticFunctionTag*, std::int32_t a_index)
        {
            std::vector<RE::BSFixedString> out;
            if (const auto* e = Entry(a_index)) {
                for (const auto name : Mapper::SettingChoices(*e)) {
                    out.push_back(Fixed(name));
                }
            }
            return out;
        }

        // SkyUI's slider format: "{2}" shows two decimals.
        RE::BSFixedString EntryFormat(RE::StaticFunctionTag*, std::int32_t a_index)
        {
            const auto* e = Entry(a_index);
            return Fixed("{" + std::to_string(e ? e->decimals : 0) + "}");
        }

        // Preserve the legacy native registration query for existing saves.
        bool MenuFrameworkActive(RE::StaticFunctionTag*)
        {
            return SettingsPage::Active();
        }

        RE::BSFixedString GetShelterStatus(RE::StaticFunctionTag*)
        {
            const auto snapshot = Thermometer::Snapshot();
            return Fixed(Apply::ShelterStatus(snapshot.input.shelter, Contract::Read(0x14).sheltered));
        }

        // Fase 18 (D323): another copy of the guide book. The item goes in on
        // the main thread (Intro::GiveGuide queues it).
        void GiveGuide(RE::StaticFunctionTag*)
        {
            Intro::GiveGuide("papyrus");
        }

        // Conserto rodada 10 C (D343): the first run's refusal and its reset.
        bool IntroRefused(RE::StaticFunctionTag*)
        {
            return Intro::Refused();
        }

        void SetIntroRefused(RE::StaticFunctionTag*, bool a_refused)
        {
            Intro::SetRefused(a_refused, "papyrus");
        }

        void ResetIntroSeen(RE::StaticFunctionTag*)
        {
            Intro::ResetSeen("papyrus");
        }

        bool RegisterFunctions(RE::BSScript::IVirtualMachine* a_vm)
        {
            if (!a_vm) {
                spdlog::error("Settings: no Papyrus VM - the settings bridge stays unbound.");
                return false;
            }
            // Callable from the VM's own threads: every function holds the
            // snapshot mutex, and the menu reads dozens of values per page -
            // queued to the main thread that would cost a frame per call.
            const auto reg = [&](std::string_view a_name, auto a_fn) {
                a_vm->RegisterFunction(a_name, kScript, a_fn, true);
            };
            reg("Refresh", Refresh);
            reg("GetString", GetString);
            reg("GetFloat", GetFloat);
            reg("GetInt", GetInt);
            reg("GetBool", GetBool);
            reg("SetString", SetString);
            reg("SetFloat", SetFloat);
            reg("SetInt", SetInt);
            reg("SetBool", SetBool);
            reg("Pages", Pages);
            reg("PageEntries", PageEntries);
            reg("EntrySection", EntrySection);
            reg("EntryKey", EntryKey);
            reg("EntryLabel", EntryLabel);
            reg("EntryDefault", EntryDefault);
            reg("EntryKind", EntryKind);
            reg("EntryMin", EntryMin);
            reg("EntryMax", EntryMax);
            reg("EntryStep", EntryStep);
            reg("EntryFormat", EntryFormat);
            reg("EntryHelp", EntryHelp);
            reg("EntryAdvanced", EntryAdvanced);
            reg("EntryChoices", EntryChoices);
            reg("MenuFrameworkActive", MenuFrameworkActive);
            reg("GetShelterStatus", GetShelterStatus);
            reg("GiveGuide", GiveGuide); // Fase 18 (D323)
            reg("IntroRefused", IntroRefused);     // D343
            reg("SetIntroRefused", SetIntroRefused);
            reg("ResetIntroSeen", ResetIntroSeen);
            spdlog::info("Settings: registered 29 native functions on script {}.", kScript);
            return true;
        }
    }

    bool Register()
    {
        const auto* papyrus = SKSE::GetPapyrusInterface();
        if (!papyrus) {
            spdlog::error("Settings: no SKSE Papyrus interface - the settings bridge stays unbound.");
            return false;
        }
        return papyrus->Register(RegisterFunctions);
    }
}
