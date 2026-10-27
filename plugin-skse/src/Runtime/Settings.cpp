#include "Runtime/Settings.h"

#include "Mapper/Ini.h"
#include "Mapper/IniWriter.h"
#include "Runtime/Config.h"

#include <cmath>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <system_error>

namespace Longwinter::Runtime::Settings
{
    namespace
    {
        constexpr const char* kScript = "LW_Settings";

        struct Snapshot
        {
            std::mutex lock; // Papyrus calls come from VM threads
            std::string text;
            Mapper::Ini parsed;
            bool loaded = false;
            bool exists = false;
        };

        Snapshot& S()
        {
            static Snapshot snapshot;
            return snapshot;
        }

        // Caller holds the lock.
        void LoadLocked(Snapshot& s)
        {
            const auto& path = Config::Get().Path();
            std::error_code ec;
            s.exists = std::filesystem::exists(path, ec) && !ec;
            s.text.clear();
            if (s.exists) {
                std::ifstream file(path, std::ios::binary);
                std::stringstream buffer;
                buffer << file.rdbuf();
                s.text = buffer.str();
            }
            s.parsed = Mapper::Ini::Parse(s.text);
            s.loaded = true;
        }

        std::optional<std::string> Lookup(std::string_view section, std::string_view key)
        {
            auto& s = S();
            std::scoped_lock guard(s.lock);
            if (!s.loaded) {
                LoadLocked(s);
            }
            return s.parsed.Get(section, key);
        }

        // Written in place (truncate + write), not through a temp file and a
        // rename: under MO2's virtual file system a renamed file lands in the
        // overwrite folder and would shadow the mod's own ini (D148).
        bool Write(std::string_view section, std::string_view key, const std::string& value)
        {
            auto& s = S();
            std::scoped_lock guard(s.lock);
            LoadLocked(s); // never overwrite an edit made outside the game
            std::string text = s.text;
            const auto kind = Mapper::SetIniValue(text, section, key, value);
            if (kind == Mapper::IniWrite::Rejected) {
                spdlog::warn("Settings: [{}] {} = \"{}\" refused (not a value the ini can hold).", section, key, value);
                return false;
            }
            {
                std::ofstream file(Config::Get().Path(), std::ios::binary | std::ios::trunc);
                if (!file) {
                    spdlog::warn("Settings: could not open {} to write [{}] {}.", Config::Get().Path().string(), section, key);
                    return false;
                }
                file.write(text.data(), static_cast<std::streamsize>(text.size()));
                if (!file) {
                    spdlog::warn("Settings: writing {} failed at [{}] {}.", Config::Get().Path().string(), section, key);
                    return false;
                }
            }
            s.text = std::move(text);
            s.parsed = Mapper::Ini::Parse(s.text);
            s.exists = true;
            Config::Get().RequestReload();
            static constexpr const char* kKinds[] = { "replaced", "uncommented", "inserted", "section added", "refused" };
            spdlog::info("Settings: [{}] {} = {} ({}).", section, key, value, kKinds[static_cast<int>(kind)]);
            return true;
        }

        bool Refresh(RE::StaticFunctionTag*)
        {
            auto& s = S();
            std::scoped_lock guard(s.lock);
            LoadLocked(s);
            Config::Get().RequestReload();
            return s.exists;
        }

        RE::BSFixedString GetString(RE::StaticFunctionTag*, RE::BSFixedString a_section, RE::BSFixedString a_key,
            RE::BSFixedString a_default)
        {
            const auto raw = Lookup(a_section.c_str(), a_key.c_str());
            return raw ? RE::BSFixedString(raw->c_str()) : a_default;
        }

        float GetFloat(RE::StaticFunctionTag*, RE::BSFixedString a_section, RE::BSFixedString a_key, float a_default)
        {
            auto& s = S();
            std::scoped_lock guard(s.lock);
            if (!s.loaded) {
                LoadLocked(s);
            }
            const auto value = s.parsed.GetFloat(a_section.c_str(), a_key.c_str());
            return value && std::isfinite(*value) ? *value : a_default;
        }

        std::int32_t GetInt(RE::StaticFunctionTag*, RE::BSFixedString a_section, RE::BSFixedString a_key,
            std::int32_t a_default)
        {
            auto& s = S();
            std::scoped_lock guard(s.lock);
            if (!s.loaded) {
                LoadLocked(s);
            }
            const auto value = s.parsed.GetFloat(a_section.c_str(), a_key.c_str());
            // Same rule as the reader: an int key holds a whole number.
            if (!value || !std::isfinite(*value) || *value != std::trunc(*value)) {
                return a_default;
            }
            return static_cast<std::int32_t>(*value);
        }

        bool GetBool(RE::StaticFunctionTag*, RE::BSFixedString a_section, RE::BSFixedString a_key, bool a_default)
        {
            auto& s = S();
            std::scoped_lock guard(s.lock);
            if (!s.loaded) {
                LoadLocked(s);
            }
            const auto value = s.parsed.GetBool(a_section.c_str(), a_key.c_str());
            return value ? *value : a_default;
        }

        bool SetString(RE::StaticFunctionTag*, RE::BSFixedString a_section, RE::BSFixedString a_key,
            RE::BSFixedString a_value)
        {
            return Write(a_section.c_str(), a_key.c_str(), a_value.c_str());
        }

        bool SetFloat(RE::StaticFunctionTag*, RE::BSFixedString a_section, RE::BSFixedString a_key, float a_value)
        {
            if (!std::isfinite(a_value)) {
                return false;
            }
            return Write(a_section.c_str(), a_key.c_str(), Mapper::FormatIniFloat(a_value));
        }

        bool SetInt(RE::StaticFunctionTag*, RE::BSFixedString a_section, RE::BSFixedString a_key, std::int32_t a_value)
        {
            return Write(a_section.c_str(), a_key.c_str(), Mapper::FormatIniInt(a_value));
        }

        bool SetBool(RE::StaticFunctionTag*, RE::BSFixedString a_section, RE::BSFixedString a_key, bool a_value)
        {
            return Write(a_section.c_str(), a_key.c_str(), Mapper::FormatIniBool(a_value));
        }

        bool RegisterFunctions(RE::BSScript::IVirtualMachine* a_vm)
        {
            if (!a_vm) {
                spdlog::error("Settings: no Papyrus VM - the settings bridge stays unbound.");
                return false;
            }
            a_vm->RegisterFunction("Refresh", kScript, Refresh);
            a_vm->RegisterFunction("GetString", kScript, GetString);
            a_vm->RegisterFunction("GetFloat", kScript, GetFloat);
            a_vm->RegisterFunction("GetInt", kScript, GetInt);
            a_vm->RegisterFunction("GetBool", kScript, GetBool);
            a_vm->RegisterFunction("SetString", kScript, SetString);
            a_vm->RegisterFunction("SetFloat", kScript, SetFloat);
            a_vm->RegisterFunction("SetInt", kScript, SetInt);
            a_vm->RegisterFunction("SetBool", kScript, SetBool);
            spdlog::info("Settings: registered 9 native functions on script {}.", kScript);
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
