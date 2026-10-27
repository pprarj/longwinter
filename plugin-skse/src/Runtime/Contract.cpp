#include "Runtime/Contract.h"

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

        Mapper::ContractReading ReadingFor(RE::Actor* a_target)
        {
            if (!a_target) {
                return Mapper::kContractNeutral;
            }
            return Read(a_target->GetFormID());
        }

        float GetTemperature(RE::StaticFunctionTag*, RE::Actor* a_target)
        {
            return ReadingFor(a_target).temperature;
        }

        std::int32_t GetStage(RE::StaticFunctionTag*, RE::Actor* a_target)
        {
            return ReadingFor(a_target).stage;
        }

        bool IsSheltered(RE::StaticFunctionTag*, RE::Actor* a_target)
        {
            return ReadingFor(a_target).sheltered;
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
        auto& boards = B();
        boards.pending.Clear();
        std::scoped_lock guard(boards.lock);
        boards.published.Clear();
    }
}
