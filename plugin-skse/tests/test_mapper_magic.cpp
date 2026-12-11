// test_mapper_magic.cpp
// Longwinter - Fase 5: the spells, on the bench.
//
// The lasting spells fill the magic term the core already sums, limited so
// that neither the skin nor the cooling wind carries the environment across
// zero. The instant ones move the state. Every case runs through the
// Assemble, so what is proven is what the tick will do, and every stage label
// comes from ClassifyStage.
//
// The cold place is the one of test_mapper_camp.cpp: the worst vanilla
// blizzard, T_place = 10 - 59.74*0.99 - 43 - 20 = -112.14, raw wind
// -0.698*75 = -52.35; the winter set (Hide on the four zones) insulates 64
// and seals 0.40. A Nord adds 3.

#include "TestFramework.h"

#include "Mapper/ExternalMagic.h"
#include "Mapper/Magic.h"

#include <sstream>

#include "Apply/ConsequenceParams.h"
#include "Apply/Consequences.h"
#include "Engine/Thermal/DifficultyTable.h"
#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"

#include <array>
#include <cmath>
#include <limits>
#include <vector>

using namespace Longwinter::Mapper;
using namespace Longwinter::Engine::Thermal;

namespace
{
    constexpr std::array kLevels{ Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista };
    constexpr std::array kTiers{ MagicTier::Novato, MagicTier::Aprendiz, MagicTier::Adepto };

    int Nivel(Difficulty level)
    {
        return level == Difficulty::Basico ? 0 : level == Difficulty::Realista ? 2 : 1;
    }

    CellSnapshot WorstVanillaBlizzard()
    {
        CellSnapshot blizzard;
        blizzard.has_region_weather = true;
        blizzard.region_snow_share = 0.99f;
        blizzard.weather_snow = true;
        blizzard.weather_wind_speed = 0.698f;
        blizzard.game_hour = 2.0f;
        return blizzard;
    }

    // The cold sunny noon: a snow region, pleasant weather, midday - no wind,
    // T_place = 10 - 59.74*0.99 + 3 = -46.14. Cold, but not so cold that the
    // winter set cannot cover it.
    CellSnapshot ColdSunnyNoon()
    {
        CellSnapshot sunny;
        sunny.has_region_weather = true;
        sunny.region_snow_share = 0.99f;
        sunny.weather_pleasant = true;
        sunny.game_hour = 12.0f;
        return sunny;
    }

    CellSnapshot Inn()
    {
        CellSnapshot inn;
        inn.interior = true;
        inn.location_chain = { { "LocTypeInn", "LocTypeHabitation" } };
        return inn;
    }

    std::vector<ClothingPiece> WinterSet()
    {
        std::vector<ClothingPiece> set;
        for (const std::uint32_t slots : { Slot::kBody, Slot::kHead | Slot::kHair, Slot::kHands, Slot::kFeet }) {
            ClothingPiece piece;
            piece.keyword_editor_ids = { "ArmorMaterialHide" };
            piece.armor_class = ArmorClass::Light;
            piece.slot_mask = slots;
            set.push_back(piece);
        }
        return set;
    }

    Harvest Scene(const CellSnapshot& cell, bool dressed)
    {
        Harvest harvest;
        harvest.cell = cell;
        if (dressed) {
            harvest.clothing = WinterSet();
        }
        harvest.race_editor_id = "NordRace";
        return harvest;
    }

    struct Run
    {
        Assembled assembled;
        float target = 0.0f; // where the body settles with these inputs
    };

    // One tick through the Assemble, and the target read by settling it. The
    // body starts away from zero, so a target of exactly zero is a reading and
    // not the starting value.
    Run Settle(const Harvest& harvest, Difficulty level, MapperParams mapper = {})
    {
        const ThermalParams thermal;
        mapper.nivel = Nivel(level);
        ActorThermalState state;
        state.body_temp = -50.0f;
        CellTemperatureState cells;
        Run run;
        run.assembled = Assemble(harvest, state, cells, 3.0f, mapper, thermal);
        run.target = ProjectSettled(run.assembled.input, Tick(run.assembled.input, thermal), thermal).body_temp;
        return run;
    }

    // A magnitude no tier will ever have: whatever the limit lets through.
    MapperParams Huge()
    {
        MapperParams params;
        params.magia_pele = { 1000.0f, 1000.0f, 1000.0f };
        params.magia_vento = { 1000.0f, 1000.0f, 1000.0f };
        return params;
    }

    float Severity(Difficulty level)
    {
        return GetDifficultyMultipliers(level).severidade_ambiente;
    }
}

LW_TEST(Mapper_Magic_DraughtReservesAtTheEventAndUsesAnIndependentMinute)
{
    using namespace std::chrono_literals;
    namespace M = Longwinter::Mapper;
    M::DraughtCooldown cooldown;
    const auto start = M::DraughtCooldown::Clock::time_point{};
    M::MapperParams params;
    LW_CHECK(cooldown.TryAccept(start));
    LW_CHECK(!cooldown.TryAccept(start));
    LW_CHECK(!cooldown.TryAccept(start + 15ms));
    const auto soothe = M::SootheGated(-30.0f, 0.0f, M::MagicTier::Novato, 100.0f, params);
    LW_CHECK(soothe.applied > 0.0f);
    LW_CHECK(!cooldown.TryAccept(start + 59999ms));
    LW_CHECK(cooldown.TryAccept(start + 60s));
    LW_CHECK(M::SootheGated(-30.0f, 0.0f, M::MagicTier::Novato, 0.0f, params).held);
    LW_CHECK(!cooldown.TryAccept(start + 60s));
    cooldown = {};
    LW_CHECK(cooldown.TryAccept(start + 61s));
}

LW_TEST(Mapper_Magic_TierDegrees)
{
    const MagicTierValues line{ 10.0f, 20.0f, 30.0f };
    LW_CHECK_EQ(TierDegrees(line, MagicTier::None), 0.0f);
    LW_CHECK_EQ(TierDegrees(line, MagicTier::Novato), 10.0f);
    LW_CHECK_EQ(TierDegrees(line, MagicTier::Aprendiz), 20.0f);
    LW_CHECK_EQ(TierDegrees(line, MagicTier::Adepto), 30.0f);
    // A negative or broken .ini value is no magic at all, never the opposite
    // line: a negative skin would be a cooling wind nobody cast.
    const MagicTierValues broken{ -10.0f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity() };
    LW_CHECK_EQ(TierDegrees(broken, MagicTier::Novato), 0.0f);
    LW_CHECK_EQ(TierDegrees(broken, MagicTier::Aprendiz), 0.0f);
    LW_CHECK_EQ(TierDegrees(broken, MagicTier::Adepto), 0.0f);
}

// No spell, no magic: the term is exactly what it was before this phase - the
// shelter offset inside a tent, zero outside.
LW_TEST(Mapper_Magic_NoSpell_NoTerm)
{
    for (const auto level : kLevels) {
        const auto open = Settle(Scene(WorstVanillaBlizzard(), true), level);
        LW_CHECK_EQ(open.assembled.magic.skin, 0.0f);
        LW_CHECK_EQ(open.assembled.magic.cooling, 0.0f);
        LW_CHECK_EQ(open.assembled.input.magic_bonus, 0.0f);
    }
}

// THE LIMIT, and the lock on the mirrored wind. However strong the skin, the
// environment stops at zero: naked or dressed, on the three levels, inside a
// tent and out, the body settles at exactly zero. The Mapper mirrors the
// core's effective wind to measure the deficit; if that line in the core ever
// changes, this is the case that fails.
LW_TEST(Mapper_Magic_Skin_StopsAtZero_Everywhere)
{
    for (const auto level : kLevels) {
        for (const bool dressed : { false, true }) {
            for (const bool tent : { false, true }) {
                auto harvest = Scene(WorstVanillaBlizzard(), dressed);
                if (tent) {
                    harvest.shelters = { { { ShelterGrade::Basica, ShelterMaterial::Encerada }, 70.0f } };
                }
                harvest.magic.skin = MagicTier::Adepto;
                const auto run = Settle(harvest, level, Huge());
                LW_CHECK(run.assembled.sheltered.sheltered == tent);
                LW_CHECK(run.assembled.magic.environment < 0.0f);
                LW_CHECK(run.assembled.magic.skin < 1000.0f);
                LW_CHECK_NEAR(run.target, 0.0, 1e-3);
            }
        }
    }
}

// The warm side: an inn, dressed, next to the hearth. The environment is
// already above zero, so the skin adds nothing - it cannot push anyone toward
// overheating, which is where the winter set indoors already is.
LW_TEST(Mapper_Magic_Skin_WarmSide_AddsNothing)
{
    constexpr float m = kUnitsPerMeter;
    for (const auto level : kLevels) {
        auto harvest = Scene(Inn(), true);
        harvest.heat = { { HeatTier::Large, 3.0f * m } };
        const auto without = Settle(harvest, level);
        harvest.magic.skin = MagicTier::Adepto;
        const auto with = Settle(harvest, level, Huge());
        LW_CHECK(with.assembled.magic.environment > 0.0f);
        LW_CHECK_EQ(with.assembled.magic.skin, 0.0f);
        LW_CHECK_NEAR(with.target, without.target, 1e-4);
    }
}

// The three tiers at the cold sunny noon, naked and dry: the deficit is larger
// than any tier on every level, and no target reaches the body's floor - so
// each degree of skin moves the target by exactly the severity. The magic
// follows the level like everything else the world does.
LW_TEST(Mapper_Magic_Skin_Tiers_ColdNoon_Naked)
{
    const MapperParams params;
    for (const auto level : kLevels) {
        const auto without = Settle(Scene(ColdSunnyNoon(), false), level);
        LW_CHECK(without.target > -100.0f);
        float previous = without.target;
        for (const auto tier : kTiers) {
            auto harvest = Scene(ColdSunnyNoon(), false);
            harvest.magic.skin = tier;
            const auto with = Settle(harvest, level);
            const float degrees = TierDegrees(params.magia_pele, tier);
            LW_CHECK_NEAR(with.assembled.magic.skin, degrees, 1e-5);
            LW_CHECK_NEAR(with.target - without.target, degrees * Severity(level), 1e-3);
            LW_CHECK(with.target > previous);
            previous = with.target;
        }
    }
}

// The consequence nobody notices reading the rule: someone already dressed for
// the weather gains NOTHING from the skin. Before D129 the winter set covered
// the whole deficit of the cold sunny noon; with the 0.88 ceiling it leaves
// ~-5, so the skin now closes that last bit instead of doing nothing.
LW_TEST(Mapper_Magic_Skin_DressedForTheWeather_ChangesNothing)
{
    for (const auto level : kLevels) {
        const auto without = Settle(Scene(ColdSunnyNoon(), true), level);
        LW_CHECK(without.target < 0.0f); // D129 ceiling keeps part of the cold even dressed
        auto harvest = Scene(ColdSunnyNoon(), true);
        harvest.magic.skin = MagicTier::Adepto;
        const auto with = Settle(harvest, level);
        LW_CHECK(with.assembled.magic.skin > 0.0f);
        LW_CHECK(with.target > without.target); // skin now closes the gap the ceiling leaves
        LW_CHECK(with.target <= 0.0f);
    }
}

// The channel choice, observable: the rain does not weaken the skin. Soaked,
// the clothing loses half its insulation and the cold target is aggravated;
// the skin's degrees stay whole, and only the aggravation - which weighs on
// every cold target alike - scales them. The same degrees given as insulation
// would lose the rain's half first. Naked at the cold sunny noon: soaked, no
// target reaches the body's floor on any level.
//
// And the price of the channel, in the same numbers: dry, on the Basic level,
// the skin gives LESS than the same degrees as clothing - it is scaled by the
// severity, and clothing is not.
LW_TEST(Mapper_Magic_Skin_RainDoesNotWeakenIt)
{
    // D262: this compares targets in a place deep enough for the extreme-cold
    // rule; the comparison is of the plateau arithmetic, so the rule is off.
    ThermalParams thermal;
    thermal.extremo_inicio = -200.0f;
    const MapperParams params;
    const float degrees = TierDegrees(params.magia_pele, MagicTier::Aprendiz);
    const auto target = [&](ThermalInput input, float wetness) {
        input.wetness = wetness;
        // From above: wet in the cold the body may not warm (D156), so a
        // target is only read where the body falls onto it.
        input.prev_body_temp = 100.0f;
        return ProjectSettled(input, Tick(input, thermal), thermal).body_temp;
    };
    for (const auto level : kLevels) {
        // D160 (M5): without the general sun, so the place stays as deep in
        // the cold as this comparison needs (the clothing must not reach the
        // deficit cap).
        MapperParams no_sun;
        no_sun.sol_dia = 0.0f;
        const auto without = Settle(Scene(ColdSunnyNoon(), false), level, no_sun).assembled.input;
        auto harvest = Scene(ColdSunnyNoon(), false);
        harvest.magic.skin = MagicTier::Aprendiz;
        const auto with = Settle(harvest, level, no_sun).assembled.input;
        auto as_clothing = without;
        as_clothing.clothing_insulation += degrees;
        LW_CHECK(target(without, 1.0f) > -100.0f);

        const float sev = Severity(level);
        const float dry_gain = target(with, 0.0f) - target(without, 0.0f);
        const float wet_gain = target(with, 1.0f) - target(without, 1.0f);
        const float dry_gain_as_clothing = target(as_clothing, 0.0f) - target(without, 0.0f);
        const float wet_gain_as_clothing = target(as_clothing, 1.0f) - target(without, 1.0f);
        LW_CHECK_NEAR(dry_gain, degrees * sev, 1e-3);
        LW_CHECK_NEAR(wet_gain, degrees * sev * (1.0f + thermal.agravo_molhado), 1e-3);
        LW_CHECK_NEAR(dry_gain_as_clothing, degrees, 1e-3);
        LW_CHECK_NEAR(wet_gain_as_clothing, degrees * (1.0f - thermal.perda_por_molhado) * (1.0f + thermal.agravo_molhado), 1e-3);
        LW_CHECK(wet_gain > wet_gain_as_clothing);
    }
    // The price: dry, on the Basic level, the skin loses to the same clothing.
    const auto basic_without = Settle(Scene(ColdSunnyNoon(), false), Difficulty::Basico).assembled.input;
    auto spelled = Scene(ColdSunnyNoon(), false);
    spelled.magic.skin = MagicTier::Aprendiz;
    const auto basic_with = Settle(spelled, Difficulty::Basico).assembled.input;
    auto basic_clothing = basic_without;
    basic_clothing.clothing_insulation += degrees;
    LW_CHECK(target(basic_with, 0.0f) < target(basic_clothing, 0.0f));
}

// The cooling wind is the skin with the sign flipped: however strong, the
// environment stops at zero - it relieves the heat and never chills.
LW_TEST(Mapper_Magic_Cooling_StopsAtZero)
{
    constexpr float m = kUnitsPerMeter;
    for (const auto level : kLevels) {
        auto harvest = Scene(Inn(), true);
        harvest.heat = { { HeatTier::Large, 1.0f * m } };
        harvest.magic.cooling = MagicTier::Adepto;
        const auto run = Settle(harvest, level, Huge());
        LW_CHECK(run.assembled.magic.environment > 0.0f);
        LW_CHECK_NEAR(run.target, 0.0, 1e-3);
    }
}

// And on the cold side it does nothing: nobody freezes by casting it in a
// blizzard.
LW_TEST(Mapper_Magic_Cooling_ColdSide_RemovesNothing)
{
    for (const auto level : kLevels) {
        const auto without = Settle(Scene(WorstVanillaBlizzard(), true), level);
        auto harvest = Scene(WorstVanillaBlizzard(), true);
        harvest.magic.cooling = MagicTier::Adepto;
        const auto with = Settle(harvest, level, Huge());
        LW_CHECK_EQ(with.assembled.magic.cooling, 0.0f);
        LW_CHECK_NEAR(with.target, without.target, 1e-4);
    }
}

// The three tiers of cooling at the hearth, dressed. On the warm side the
// clothing multiplies the environment, so the relief comes out multiplied by
// the same factor - and each tier relieves more than the one before.
LW_TEST(Mapper_Magic_Cooling_Tiers_Hearth_Dressed)
{
    constexpr float m = kUnitsPerMeter;
    const ThermalParams thermal;
    const MapperParams params;
    for (const auto level : kLevels) {
        auto harvest = Scene(Inn(), true);
        harvest.heat = { { HeatTier::Large, 1.0f * m } };
        const auto without = Settle(harvest, level);
        const float retained = 1.0f + HeatRetention(without.assembled.input.clothing_insulation
                * (1.0f - without.assembled.input.wetness * thermal.perda_por_molhado), thermal);
        float previous = without.target;
        for (const auto tier : kTiers) {
            harvest.magic.cooling = tier;
            const auto with = Settle(harvest, level);
            // D212: by the hearth the environment is the fire's ceiling, and
            // the cooling never takes it below zero.
            const float degrees = std::fmin(TierDegrees(params.magia_vento, tier), thermal.teto_fogo / Severity(level));
            LW_CHECK_NEAR(with.assembled.magic.cooling, degrees, 1e-4);
            LW_CHECK_NEAR(without.target - with.target, degrees * Severity(level) * retained, 1e-3);
            LW_CHECK(with.target < previous);
            previous = with.target;
        }
    }
}

// Inside a shelter the heat received does not scale with the level, and the
// magic is heat received. The same tent, the same fire, the same race and the
// same spell on the three levels: the spell moves the target by the SAME
// number of degrees everywhere - its own degrees, unscaled.
//
// And the order is what holds it. The same magic added AFTER the shelter
// offset (the negative control below) scales with the level again. The suite
// has no other case with magic and a shelter at once, so without this one the
// order could be swapped and nothing would say so.
LW_TEST(Mapper_Magic_InShelter_SameOnEveryLevel_AndTheOrderHoldsIt)
{
    constexpr float m = kUnitsPerMeter;
    const ThermalParams thermal;
    const MapperParams params;
    const float degrees = TierDegrees(params.magia_pele, MagicTier::Novato);

    auto harvest = Scene(WorstVanillaBlizzard(), false);
    harvest.shelters = { { { ShelterGrade::Especial, ShelterMaterial::Encerada }, 1.0f * m } };
    harvest.heat = { { HeatTier::Large, 4.5f * m } };

    float gain[3] = {};
    float gain_if_added_after[3] = {};
    for (const auto level : kLevels) {
        const int i = Nivel(level);
        const auto without = Settle(harvest, level);
        auto spelled = harvest;
        spelled.magic.skin = MagicTier::Novato;
        const auto with = Settle(spelled, level);
        LW_CHECK(with.assembled.sheltered.sheltered);
        LW_CHECK(with.target < 0.0f); // still on the cold side: the limit does not bind
        gain[i] = with.target - without.target;

        // The wrong order: the offset computed without the magic, the magic
        // added on top of it.
        ThermalInput swapped = without.assembled.input;
        swapped.magic_bonus += degrees;
        gain_if_added_after[i] = ProjectSettled(swapped, Tick(swapped, thermal), thermal).body_temp - without.target;
    }
    for (int i = 0; i < 3; ++i) {
        LW_CHECK_NEAR(gain[i], degrees, 1e-3);
    }
    // The negative control: in the wrong order the gain is the degrees times
    // the severity, so the three levels come apart.
    LW_CHECK_NEAR(gain_if_added_after[0], degrees * Severity(Difficulty::Basico), 1e-3);
    LW_CHECK_NEAR(gain_if_added_after[2], degrees * Severity(Difficulty::Realista), 1e-3);
    LW_CHECK(std::fabs(gain_if_added_after[2] - gain_if_added_after[0]) > 5.0f);
}

// Soothe: the body jumps toward zero, never past it, and the debt pays for
// exactly what was lifted.
LW_TEST(Mapper_Magic_Soothe_LiftsTowardZero_AndTheDebtPays)
{
    MapperParams params;
    params.magia_alivio = { 15.0f, 25.0f, 35.0f };
    params.magia_alivio_rebote = 1.0f;

    const auto deep = Soothe(-60.0f, 10.0f, MagicTier::Adepto, params);
    LW_CHECK_NEAR(deep.applied, 35.0, 1e-5);
    LW_CHECK_NEAR(deep.body_temp, -25.0, 1e-5);
    LW_CHECK_NEAR(deep.exposure_debt, 45.0, 1e-5);

    // Near zero it stops at zero, and only what was lifted is owed.
    const auto near = Soothe(-10.0f, 0.0f, MagicTier::Adepto, params);
    LW_CHECK_NEAR(near.applied, 10.0, 1e-5);
    LW_CHECK_NEAR(near.body_temp, 0.0, 1e-5);
    LW_CHECK_NEAR(near.exposure_debt, 10.0, 1e-5);

    // Warm, or at zero: nothing to relieve, nothing owed.
    for (const float body : { 0.0f, 12.0f }) {
        const auto warm = Soothe(body, 5.0f, MagicTier::Adepto, params);
        LW_CHECK_EQ(warm.applied, 0.0f);
        LW_CHECK_EQ(warm.body_temp, body);
        LW_CHECK_EQ(warm.exposure_debt, 5.0f);
    }

    // No tier, no relief.
    const auto none = Soothe(-60.0f, 0.0f, MagicTier::None, params);
    LW_CHECK_EQ(none.applied, 0.0f);
    LW_CHECK_EQ(none.body_temp, -60.0f);

    // Each tier lifts more than the one below.
    float previous = 0.0f;
    for (const auto tier : kTiers) {
        const auto out = Soothe(-80.0f, 0.0f, tier, params);
        LW_CHECK(out.applied > previous);
        previous = out.applied;
    }

    // A broken state degrades instead of spreading NaN.
    const auto broken = Soothe(std::numeric_limits<float>::quiet_NaN(), -3.0f, MagicTier::Adepto, params);
    LW_CHECK(std::isfinite(broken.body_temp));
    LW_CHECK(std::isfinite(broken.exposure_debt));
    LW_CHECK(broken.exposure_debt >= 0.0f);
}

// The rebound bites through the debt, and the debt only slows the recovery
// rate - which, since the heat got a rate of its own, governs only BELOW the
// comfort band's lower edge. Nobody decided that; it fell out of that change.
// So a Soothed body that stays at -20 pays nothing, and the same body back at
// -60 pays. Measured here so the next reader knows it is an effect.
LW_TEST(Mapper_Magic_Soothe_TheReboundBitesOnlyBelowTheComfortEdge)
{
    const ThermalParams thermal;
    const Longwinter::Apply::ConsequenceParams consequences;
    const float debt = 35.0f;
    const auto warm_step = [&](float body, float owed) {
        ThermalInput input;
        input.ambient_temp = 0.0f; // settles at zero: the body warms toward it
        input.difficulty = Difficulty::Intermediario;
        input.prev_body_temp = body;
        input.prev_exposure_debt = owed;
        input.delta_seconds = 3.0f;
        const auto params = Longwinter::Apply::DebtSlowedParams(thermal, body, owed, consequences);
        return Tick(input, params).body_temp;
    };
    // Inside the band: the heat rate governs, and the debt does not touch it.
    LW_CHECK_NEAR(warm_step(-20.0f, debt), warm_step(-20.0f, 0.0f), 1e-6);
    // Below it: the recovery rate governs, and the debt slows it.
    LW_CHECK(warm_step(-60.0f, debt) < warm_step(-60.0f, 0.0f) - 0.1f);
}

// The cold drink: a hot body drops toward zero, never past it, and nothing
// is owed.
LW_TEST(Mapper_Magic_ColdDrink_RelievesTheSymptom)
{
    MapperParams params;
    params.magia_bebida = 20.0f;

    const auto hot = ColdDrink(60.0f, 7.0f, params);
    LW_CHECK_NEAR(hot.applied, 20.0, 1e-5);
    LW_CHECK_NEAR(hot.body_temp, 40.0, 1e-5);
    LW_CHECK_EQ(hot.exposure_debt, 7.0f);

    const auto mild = ColdDrink(8.0f, 0.0f, params);
    LW_CHECK_NEAR(mild.applied, 8.0, 1e-5);
    LW_CHECK_NEAR(mild.body_temp, 0.0, 1e-5);

    for (const float body : { 0.0f, -30.0f }) {
        const auto cold = ColdDrink(body, 0.0f, params);
        LW_CHECK_EQ(cold.applied, 0.0f);
        LW_CHECK_EQ(cold.body_temp, body);
    }
}

// Conjured shelters last in GAME hours; the greater one holds a night whatever
// the .ini says; and a shelter whose placement time was lost is gone.
LW_TEST(Mapper_Magic_ConjuredShelter_Deadline)
{
    MapperParams params;
    params.magia_abrigo_menor_horas = 2.0f;
    params.magia_abrigo_maior_horas = 10.0f;
    LW_CHECK_EQ(ConjuredShelterHours(ConjuredShelter::Menor, params), 2.0f);
    LW_CHECK_EQ(ConjuredShelterHours(ConjuredShelter::Maior, params), 10.0f);

    params.magia_abrigo_maior_horas = 4.0f; // a night is the floor
    LW_CHECK_EQ(ConjuredShelterHours(ConjuredShelter::Maior, params), kGreaterShelterMinimumHours);
    params.magia_abrigo_maior_horas = std::numeric_limits<float>::quiet_NaN();
    LW_CHECK_EQ(ConjuredShelterHours(ConjuredShelter::Maior, params), kGreaterShelterMinimumHours);

    params = MapperParams{};
    const float placed = 100.0f;
    const float menor = ConjuredShelterHours(ConjuredShelter::Menor, params);
    LW_CHECK(!ConjuredShelterExpired(ConjuredShelter::Menor, placed, placed + menor - 0.01f, params));
    LW_CHECK(ConjuredShelterExpired(ConjuredShelter::Menor, placed, placed + menor, params));
    LW_CHECK(!ConjuredShelterExpired(ConjuredShelter::Maior, placed, placed + 7.99f, params));
    LW_CHECK(ConjuredShelterExpired(ConjuredShelter::Maior, placed, placed + 8.0f, params));
    LW_CHECK(ConjuredShelterExpired(ConjuredShelter::Maior, std::numeric_limits<float>::quiet_NaN(), placed, params));
    LW_CHECK(ConjuredShelterExpired(ConjuredShelter::Menor, placed, std::numeric_limits<float>::infinity(), params));
}


LW_TEST(ExternalMagicCatalog_ParseResolveAndPrecedence)
{
    namespace M = Longwinter::Mapper;
    M::ExternalMagicCatalog catalog;
    std::istringstream input(
        "\xEF\xBB\xBF# comment\r\n"
        " MGEF | Other Magic.ESL | 0a1 | skin | novice \r\n"
        "SPEL|Other Magic.ESL|a2|wind|adept\n"
        "MGEF|Other Magic.ESL|a1|ward|apprentice\n"
        "MGEF|Absent.esp|800|soothe|apprentice\n"
        "SPEL|Longwinter_Core.esp|861|skin|novice\n"
        "SPEL|Other Magic.ESL|a4|drink|apprentice\n"
        "SPEL|Other Magic.ESL|a5|dry|novice\n"
        "MGEF|Other Magic.ESL|0x800|skin|novice\n"
        "SPEL|Other Magic.ESL|a7|shelter|adept\n"
        "MGEF|../Path.esp|800|skin|novice\n"
        "MGEF|Other Magic.ESL|a8|ward|adept\n"
        "MGEF|Other Magic.ESL|a9|skin|novice|extra\n"
        "MGEF|Other Magic.ESL|abc|skin\n"
        "MGEF|Other Magic.ESL|000000|skin|novice\n");
    const auto report = catalog.Read(input, [](const M::ExternalMagicRow& row) -> M::ExternalMagicTarget {
        using R = M::ExternalMagicResolution;
        if (row.plugin == "Absent.esp") {
            return { R::MissingPlugin };
        }
        if (row.plugin == "Longwinter_Core.esp") {
            LW_CHECK(M::FindMagicBySpell(row.local) != nullptr);
            return { R::Internal };
        }
        if (row.local == 0xA4) {
            return { R::AmbiguousEffect };
        }
        LW_CHECK(row.plugin == "Other Magic.ESL");
        return { R::Found, 0xFE123000 | row.local, row.local == 0xA5 ? 0xFE1230A6u : 0u };
    });
    LW_CHECK(report.total == 14);
    LW_CHECK(report.resolved == 3);
    LW_CHECK(report.missing_plugins == 1);
    LW_CHECK(report.rejected == 10);
    LW_CHECK(report.first_rejected_line == 4);
    const auto* exact = catalog.FindActive(0xFE1230A1, 0xFE1230A2);
    const auto* fallback = catalog.FindActive(7, 0xFE1230A2);
    LW_CHECK(exact && exact->line == M::MagicLine::Skin);
    LW_CHECK(fallback && fallback->line == M::MagicLine::Wind);
    LW_CHECK(catalog.FindActive(7, 0xFE1230A3) == nullptr);
    LW_CHECK(catalog.FindApplied(0xFE1230A2) == nullptr);
    LW_CHECK(catalog.FindApplied(0xFE1230A6) && catalog.FindApplied(0xFE1230A6)->line == M::MagicLine::Dry);
}

LW_TEST(ExternalMagicCatalog_UsesAllSixExistingThermalLines)
{
    namespace M = Longwinter::Mapper;
    M::ExternalMagicCatalog catalog;
    std::istringstream input(
        "MGEF|Fixture.esp|1|skin|adept\n"
        "SPEL|Fixture.esp|2|wind|novice\n"
        "MGEF|Fixture.esp|3|ward|apprentice\n"
        "MGEF|Fixture.esp|4|soothe|apprentice\n"
        "SPEL|Fixture.esp|5|drink|apprentice\n"
        "MGEF|Fixture.esp|6|dry|novice\n");
    const auto stats = catalog.Read(input, [](const M::ExternalMagicRow& row) -> M::ExternalMagicTarget {
        return { M::ExternalMagicResolution::Found, row.local, row.local == 5 ? 7u : 0u };
    });
    LW_CHECK(stats.resolved == 6);
    const M::MagicCatalogEntry* lasting[] = { catalog.FindActive(1, 0), catalog.FindActive(0, 2),
        catalog.FindActive(3, 0), catalog.FindActive(4, 0) };
    const auto active = M::ActiveMagicOf(lasting);
    const M::MapperParams params;
    LW_CHECK(active.skin == M::MagicTier::Adepto);
    LW_CHECK(active.cooling == M::MagicTier::Novato);
    LW_CHECK(M::WardShare(active, params) > 0.0f);

    const auto* soothe = catalog.FindApplied(4);
    const auto* drink = catalog.FindApplied(7);
    const auto* dry = catalog.FindApplied(6);
    LW_CHECK(soothe && soothe->line == M::MagicLine::Soothe);
    LW_CHECK(drink && drink->line == M::MagicLine::Drink);
    LW_CHECK(dry && dry->line == M::MagicLine::Dry);
    if (soothe) {
        LW_CHECK(M::SootheGated(-50.0f, 0.0f, soothe->tier, 10000.0f, params).applied > 0.0f);
        LW_CHECK(M::SootheGated(-50.0f, 0.0f, soothe->tier, 0.0f, params).held);
    }
    LW_CHECK(M::ColdDrink(50.0f, 0.0f, params).applied > 0.0f);
    LW_CHECK(M::SteamDry(0.0f, 0.8f, false, params).removed > 0.0f);
    LW_CHECK(M::SteamDry(0.0f, 0.8f, true, params).removed == 0.0f);
}
