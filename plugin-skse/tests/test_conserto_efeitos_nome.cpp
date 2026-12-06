// test_conserto_efeitos_nome.cpp
// D177: frostbite, wet clothing and exposure debt each get a display-only
// effect beside the stage's, with what the state does now. Each text is
// there while its state lasts and empty when the state ends - the runtime
// carries the ability exactly while the text is not empty.

#include "TestFramework.h"

#include "Apply/Consequences.h"
#include "Apply/StageEffect.h"
#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Body.h"
#include "Mapper/MapperParams.h"

#include <cstdio>
#include <string>

using namespace Longwinter::Engine::Thermal;
using Longwinter::Apply::ConsequenceInput;
using Longwinter::Apply::ConsequenceParams;
using Longwinter::Apply::ConsequenceState;
using Longwinter::Apply::WetLevel;
using Longwinter::Mapper::MapperParams;
using Longwinter::Mapper::WetnessLevel;

// The runtime casts one level into the other: the two must stay in step.
static_assert(static_cast<int>(WetLevel::Seco) == static_cast<int>(WetnessLevel::Seco));
static_assert(static_cast<int>(WetLevel::Umido) == static_cast<int>(WetnessLevel::Umido));
static_assert(static_cast<int>(WetLevel::Molhado) == static_cast<int>(WetnessLevel::Molhado));
static_assert(static_cast<int>(WetLevel::Encharcado) == static_cast<int>(WetnessLevel::Encharcado));

namespace
{
    bool Has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

    Longwinter::Apply::Consequences Evaluate(const ThermalOutput& out)
    {
        const ConsequenceParams cp;
        ConsequenceState st;
        ConsequenceInput ci;
        ci.difficulty = Difficulty::Intermediario;
        return Longwinter::Apply::Evaluate(out, ci, cp, st);
    }
}

// Frostbite: on in the cold, still on once warm (in Comfortable, where the
// stage shows nothing), off only after a cure.
LW_TEST(EfeitosComNome_FrostbiteEntersAndLeavesWithThePenalty)
{
    using Longwinter::Apply::FrostbiteEffectText;
    using Longwinter::Apply::StageEffectText;
    const ThermalParams params;
    const ConsequenceParams cp;

    ThermalInput input;
    input.difficulty = Difficulty::Intermediario;
    input.delta_seconds = 3.0f;

    // No marker yet: no text.
    {
        ThermalOutput out{};
        out.body_temp = 0.0f;
        out.stage = ClassifyStage(0.0f);
        LW_CHECK(FrostbiteEffectText(Evaluate(out)).empty());
    }

    // Hypothermia lights the marker.
    input.prev_body_temp = -80.0f;
    input.ambient_temp = -80.0f;
    const ThermalOutput cold = Tick(input, params);
    LW_CHECK(cold.frostbite_marker);
    const std::string in_cold = FrostbiteEffectText(Evaluate(cold));
    std::printf("  [F1] hypothermia: \"%s\"\n", in_cold.c_str());
    LW_CHECK(Has(in_cold, "maximum health"));

    // Warm again, Comfortable: the stage says nothing, frostbite still shows.
    input.prev_body_temp = 0.0f;
    input.ambient_temp = 0.0f;
    input.prev_frostbite_marker = cold.frostbite_marker;
    const ThermalOutput warm = Tick(input, params);
    LW_CHECK(warm.stage == Stage::Morno);
    LW_CHECK(warm.frostbite_marker);
    const auto cw = Evaluate(warm);
    LW_CHECK(StageEffectText(warm.stage, cw, cp, input.difficulty).empty());
    const std::string in_warm = FrostbiteEffectText(cw);
    std::printf("  [F2] comfortable, not cured: \"%s\"\n", in_warm.c_str());
    LW_CHECK(!in_warm.empty());

    // The stage text no longer carries the frostbite line in any stage.
    const float probes[] = { -95.0f, -80.0f, -60.0f, -40.0f, -20.0f };
    for (const float body : probes) {
        ThermalOutput out{};
        out.body_temp = body;
        out.stage = ClassifyStage(body);
        out.frostbite_marker = true;
        const auto c = Evaluate(out);
        LW_CHECK(!Has(StageEffectText(out.stage, c, cp, input.difficulty), "Frostbite"));
        LW_CHECK(!FrostbiteEffectText(c).empty());
    }

    // A bed cures it, and the text goes.
    input.prev_frostbite_marker =
        Longwinter::Apply::NextFrostbiteMarker(warm.frostbite_marker, Longwinter::Apply::FrostbiteCure::Cama);
    const ThermalOutput cured = Tick(input, params);
    LW_CHECK(!cured.frostbite_marker);
    LW_CHECK(FrostbiteEffectText(Evaluate(cured)).empty());
}

// Wet: one text per level, from damp on; dry clothing shows nothing. The
// line of D156 appears only at or above its wetness.
LW_TEST(EfeitosComNome_WetFollowsTheLevel)
{
    using Longwinter::Apply::WetEffectText;
    const MapperParams mapper;
    const ThermalParams thermal;
    const float trail[] = { 0.0f, 0.02f, 0.10f, 0.29f, 0.50f, 0.90f, 0.50f, 0.10f, 0.0f };
    for (const float w : trail) {
        const WetnessLevel level = Longwinter::Mapper::WetnessLevelOf(w, mapper);
        const std::string text = WetEffectText(static_cast<WetLevel>(level), w, 1.0f, thermal);
        std::printf("  [W] wetness %.2f level %s: \"%s\"\n", w, Longwinter::Mapper::ToString(level), text.c_str());
        LW_CHECK_EQ(text.empty(), level == WetnessLevel::Seco);
        if (level == WetnessLevel::Seco) {
            continue;
        }
        LW_CHECK(Has(text, "less of your warmth"));
        LW_CHECK(Has(text, "bites"));
        LW_CHECK_EQ(Has(text, "cannot warm up"), w >= thermal.molhado_sem_recuperar);
        if (level == WetnessLevel::Umido) {
            LW_CHECK(Has(text, "damp"));
        } else if (level == WetnessLevel::Molhado) {
            LW_CHECK(Has(text, "wet."));
        } else {
            LW_CHECK(Has(text, "soaked"));
        }
    }
    // Half the weight (D166, a mild region's rain): the body feels half, and
    // the numbers say so.
    const std::string full = WetEffectText(WetLevel::Molhado, 0.5f, 1.0f, thermal);
    const std::string half = WetEffectText(WetLevel::Molhado, 0.5f, 0.5f, thermal);
    LW_CHECK(Has(full, "35% less")); // D336: 0.5 ^ 1.5
    LW_CHECK(Has(half, "13% less"));
    LW_CHECK(!Has(half, "cannot warm up")); // 0.25 felt, under the 0.30 line
}

// Debt: shows while any is left, through the real core - it builds in the
// cold and pays off in comfort, and the text follows.
LW_TEST(EfeitosComNome_DebtShowsWhileItLasts)
{
    using Longwinter::Apply::DebtEffectText;
    const ThermalParams params;
    const ConsequenceParams cp;
    LW_CHECK(DebtEffectText(0.0f, cp).empty());
    LW_CHECK(DebtEffectText(-1.0f, cp).empty());

    ThermalInput input;
    input.prev_body_temp = -80.0f;
    input.ambient_temp = -80.0f;
    input.delta_seconds = 60.0f;
    const ThermalOutput cold = Tick(input, params);
    LW_CHECK(cold.exposure_debt > 0.0f);
    const std::string owed = DebtEffectText(cold.exposure_debt, cp);
    std::printf("  [D1] debt %.2f: \"%s\"\n", cold.exposure_debt, owed.c_str());
    LW_CHECK(Has(owed, "slower"));

    // 50 of debt with the reference 100: 1 / 1.5, a third slower.
    LW_CHECK(Has(DebtEffectText(50.0f, cp), "33% slower"));
    // A sliver still shows, without a 0%.
    const std::string sliver = DebtEffectText(0.001f, cp);
    LW_CHECK(Has(sliver, "a little slower"));

    input.prev_body_temp = 0.0f;
    input.ambient_temp = 0.0f;
    input.prev_exposure_debt = cold.exposure_debt;
    input.delta_seconds = 3600.0f;
    const ThermalOutput paid = Tick(input, params);
    LW_CHECK_EQ(paid.exposure_debt, 0.0f);
    LW_CHECK(DebtEffectText(paid.exposure_debt, cp).empty());
}
