// test_conserto_crash_carga.cpp
// Longwinter - conserto: the crash on loading an old save (D324-D325).
//
// The plan each display ability goes through on a tick: a form that did not
// resolve is never handed to the engine (no add, no remove), one that did is
// added or removed only when it is not already as wanted. And the resolved
// count the log prints is counted, not a literal.

#include "TestFramework.h"

#include "Apply/StageEffect.h"

#include <array>

namespace
{
    namespace A = Longwinter::Apply;
}

LW_TEST(ConsertoCrashCarga_Unresolved_NeverReachesTheEngine)
{
    // Every combination of carried / wanted: an unresolved form is skipped.
    for (const bool has : { false, true }) {
        for (const bool want : { false, true }) {
            LW_CHECK(A::PlanCarry(false, has, want) == A::CarryAction::Skip);
        }
    }
}

LW_TEST(ConsertoCrashCarga_Resolved_AddsOrRemovesOnlyOnChange)
{
    LW_CHECK(A::PlanCarry(true, false, true) == A::CarryAction::Add);
    LW_CHECK(A::PlanCarry(true, true, false) == A::CarryAction::Remove);
    LW_CHECK(A::PlanCarry(true, true, true) == A::CarryAction::Keep);
    LW_CHECK(A::PlanCarry(true, false, false) == A::CarryAction::Keep);
}

LW_TEST(ConsertoCrashCarga_CountResolved_SaysTheRealNumber)
{
    // The seven condition abilities (frostbite, wet, debt, four parts): the
    // old log said "3" whatever resolved.
    const std::array<bool, 7> all{ true, true, true, true, true, true, true };
    LW_CHECK_EQ(A::CountResolved(all), static_cast<std::size_t>(7));
    const std::array<bool, 7> two_missing{ true, true, true, false, true, false, true };
    LW_CHECK_EQ(A::CountResolved(two_missing), static_cast<std::size_t>(5));
    const std::array<bool, 7> none{};
    LW_CHECK_EQ(A::CountResolved(none), static_cast<std::size_t>(0));
    // The ten stage slots: Morno has none, so nine at most.
    const std::array<bool, 10> stages{ true, true, true, true, true, false, true, true, true, true };
    LW_CHECK_EQ(A::CountResolved(stages), static_cast<std::size_t>(9));
}
