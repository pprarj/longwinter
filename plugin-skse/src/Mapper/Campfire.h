#pragma once

// Campfire.h
// Longwinter - Mapper (Fase 12 etapa A)
//
// The campfire of its own (D238-D241), pure: what the state of a fire does
// with the game hours, what its menu offers, the firewood it takes and from
// whom, which tracked slot a new fire takes, and which fire a cooking pot goes
// on. The runtime keeps the state in GLOBs (D071: no co-save) and only
// executes what comes back. No engine header.
//
// A fire is unlit or lit. Lit, it burns `fogueira_queima_horas` game hours and
// goes out by itself; unlit and left alone, it goes after `fogueira_some_dias`
// game days. One number per fire carries both clocks: when it was lit (lit)
// or since when it has been out (unlit).

#include "Mapper/MapperParams.h"

#include <optional>
#include <vector>

namespace Longwinter::Mapper
{
    // Firewood one member of the group carries. holder 0 is the player.
    struct FirewoodHolding
    {
        int holder = 0;
        int count = 0;
    };

    // The sum of what the group carries; negative counts are zero.
    int FirewoodCarried(const std::vector<FirewoodHolding>& held);

    // `need` pieces taken from the group, the player first, then the
    // followers in holder order. Empty when `need` <= 0 or the group carries
    // less than `need`: nothing is taken in part.
    std::vector<FirewoodHolding> TakeFirewood(const std::vector<FirewoodHolding>& held, int need);

    // D239: the firewood to build a fire (fogueira_lenha) and to light it
    // (fogueira_lenha_acender), each rounded up; 0 for junk or negative.
    int CampfireBuildFirewood(const MapperParams& params);
    int CampfireLightFirewood(const MapperParams& params);

    struct CampfireState
    {
        bool lit = false;
        // Game hours: when it was lit (lit), or since when it has been out.
        float since_hours = 0.0f;
    };

    enum class CampfireEvent
    {
        None,
        BurnedOut,
        Expired
    };

    const char* ToString(CampfireEvent event);

    // One step of the clock at `now_hours`. A lit fire whose burn ran out goes
    // out AT the end of the burn, not at `now`, so a long wait or sleep that
    // passes both deadlines reports both (burned_out and expired). Zero hours
    // means never: a fire with burn 0 never goes out, one with days 0 never
    // goes. A clock that is not finite changes nothing.
    struct CampfireStep
    {
        CampfireState state;
        bool burned_out = false;
        bool expired = false;
    };

    CampfireStep StepCampfire(const CampfireState& state, float now_hours, const MapperParams& params);

    // Game hours left before the next event: the burn of a lit fire, the time
    // to go of an unlit one. Negative when it never comes.
    float CampfireHoursLeft(const CampfireState& state, float now_hours, const MapperParams& params);

    // The menu of a fire (D239): an unlit fire offers Light / Take apart /
    // Leave; a lit one Put out / Take apart / Leave. Out of range is Leave.
    enum class CampfireChoice
    {
        Light,
        Douse,
        TakeApart,
        TakePot, // Fase 12 D (D273): the cooking pot back off the fire
        Leave
    };

    const char* ToString(CampfireChoice choice);
    CampfireChoice CampfireChoiceFromButton(bool lit, int button);
    // D273: with a cooking pot on the fire the box has a third button, Take
    // the pot, before Leave. Without one it is the two-argument menu.
    CampfireChoice CampfireChoiceFromButton(bool lit, int button, bool has_pot);

    // The tracked slots (D238). A new fire takes the first free slot; with
    // none free, the one out the longest (unlit, oldest `since`); with every
    // slot lit, the one lit the longest. `evicts` says the slot held a fire.
    struct CampfireSlotView
    {
        bool used = false;
        bool lit = false;
        float since_hours = 0.0f;
    };

    struct CampfireSlotPick
    {
        int index = -1;
        bool evicts = false;
    };

    CampfireSlotPick PickCampfireSlot(const std::vector<CampfireSlotView>& slots);

    // A fire of ours near the player: world point (game units), angle, and
    // distance from the player (game units).
    struct NearbyFire
    {
        float x = 0.0f;
        float y = 0.0f;
        float angle_z = 0.0f;
        float distance_units = 0.0f;
        float z = 0.0f;
    };

    // D241: the fire the cooking pot goes on - the nearest one, lit or not,
    // within `fogueira_panela_raio_metros` of the player. None beyond it.
    std::optional<NearbyFire> FireForPot(const std::vector<NearbyFire>& fires, const MapperParams& params);
}
