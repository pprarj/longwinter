#include "Mapper/ActorRoster.h"

namespace Longwinter::Mapper
{
    RosterEntry& ActorRoster::Touch(std::uint32_t actor_id, ActorTier tier, std::uint64_t tick)
    {
        RosterEntry& entry = _entries[actor_id]; // a new entry starts neutral
        entry.tier = tier;
        entry.last_seen_tick = tick;
        return entry;
    }

    int ActorRoster::NpcCount() const
    {
        int count = 0;
        for (const auto& [id, entry] : _entries) {
            count += entry.tier == ActorTier::Npc ? 1 : 0;
        }
        return count;
    }

    RosterEntry* ActorRoster::Admit(std::uint32_t actor_id, ActorTier tier, std::uint64_t tick, int npc_cap)
    {
        const bool known = _entries.contains(actor_id);
        if (!known && tier == ActorTier::Npc && NpcCount() >= npc_cap) {
            return nullptr;
        }
        return &Touch(actor_id, tier, tick);
    }

    RosterEntry* ActorRoster::Find(std::uint32_t actor_id)
    {
        const auto it = _entries.find(actor_id);
        return it != _entries.end() ? &it->second : nullptr;
    }

    void ActorRoster::Defer(std::uint32_t actor_id, std::uint64_t tick)
    {
        if (RosterEntry* entry = Find(actor_id)) {
            entry->last_seen_tick = tick;
        }
    }

    bool ActorRoster::Leave(std::uint32_t actor_id, const RemoveFn& remove)
    {
        const auto it = _entries.find(actor_id);
        if (it == _entries.end()) {
            return true;
        }
        bool all_landed = true;
        for (std::size_t i = 0; i < kLedgerSlots; ++i) {
            Apply::ModifierLedger& ledger = it->second.ledgers[i];
            const float delta = -ledger.Applied();
            if (delta == 0.0f) {
                continue;
            }
            // The ledger is emptied only once the actor took the delta.
            if (remove && remove(actor_id, i, delta)) {
                ledger.Zero();
            } else {
                all_landed = false;
            }
        }
        if (all_landed) {
            _entries.erase(it);
        }
        return all_landed;
    }

    void ActorRoster::Sweep(std::uint64_t tick, const RemoveFn& remove)
    {
        std::vector<std::uint32_t> leaving;
        for (const auto& [id, entry] : _entries) {
            if (entry.last_seen_tick != tick && entry.tier != ActorTier::Follower) {
                leaving.push_back(id);
            }
        }
        for (const std::uint32_t id : leaving) {
            Leave(id, remove);
        }
    }

    void ActorRoster::LeaveAll(const RemoveFn& remove)
    {
        std::vector<std::uint32_t> ids;
        ids.reserve(_entries.size());
        for (const auto& [id, entry] : _entries) {
            ids.push_back(id);
        }
        for (const std::uint32_t id : ids) {
            Leave(id, remove);
        }
    }
}
