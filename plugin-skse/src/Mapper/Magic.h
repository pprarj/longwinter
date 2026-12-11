#pragma once

// Magic.h
// Longwinter - Mapper (Fase 5)
//
// The spells, as plain rules. The runtime reads which of our effects are
// active and which instant spell was just cast; everything they DO to the
// thermal state is decided here, on the bench. Nothing here changes the core:
// the lasting spells fill the magic term the core already sums, and the
// instant ones move the state the runtime carries between ticks, the same way
// the frostbite cure does.

#include "Engine/Thermal/ThermalInput.h"
#include "Engine/Thermal/ThermalParams.h"
#include "Mapper/MapperParams.h"
#include "Mapper/MapperTypes.h"

#include <chrono>
#include <optional>

namespace Longwinter::Mapper
{
    class DraughtCooldown
    {
    public:
        using Clock = std::chrono::steady_clock;

        bool TryAccept(Clock::time_point now)
        {
            if (last && now - *last < std::chrono::seconds(60)) {
                return false;
            }
            last = now;
            return true;
        }

    private:
        std::optional<Clock::time_point> last;
    };

    // A tier of a spell line. None when the line is not active.
    enum class MagicTier
    {
        None,
        Novato,
        Aprendiz,
        Adepto
    };

    const char* ToString(MagicTier tier);

    // The lasting spells active on the actor, as the reader found them. Two
    // tiers of the same line at once: the highest counts - a line does not
    // add up with itself.
    struct ActiveMagic
    {
        MagicTier skin = MagicTier::None;    // Alteration: warmth against the cold
        MagicTier cooling = MagicTier::None; // Alteration: the cooling wind
        MagicTier ward = MagicTier::None;    // Alteration: Rainward (D286)
        // D290: the vanilla Resist Frost from potions and spells on the actor,
        // in percent - the temporary modifier only (race and enchantments are
        // permanent and stay out).
        float resist_frost = 0.0f;
    };

    // The degrees of a tier; zero for None.
    float TierDegrees(const MagicTierValues& line, MagicTier tier);

    // The magic term, split so the log can say what each line did.
    struct MagicHeat
    {
        float skin = 0.0f;    // >= 0, what the skin added
        float cooling = 0.0f; // >= 0, what the wind removed
        // The environment the core would compute WITHOUT the magic term, in
        // the target's scale (after the severity, and with the shelter's
        // heat rule applied). The two limits are measured against it.
        float environment = 0.0f;
        float bonus = 0.0f; // skin - cooling: what goes into magic_bonus
        // D114/D160: what the skin line could not spend on warming (the part
        // the deficit cap threw away), >= 0. It dries the clothing as heat.
        float skin_spare = 0.0f;
        // D290: what the temporary Resist Frost added, >= 0, in the deficit
        // the skin left.
        float resist = 0.0f;
        // D289: the extra the cooling wind took to hold the body, >= 0
        // (filled by the Assemble, after every other term).
        float hold = 0.0f;
    };

    // D290: the degrees of a Resist Frost percent, capped.
    float ResistFrostDegrees(float resist_percent, const MapperParams& params);

    // D286: the share of the wetting Rainward stops, [0,1]; 0 when inactive.
    float WardShare(const ActiveMagic& magic, const MapperParams& params);

    // D289: with the cooling wind active, the extra degrees of magic_bonus
    // to take off `input` (complete, prev_body_temp and delta filled) so the
    // tick of the core does not carry the body above max(prev body, 0). Never
    // more than the environment above zero - the wind still never chills
    // (D097). 0 when the body is not rising, or the environment is not warm.
    // D338: `hold_share` [0,1] of the rise is held (1 = D289, the body stops;
    // less lets the body still rise, slower).
    float CoolingHold(const Engine::Thermal::ThermalInput& input, const Engine::Thermal::ThermalParams& thermal, float hold_share = 1.0f);

    // D287: Steam Dry - all the water off at once, the body paying
    // magia_secar_custo degrees per full soak. Refused (nothing moves) in the
    // water or with nothing to dry.
    struct SteamDryResult
    {
        float body_temp = 0.0f;
        float wetness = 0.0f;
        float removed = 0.0f; // wetness taken off, >= 0
        float cost = 0.0f;    // degrees the body paid, >= 0
        const char* refused = nullptr; // "water", "dry" or nullptr
    };
    SteamDryResult SteamDry(float body_temp, float wetness, bool in_water, const MapperParams& params);
    // What the player reads after a Steam Dry.
    const char* SteamDryText(const SteamDryResult& result);

    // D288: fire damage received dries - fogo_seca off the wetness, never
    // below fogo_seca_piso; `since_last` real seconds since the last hit that
    // counted, under fogo_seca_trava it is held; never in the water.
    struct FireDryResult
    {
        float wetness = 0.0f;
        float removed = 0.0f;
        bool held = false;
        bool in_water = false;
        bool counted = false; // the hit restarts the lock
    };
    FireDryResult FireDry(float wetness, bool in_water, float since_last, const MapperParams& params);

    // The environment the core computes, without the magic term: the core's
    // first step plus the shelter's heat rule. Never crossed by magic (the
    // skin fills at most the deficit, the wind removes at most the surplus),
    // so its sign is the side the actor is on - the perks read it (D153).
    float EnvironmentWithoutMagic(const Engine::Thermal::ThermalInput& input, const CellClimate& place,
        const Engine::Thermal::ThermalParams& thermal);

    // What the lasting spells put into magic_bonus.
    //
    // The skin fills at most the environment's DEFICIT and the wind removes
    // at most its SURPLUS: neither can carry the environment across zero. On
    // the warm side the clothing multiplies the environment, so heat added
    // there would come out amplified - the skin stays out of it by
    // construction, and the limit is on the environment rather than on the
    // body because the body follows the target, and a term switched by the
    // body would flip on and off around zero every tick.
    //
    // `input` is the tick's input with every other term already filled;
    // its magic_bonus is ignored. `place` is what the actor stands in, after
    // the shelter: inside one, the heat received is not scaled by the level
    // (ShelterHeatOffset), so a degree of magic moves the environment by one
    // degree there and by the severity outside.
    //
    // The core's effective wind is mirrored here - the one line of the core
    // this depends on. A bench case settles a huge skin at exactly zero, so a
    // change to that line in the core fails the suite instead of shifting the
    // limit in silence.
    MagicHeat ComputeMagicHeat(const ActiveMagic& magic,
        const Engine::Thermal::ThermalInput& input,
        const CellClimate& place,
        const MapperParams& params,
        const Engine::Thermal::ThermalParams& thermal);

    // --- Instant spells: they move the state, not the environment ---

    struct Relief
    {
        float body_temp = 0.0f;
        float exposure_debt = 0.0f;
        float applied = 0.0f; // degrees the body actually moved, >= 0
        // D265: cast inside the recharge - nothing moved, nothing owed.
        bool held = false;
    };

    // Soothe-like relief: lifts a cold body toward zero, never past it, and
    // the debt pays for it - `magia_alivio_rebote` per degree actually lifted.
    // A body already at or above zero is left alone, and owes nothing.
    Relief Soothe(float body_temp, float exposure_debt, MagicTier tier, const MapperParams& params);

    // D265: Soothe through its recharge. `since_last` is the real seconds
    // since the last relief that moved the body; under magia_alivio_recarga
    // the cast is held (no lift, no debt). Recasting does not stack.
    Relief SootheGated(float body_temp, float exposure_debt, MagicTier tier, float since_last, const MapperParams& params);

    // D314: a Soothe cast now gives Illusion experience - the same window
    // SootheGated relieves in. Inside the recharge the cast does nothing, and
    // nothing is not a practice of the school.
    bool SootheGivesXp(float since_last, const MapperParams& params);

    // Conserto rodada 10 C (D346): a lasting spell of ours cast again while
    // its effect is still on gives no experience - the D314 mechanism (the
    // skill usage multiplier at 0) on the lines that are recast: the skin,
    // the cooling wind and Rainward. The instant lines have their own rule
    // (Soothe, D314) or nothing to repeat.
    struct RecastXp
    {
        bool skin = true;
        bool cooling = true;
        bool ward = true;
        bool operator==(const RecastXp&) const = default;
    };
    RecastXp RecastGivesXp(const ActiveMagic& active);

    // D265: what the player reads after a relief - the lift is borrowed
    // (the debt), or the spell is still recharging. nullptr: nothing to say.
    const char* ReliefText(const Relief& relief);

    // Cold drink: lowers a hot body toward zero, never past it. No rebound:
    // it relieves the symptom, and the heat that caused it is still there.
    Relief ColdDrink(float body_temp, float exposure_debt, const MapperParams& params);

    // --- Conjured shelters ---

    enum class ConjuredShelter
    {
        Menor, // Adept: shelters, warms, no bed
        Maior  // Master: a whole camp with a bed
    };

    const char* ToString(ConjuredShelter kind);

    // A conjured tent near the actor. The reader finds it by the conjured
    // base, which is its own - never through the camp catalog: breaking camp
    // reads that catalog and hands a kit back for every piece it recognizes,
    // and a conjured tent recognized there would print tent kits (D099).
    struct ConjuredPiece
    {
        ConjuredShelter kind = ConjuredShelter::Menor;
        float distance_units = 0.0f;
    };

    // The greater shelter has to hold a night, whatever the .ini says.
    constexpr float kGreaterShelterMinimumHours = 8.0f;

    // How long a conjured shelter lasts, in GAME hours. A spell's duration
    // runs on real seconds, and sleeping compresses one into the other - so
    // the deadline is counted here, in game time, and not by an effect.
    float ConjuredShelterHours(ConjuredShelter kind, const MapperParams& params);

    // Whether a shelter conjured at `placed_hours` is gone at `now_hours`
    // (both in game hours since the start). Anything non-finite counts as
    // gone: a shelter the state lost track of must not stay forever.
    bool ConjuredShelterExpired(ConjuredShelter kind, float placed_hours, float now_hours, const MapperParams& params);
}
