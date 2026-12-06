#pragma once

// Contract.h
// Longwinter - Mapper (pure)
//
// What the public Papyrus contract (Longwinter.psc, v1, read-only) answers
// for an actor, decided with no engine header so the bench can hold it:
//
//   GetTemperature(actor) -> the body temperature of the last tick
//   GetStage(actor)       -> the stage index 0..9 (0=Morte .. 5=Morno .. 9=Desmaio)
//   IsSheltered(actor)    -> whether the last tick placed the actor under a
//                            shelter grade (a tent floor)
//
// The tick publishes one reading per actor it ran this tick - the player and
// every NPC or follower the NPC pass served. An actor the board does not hold
// (None, a creature, someone outside high process, anyone before the first
// tick after a load) reads as the neutral the v1 stubs always returned:
// 0.0, 5, False. The board is replaced whole each tick, so an actor that
// stops being served falls back to neutral instead of keeping a stale value.

#include "Engine/Thermal/ThermalTypes.h"
#include "Mapper/Camp.h"

#include <cstddef>
#include <cstdint>
#include <unordered_map>

namespace Longwinter::Mapper
{
    struct ContractReading
    {
        float temperature = 0.0f;
        std::int32_t stage = 5; // Stage::Morno
        bool sheltered = false;
    };

    // The value of an actor nobody is tracking. Same as the v1 stubs.
    inline constexpr ContractReading kContractNeutral{};

    // The stage as the contract numbers it: the enum order, 0..9.
    std::int32_t ContractStageIndex(Engine::Thermal::Stage stage);

    // One actor's reading out of what its tick produced.
    ContractReading ContractReadingOf(float body_temp, Engine::Thermal::Stage stage, ShelterGrade shelter);

    class ContractBoard
    {
    public:
        // Form id 0 is never published: it is what a None actor reads as.
        void Publish(std::uint32_t actor_id, const ContractReading& reading);

        // The reading of the last tick, or kContractNeutral.
        ContractReading Read(std::uint32_t actor_id) const;

        bool Holds(std::uint32_t actor_id) const;
        std::size_t Size() const { return readings_.size(); }
        void Clear() { readings_.clear(); }

    private:
        std::unordered_map<std::uint32_t, ContractReading> readings_;
    };

    // GetCalibrationForActorClass: 0 = humanoid, 1 = beast. The model has no
    // per-class scale in v1 - the racial table is additive, per race, and
    // creatures are outside the NPC pass - so every class reads 1.0, the
    // value the stub always returned. A class number the contract does not
    // define reads 1.0 too: neutral, never an error.
    float CalibrationForActorClass(std::int32_t actor_class);
}
