#pragma once

namespace RE
{
    class PlayerCharacter;
}

namespace Longwinter::Runtime::WalkingStick
{
    void Update(RE::PlayerCharacter* player);
    void ObserveEquip(RE::FormID item, bool equipped);
    void Reset();
}
