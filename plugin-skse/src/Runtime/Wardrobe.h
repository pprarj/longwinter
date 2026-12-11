#pragma once

#include "Mapper/Camp.h"

namespace Longwinter::Runtime::Wardrobe
{
    enum class Action { Hang, Collect };

    void Resolve();
    bool IsArt(const RE::TESBoundObject* base);
    void Place(RE::TESObjectREFR& tent, const Mapper::Shelter& shelter);
    std::optional<Action> ReadAction(const RE::TESObjectREFR& art);
    void Use(RE::TESObjectREFR& art, Action action);
    bool Remove(RE::FormID tent);
    void OnLoad();
}
