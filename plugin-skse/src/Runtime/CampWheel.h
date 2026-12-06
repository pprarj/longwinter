#pragma once

// CampWheel.h
// Longwinter - Runtime (Fase 12 etapa B)
//
// The camp wheel: [Acampamento] iTeclaRoda opens a radial window, centered on
// the screen, with one slice per camp kit the group carries (Mapper/CampWheel
// builds the list and asks PlanMount which slices can go). The mouse picks,
// a left click uses that kit - the blueprint, as from the pack - and Esc, the
// key again, a right click or a click past the rim close it. A greyed slice
// says why in the hub. Log: CAMP wheel open / close / choice= / refused=.
//
// Drawn as an SKSE Menu Framework window (AddWindow, blocking input), opened
// by our own key outside the SMF menu - the route measured in Fase 12 B
// item 0. Without the SMF the wheel is not there and the kits still work.

namespace Longwinter::Runtime::CampWheel
{
    // kDataLoaded, after the settings pages.
    void Register();

    // True once the window and the key are registered with the SMF.
    bool Available();
}