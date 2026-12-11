#pragma once

#include "Mapper/Food.h"

#include <cstdint>

namespace Longwinter::Runtime::FoodCard
{
    void Install();
    void Reset();
    void Clear(std::uint64_t world);
    std::uint64_t World();
    bool WantsPreview(const Mapper::MapperParams& params);
    // Game thread only. The movie consumes an immutable copy of the result.
    void Publish(std::uint64_t world, const Mapper::FoodCardContext& context, const Mapper::MapperParams& params);
}
