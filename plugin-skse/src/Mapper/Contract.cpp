#include "Mapper/Contract.h"

#include <cmath>

namespace Longwinter::Mapper
{
    std::int32_t ContractStageIndex(Engine::Thermal::Stage stage)
    {
        const auto index = static_cast<std::int32_t>(stage);
        if (index < static_cast<std::int32_t>(Engine::Thermal::Stage::Morte) ||
            index > static_cast<std::int32_t>(Engine::Thermal::Stage::Desmaio)) {
            return kContractNeutral.stage;
        }
        return index;
    }

    ContractReading ContractReadingOf(float body_temp, Engine::Thermal::Stage stage, ShelterGrade shelter)
    {
        ContractReading reading;
        // A non-finite body never reaches a caller: it reads as neutral.
        reading.temperature = std::isfinite(body_temp) ? body_temp : kContractNeutral.temperature;
        reading.stage = ContractStageIndex(stage);
        reading.sheltered = shelter != ShelterGrade::None;
        return reading;
    }

    void ContractBoard::Publish(std::uint32_t actor_id, const ContractReading& reading)
    {
        if (actor_id == 0) {
            return;
        }
        readings_[actor_id] = reading;
    }

    ContractReading ContractBoard::Read(std::uint32_t actor_id) const
    {
        if (actor_id == 0) {
            return kContractNeutral;
        }
        const auto it = readings_.find(actor_id);
        return it == readings_.end() ? kContractNeutral : it->second;
    }

    bool ContractBoard::Holds(std::uint32_t actor_id) const
    {
        return actor_id != 0 && readings_.contains(actor_id);
    }

    float CalibrationForActorClass(std::int32_t)
    {
        return 1.0f;
    }
}
