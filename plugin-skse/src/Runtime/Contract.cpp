#include "Runtime/Contract.h"

#include <atomic>
#include <mutex>

namespace Longwinter::Runtime::Contract
{
    namespace
    {
        constexpr const char* kScript = "Longwinter";

        struct Boards
        {
            std::mutex lock;
            Mapper::ContractBoard published; // guarded by lock
            Mapper::ContractBoard pending;   // main thread only
        };

        Boards& B()
        {
            static Boards boards;
            return boards;
        }

        // D168 (instrument): a getter that asks for the player while the
        // board does not hold it answers the neutral (0.0, 5, False); that
        // is logged once per load, with the tick count, so a reading of 0 in
        // a menu tells "not measured yet" from "measured 0".
        std::atomic<bool> g_player_miss_logged{ false };

        Mapper::ContractReading ReadingFor(RE::Actor* a_target, const char* a_getter)
        {
            if (!a_target) {
                return Mapper::kContractNeutral;
            }
            const std::uint32_t id = a_target->GetFormID();
            auto& boards = B();
            std::scoped_lock guard(boards.lock);
            if (id == 0x14 && !boards.published.Holds(id) && !g_player_miss_logged.exchange(true)) {
                spdlog::info("Contract: {} asked for the player before any tick published it (board holds {}); the neutral answers.",
                    a_getter, boards.published.Size());
            }
            return boards.published.Read(id);
        }

        float GetTemperature(RE::StaticFunctionTag*, RE::Actor* a_target)
        {
            return ReadingFor(a_target, "GetTemperature").temperature;
        }

        std::int32_t GetStage(RE::StaticFunctionTag*, RE::Actor* a_target)
        {
            return ReadingFor(a_target, "GetStage").stage;
        }

        bool IsSheltered(RE::StaticFunctionTag*, RE::Actor* a_target)
        {
            return ReadingFor(a_target, "IsSheltered").sheltered;
        }

        float GetCalibrationForActorClass(RE::StaticFunctionTag*, std::int32_t a_class)
        {
            return Mapper::CalibrationForActorClass(a_class);
        }

        // Signatures per commonlib-scout, 2026-10-26: NativeFunction.h:123
        // (short form R(StaticFunctionTag*, Args...)), RegisterFunction at
        // IVirtualMachine.h:146; RE::Actor* passes is_form_pointer.
        bool RegisterFunctions(RE::BSScript::IVirtualMachine* a_vm)
        {
            if (!a_vm) {
                spdlog::error("Contract: no Papyrus VM - the v1 getters stay unbound.");
                return false;
            }
            a_vm->RegisterFunction("GetTemperature", kScript, GetTemperature);
            a_vm->RegisterFunction("GetStage", kScript, GetStage);
            a_vm->RegisterFunction("IsSheltered", kScript, IsSheltered);
            a_vm->RegisterFunction("GetCalibrationForActorClass", kScript, GetCalibrationForActorClass);
            spdlog::info("Contract: registered 4 native getters on script {}.", kScript);
            return true;
        }
    }

    bool Register()
    {
        const auto* papyrus = SKSE::GetPapyrusInterface();
        if (!papyrus) {
            spdlog::error("Contract: no SKSE Papyrus interface - the v1 getters stay unbound.");
            return false;
        }
        return papyrus->Register(RegisterFunctions);
    }

    Mapper::ContractReading Read(std::uint32_t actor_id)
    {
        auto& boards = B();
        std::scoped_lock guard(boards.lock);
        return boards.published.Read(actor_id);
    }

    void BeginTick()
    {
        B().pending.Clear();
    }

    void Stage(std::uint32_t actor_id, const Mapper::ContractReading& reading)
    {
        B().pending.Publish(actor_id, reading);
    }

    void CommitTick()
    {
        auto& boards = B();
        std::scoped_lock guard(boards.lock);
        std::swap(boards.published, boards.pending);
    }

    void Reset()
    {
        g_player_miss_logged.store(false);
        auto& boards = B();
        boards.pending.Clear();
        std::scoped_lock guard(boards.lock);
        boards.published.Clear();
    }
}
