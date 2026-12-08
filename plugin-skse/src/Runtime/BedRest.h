#pragma once

#include "Mapper/CampPlan.h"

namespace Longwinter::Runtime::BedRest
{
    void Load();
    void Update(RE::PlayerCharacter* player, float delta);
    void ObserveInput(const RE::InputEvent* events);

    bool Available();
    bool Start(RE::PlayerCharacter& player, RE::TESObjectREFR& bed, RE::TESObjectREFR& tent,
        RE::TESObjectREFR& mat, const Mapper::LaidPiece& placement, Mapper::TentChoice choice,
        RE::NiPointer<RE::NiNode> carried_camera);

    struct FurnitureUse
    {
        RE::FormID marker = 0;
        RE::FormID tent = 0;
    };
    FurnitureUse ReadUse(RE::FormID furniture, bool in_furniture_transition);

    struct Menu
    {
        RE::FormID marker;
        Mapper::CampMenu kind;
    };
    std::optional<Menu> ActiveMenu();
    void Choose(RE::FormID marker, Mapper::TentChoice choice);

    struct Continuation
    {
        RE::ObjectRefHandle bed;
        RE::ObjectRefHandle tent;
        Mapper::TentChoice choice;
        RE::NiPointer<RE::NiNode> camera;
    };
    std::optional<Continuation> TakeContinuation();
    void ReportSleepActivation(RE::FormID bed, bool accepted);
    void CancelSleepHandoff();
    void LogFrame(const char* event, const RE::PlayerCharacter& player, const RE::TESObjectREFR& furniture,
        const RE::TESObjectREFR* mat = nullptr);
}
