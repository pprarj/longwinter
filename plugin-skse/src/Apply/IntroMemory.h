#pragma once

// IntroMemory.h
// Longwinter - Apply (pure, conserto rodada 10 C, D343)
//
// The first run shows once per GAME, not once per save. A game gets an id
// when it starts (two GLOBs in the save carry it, 24 bits each); what each
// game has seen lives in a file of the player's, outside the save, so a
// save from before a message, loaded again, does not show it twice. The
// same file holds the refusal: a player who says "don't show these again"
// sees none of them in any game until it is turned back on. Nothing here
// touches the game or the disk: the runtime reads and writes the text.

#include "Apply/Intro.h"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>

namespace Longwinter::Apply
{
    inline constexpr std::uint32_t kGameIdHalfMask = 0xFFFFFFu;          // what a GLOB float holds exactly
    inline constexpr std::uint64_t kGameIdMask = 0xFFFFFFFFFFFFull;      // 48 bits
    inline constexpr std::uint64_t kLegacyGameIdBit = 0x800000000000ull; // bit 47: an id made for an old save

    struct IntroMemory
    {
        bool refused = false;
        // game id -> one bit per IntroEvent seen in that game.
        std::map<std::uint64_t, std::uint32_t> seen;

        bool operator==(const IntroMemory&) const = default;
    };

    // The id from the two GLOB halves (high, low); 0 is "no id yet".
    std::uint64_t ComposeGameId(std::uint32_t high, std::uint32_t low);
    std::uint32_t GameIdHigh(std::uint64_t id);
    std::uint32_t GameIdLow(std::uint64_t id);

    // A new game's id from a random number: 47 bits, never 0.
    std::uint64_t NewGameId(std::uint64_t random);

    // An old save carries no id: one is made from the character's name, with
    // bit 47 set so it never meets a new game's. Two old games of one name
    // share it, and that is the price of a save that never had an id.
    std::uint64_t LegacyGameId(std::string_view player_name);
    bool IsLegacyGameId(std::uint64_t id);

    // The file: a comment, "refused=0|1", then "game=<12 hex> seen=0x<hex>"
    // per game. A line that does not read is skipped, never fatal.
    IntroMemory ParseIntroMemory(std::string_view text);
    std::string SerializeIntroMemory(const IntroMemory& memory);

    std::uint32_t IntroBit(IntroEvent event);
    std::uint32_t SeenBits(const IntroMemory& memory, std::uint64_t game_id);
    // True when it changed the memory.
    bool MarkSeen(IntroMemory& memory, std::uint64_t game_id, IntroEvent event);
    bool MarkSeenBits(IntroMemory& memory, std::uint64_t game_id, std::uint32_t bits);
    // "Show again in this game": every message but the book (it is an item
    // already in the pack; another copy has its own button).
    bool ForgetSeen(IntroMemory& memory, std::uint64_t game_id);

    // An event counts as shown when the file says so or the save's own flag
    // (D317) does - a file deleted by hand does not bring the messages back
    // into a game that already had them.
    std::array<bool, kIntroEventCount> MergeSeen(std::uint32_t file_bits, const std::array<bool, kIntroEventCount>& save_flags);
    std::uint32_t BitsOf(const std::array<bool, kIntroEventCount>& flags);
}
