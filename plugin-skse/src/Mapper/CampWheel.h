#pragma once

// CampWheel.h
// Longwinter - Mapper (pure), Fase 12 etapa B
//
// The camp wheel: one slice per camp kit the group carries (the player and
// the followers near, the group of the mount), read from the catalog
// (CampCatalog, D149) and not from a fixed list. Whether a slice can be
// chosen is asked of PlanMount itself, with the slice's kit as the kit used:
// the wheel holds no rule of its own about firewood, the pot or the field
// stations - a slice is greyed exactly when using that kit would be refused.
// Choosing a slice is using the kit (Runtime/Camp UseKit), the same path as
// the inventory click.

#include "Mapper/CampPlan.h"
#include "Mapper/MapperParams.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Longwinter::Mapper
{
    // Why a slice is greyed. Each one is a refusal of PlanMount.
    enum class WheelBlock
    {
        None,
        Interior,      // MountRefusal::Interior
        AlreadyCamped, // MountRefusal::AlreadyCamped (a tent kit, our tent near)
        Firewood,      // the fire kit, short of fogueira_lenha
        FiresOff,      // the fire kit with fogueira_lenha = 0
        NeedsFire,     // MountRefusal::NeedsFire (the pot, no fire of ours near)
        NeedsTent,     // MountRefusal::NeedsTent (a field station, no tent near)
        StationLimit,  // MountRefusal::StationLimit (D351: the tent near holds no more)
        StationNotInTent // MountRefusal::StationNotInTent (D351: not in that size)
    };

    const char* ToString(WheelBlock block);

    struct WheelSlice
    {
        std::uint32_t kit_local = 0;
        const CampCatalogEntry* entry = nullptr;
        int count = 0;   // the same kit summed over everyone who carries it
        int holders = 0; // how many of the group carry it
        bool player_has = false;
        WheelBlock block = WheelBlock::None;
        // A tent kit that goes up with no campfire (short of the firewood a
        // lit fire takes, D240): still a slice to choose; the wheel says it.
        bool no_fire = false;
        int firewood_needed = 0;
        int firewood_carried = 0;
        // Conserto rodada 10 A: what the slice mounts (D327, D328) - the kit
        // whole, the tent alone, or a campfire from firewood (kit_local 0,
        // entry null). fire_kept: a fire of ours near stands for the camp one.
        MountOption option = MountOption::Full;
        bool fire_kept = false;
        // Fase 12 F (D351): the stations the slice's tent has room for, and
        // how many carried station kits stay packed for it (-1: no tent).
        int station_limit = -1;
        int stations_left_out = 0;

        bool Available() const { return block == WheelBlock::None; }
    };

    // The slices, in catalog order: one per camp kit some holder of
    // `group.kits` carries (count > 0). `group` is the request the mount
    // gathers (kits, firewood, interior, camp_nearby, fire_nearby); its
    // chosen_kit is ignored - each slice is planned with its own.
    std::vector<WheelSlice> BuildWheel(const MountRequest& group, const MapperParams& params);

    // The request a slice's choice plans with: `group` with the slice's kit
    // as the kit used. The same request UseKit gathers for the inventory.
    MountRequest WheelRequest(const MountRequest& group, std::uint32_t kit_local,
        MountOption option = MountOption::Full);

    // The line under a slice: why it is greyed, or what it will not have.
    // Empty for an available slice with nothing to say.
    std::string WheelReason(const WheelSlice& slice);
    std::string WheelSliceLabel(const WheelSlice& slice);

    // Conserto rodada 10 C (D348): the campfire kit is no longer sold nor
    // made, and the wheel builds the campfire from firewood. A kit already
    // in the pack is given back as what its recipe cost.
    struct CampfireKitRefund
    {
        int firewood = 0;
        int leather_strips = 0;
    };
    CampfireKitRefund RefundCampfireKits(int kits);

    // The slice under a point, from the wheel's center (screen pixels, y
    // down). Slice 0 is centered at the top and they go clockwise. Inside
    // `inner_radius` (the hub) or past `outer_radius`: -1, no slice.
    int WheelSliceAt(float dx, float dy, int slices, float inner_radius, float outer_radius);

    // The angle (radians, from the top, clockwise) at the middle of slice
    // `index` of `slices`.
    float WheelSliceAngle(int index, int slices);

    // Conserto rodada 9 A (D308): the powers ring, outside the kits. Each
    // power has its own place - top, right, bottom, left - whatever kits are
    // carried; a power the player does not hold is drawn grey, never moved.
    enum class WheelPower
    {
        PackUp,        // Pack Up Camp (LW_PowerBreakCamp)
        ReadElements,  // Read the Elements (THERM_POWER)
        SurvivalSkill, // the Survival skill menu (Longwinter_CSF.esp)
        CampingSkill   // the Camping skill menu
    };
    inline constexpr int kWheelPowers = 4;

    const char* ToString(WheelPower power);
    const char* WheelPowerLabel(WheelPower power);
    // The power at a ring place, 0..kWheelPowers-1 clockwise from the top.
    WheelPower WheelPowerOf(int place);
    // The ring place under (dx, dy) between the two radii, or -1.
    int WheelPowerAt(float dx, float dy, float inner_radius, float outer_radius);
}