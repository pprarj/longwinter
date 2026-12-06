// IntroMemory.cpp
// Longwinter - Apply (pure, conserto rodada 10 C, D343). See IntroMemory.h.

#include "Apply/IntroMemory.h"

#include <charconv>
#include <cstdio>

namespace Longwinter::Apply
{
    namespace
    {
        constexpr std::uint32_t kAllEvents = (1u << kIntroEventCount) - 1u;

        std::string_view Trim(std::string_view s)
        {
            while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) {
                s.remove_prefix(1);
            }
            while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) {
                s.remove_suffix(1);
            }
            return s;
        }

        bool ReadHex(std::string_view s, std::uint64_t& out)
        {
            if (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
                s.remove_prefix(2);
            }
            if (s.empty() || s.size() > 16) {
                return false;
            }
            std::uint64_t v = 0;
            const auto r = std::from_chars(s.data(), s.data() + s.size(), v, 16);
            if (r.ec != std::errc{} || r.ptr != s.data() + s.size()) {
                return false;
            }
            out = v;
            return true;
        }
    }

    std::uint64_t ComposeGameId(std::uint32_t high, std::uint32_t low)
    {
        return (static_cast<std::uint64_t>(high & kGameIdHalfMask) << 24) | (low & kGameIdHalfMask);
    }

    std::uint32_t GameIdHigh(std::uint64_t id) { return static_cast<std::uint32_t>((id >> 24) & kGameIdHalfMask); }
    std::uint32_t GameIdLow(std::uint64_t id) { return static_cast<std::uint32_t>(id & kGameIdHalfMask); }

    std::uint64_t NewGameId(std::uint64_t random)
    {
        const std::uint64_t id = random & (kGameIdMask & ~kLegacyGameIdBit);
        return id != 0 ? id : 1;
    }

    std::uint64_t LegacyGameId(std::string_view player_name)
    {
        // FNV-1a, 64 bits, folded to 47 and marked.
        std::uint64_t h = 1469598103934665603ull;
        for (const char c : player_name) {
            h ^= static_cast<unsigned char>(c);
            h *= 1099511628211ull;
        }
        h ^= h >> 47;
        return (h & (kGameIdMask & ~kLegacyGameIdBit)) | kLegacyGameIdBit;
    }

    bool IsLegacyGameId(std::uint64_t id) { return (id & kLegacyGameIdBit) != 0; }

    IntroMemory ParseIntroMemory(std::string_view text)
    {
        IntroMemory m;
        while (!text.empty()) {
            const auto nl = text.find('\n');
            std::string_view line = Trim(text.substr(0, nl));
            text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
            if (line.empty() || line.front() == '#' || line.front() == ';') {
                continue;
            }
            if (line.rfind("refused=", 0) == 0) {
                const auto v = Trim(line.substr(8));
                m.refused = v == "1" || v == "true";
                continue;
            }
            if (line.rfind("game=", 0) != 0) {
                continue;
            }
            const auto sp = line.find(' ');
            if (sp == std::string_view::npos) {
                continue;
            }
            const auto rest = Trim(line.substr(sp + 1));
            if (rest.rfind("seen=", 0) != 0) {
                continue;
            }
            std::uint64_t id = 0;
            std::uint64_t bits = 0;
            if (!ReadHex(Trim(line.substr(5, sp - 5)), id) || !ReadHex(Trim(rest.substr(5)), bits)) {
                continue;
            }
            id &= kGameIdMask;
            if (id == 0) {
                continue;
            }
            m.seen[id] |= static_cast<std::uint32_t>(bits) & kAllEvents;
        }
        return m;
    }

    std::string SerializeIntroMemory(const IntroMemory& memory)
    {
        std::string out =
            "# Longwinter: the first-run messages each game has seen, and whether the player\n"
            "# turned them off for good. Outside the save on purpose. Deleting it brings the\n"
            "# messages back only in games whose saves never had them.\n";
        out += memory.refused ? "refused=1\n" : "refused=0\n";
        char buf[64];
        for (const auto& [id, bits] : memory.seen) {
            std::snprintf(buf, sizeof(buf), "game=%012llX seen=0x%03X\n", static_cast<unsigned long long>(id & kGameIdMask),
                static_cast<unsigned>(bits & kAllEvents));
            out += buf;
        }
        return out;
    }

    std::uint32_t IntroBit(IntroEvent event)
    {
        const auto i = static_cast<std::size_t>(event);
        return i < kIntroEventCount ? (1u << i) : 0u;
    }

    std::uint32_t SeenBits(const IntroMemory& memory, std::uint64_t game_id)
    {
        if (game_id == 0) {
            return 0;
        }
        const auto it = memory.seen.find(game_id & kGameIdMask);
        return it == memory.seen.end() ? 0u : it->second;
    }

    bool MarkSeenBits(IntroMemory& memory, std::uint64_t game_id, std::uint32_t bits)
    {
        bits &= kAllEvents;
        game_id &= kGameIdMask;
        if (game_id == 0 || bits == 0) {
            return false;
        }
        auto& slot = memory.seen[game_id];
        const std::uint32_t before = slot;
        slot |= bits;
        return slot != before;
    }

    bool MarkSeen(IntroMemory& memory, std::uint64_t game_id, IntroEvent event)
    {
        return MarkSeenBits(memory, game_id, IntroBit(event));
    }

    bool ForgetSeen(IntroMemory& memory, std::uint64_t game_id)
    {
        const auto it = memory.seen.find(game_id & kGameIdMask);
        if (it == memory.seen.end()) {
            return false;
        }
        const std::uint32_t before = it->second;
        it->second &= IntroBit(IntroEvent::Book);
        return it->second != before;
    }

    std::array<bool, kIntroEventCount> MergeSeen(std::uint32_t file_bits, const std::array<bool, kIntroEventCount>& save_flags)
    {
        std::array<bool, kIntroEventCount> out{};
        for (std::size_t i = 0; i < kIntroEventCount; ++i) {
            out[i] = save_flags[i] || (file_bits & (1u << i)) != 0;
        }
        return out;
    }

    std::uint32_t BitsOf(const std::array<bool, kIntroEventCount>& flags)
    {
        std::uint32_t bits = 0;
        for (std::size_t i = 0; i < kIntroEventCount; ++i) {
            bits |= flags[i] ? (1u << i) : 0u;
        }
        return bits;
    }
}
