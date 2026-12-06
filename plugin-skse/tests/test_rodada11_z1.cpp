#include "TestFramework.h"

#include "Mapper/CampPlan.h"
#include "Apply/Visual.h"

namespace
{
    namespace M = Longwinter::Mapper;
    namespace A = Longwinter::Apply;
}

LW_TEST(Rodada11Z1_SpectralAimPrefersNativeTargetsAndRejectsOutside)
{
    LW_CHECK(M::SpectralAimCanReplace(0, 0x14, 0xFF001058));
    LW_CHECK(M::SpectralAimCanReplace(0x14, 0x14, 0xFF001058));
    LW_CHECK(M::SpectralAimCanReplace(0xFF001058, 0x14, 0xFF001058));
    LW_CHECK(!M::SpectralAimCanReplace(0xFF00105A, 0x14, 0xFF001058)); // vanilla already picked our art
    LW_CHECK(!M::SpectralAimCanReplace(0xFF001064, 0x14, 0xFF001058)); // the real fire retains priority
    LW_CHECK(!M::SpectralAimCanReplace(0, 0x14, 0));
    LW_CHECK(M::IsInsideSpectralCanopy({0, 234, 0}));
    LW_CHECK(!M::IsInsideSpectralCanopy({0, -1, 0}));
    LW_CHECK(!M::IsInsideSpectralCanopy({0, 469, 0}));
    LW_CHECK(!M::IsInsideSpectralCanopy({295, 234, 0}));
    LW_CHECK(!M::IsInsideSpectralCanopy({0, 234, 160}));
    LW_CHECK(!M::IsInsideSpectralCanopy({0, 234, -40}));
}

LW_TEST(Rodada11Z1_SpectralAimIntersectsTheVisibleBedWithinReach)
{
    const auto quilt = M::SpectralBedAimDistance({0, 0, 50}, {0, 0, -1}, 180.0f);
    const auto pillow = M::SpectralBedAimDistance({0, 54, 50}, {0, 0, -1}, 180.0f);
    LW_CHECK(quilt && pillow);
    LW_CHECK_NEAR(*quilt, 38.1f, 0.01f);
    LW_CHECK_NEAR(*pillow, 30.0f, 0.01f);
    LW_CHECK(!M::SpectralBedAimDistance({0, 0, 50}, {0, 0, -1}, 30.0f));
    LW_CHECK(!M::SpectralBedAimDistance({70, 0, 50}, {0, 0, -1}, 180.0f));
    LW_CHECK(!M::SpectralBedAimDistance({0, 0, 50}, {0, 0, 1}, 180.0f));
    LW_CHECK(!M::SpectralBedAimDistance({0, 0, 50}, {0, 0, 0}, 180.0f));
    LW_CHECK_EQ(A::WarmHandsPromptText("e"), "E - STOP WARMING HANDS");
    LW_CHECK_EQ(A::WarmHandsPromptText("e", "YOUR CONJURED BEDROLL"), "E - YOUR CONJURED BEDROLL");
}
