#include "Runtime/Rescue.h"

#include "Apply/Faint.h"

#include "Mapper/Body.h"
#include "Mapper/MapperParams.h"
#include "Runtime/Camp.h"
#include "Runtime/Config.h"
#include "Runtime/Consequences.h"
#include "Runtime/Hud.h"
#include "Runtime/Intro.h"
#include "Runtime/Npcs.h"
#include "Runtime/Reader.h"

#include "Mapper/CampPluginIds.inc"

#include <array>
#include <cmath>
#include <format>
#include <limits>
#include <random>
#include <string_view>
#include <vector>

namespace Longwinter::Runtime::Rescue
{
    namespace
    {
        using Apply::FaintOutcome;
        using Apply::FaintSide;

        // D162: the fall, the black and the fade back come from the ini
        // (Apply::FaintTimesOf). The body goes down by animation, stays down
        // through the black and the fade, and gets up once the screen is
        // back; this long is the get-up given before the controls return.
        constexpr float kRiseSeconds = 2.5f;
        // D162: the idles, all Skyrim.esm, from 0_Master.hkx, no conditions
        // (read 2026-11-04). D199: the knock-out no longer makes the fall -
        // it read as a crouch in game (2026-11-16); the fall is a short
        // ragdoll, and the knock-out is the pose the fade back opens on.
        // The knock-out is the one the vanilla
        // knocked-out-and-carried scenes play on the player (Dawnguard's
        // temple, the Dark Brotherhood's abduction), and Frostfall's rescue
        // does the same; the get-up is its pair.
        constexpr RE::FormID kIdleKnockOut = 0x000D17FB; // TG05_KnockOut
        constexpr RE::FormID kIdleGetUp = 0x000D17FA;    // TG05_GetUp
        constexpr RE::FormID kIdleStop = 0x0010D9EE;     // IdleStop_Loose
        // The move happens shortly after the screen is black.
        constexpr float kWorkDelaySeconds = 0.5f;
        // A move that never arrives (a cell that does not load) gives up.
        constexpr float kArrivalTimeoutSeconds = 30.0f;
        // The follower's fire goes once the player is this far from it.
        constexpr float kFireCleanupMeters = 150.0f;
        // The water probe: rings around the player, this far apart, this
        // many directions per ring.
        constexpr float kWaterRingMeters = 4.0f;
        constexpr int kWaterDirections = 16;
        constexpr float kWaterDepthUnits = 10.0f;

        constexpr RE::FormID kGold = 0x0000000F;

        constexpr std::array<std::string_view, 5> kSettlementTypes{ "LocTypeCity", "LocTypeTown", "LocTypeSettlement",
            "LocTypeHabitation", "LocTypeHabitationHasInn" };

        // D210: a habitable interior of a settlement - one cell per location
        // under it (an inn, a house, a temple), filtered by keyword at the
        // faint, so the .ini lists apply without a reload.
        struct Interior
        {
            RE::TESObjectCELL* cell = nullptr;
            RE::BGSLocation* location = nullptr;
            bool inn = false;
        };

        struct Settlement
        {
            RE::BGSLocation* location = nullptr;
            std::vector<Interior> interiors;
            RE::BGSLocation* hold = nullptr; // D216: up the chain, the location with LocTypeHold
        };

        enum class Phase
        {
            Idle,
            Falling, // the knock-out plays, the screen still on
            Black,   // the hours, the robbery, the move
            Waking,  // the fade back from black, the body still down
            Rising   // the get-up, the controls still locked
        };

        enum class DestKind
        {
            None,   // wakes where the player fell
            Cell,   // CenterOnCell (an inn's interior)
            Ref,    // MoveTo a reference (a settlement marker, an exit door)
            Point   // SetPosition in the loaded area (shore, shade)
        };

        struct Destination
        {
            DestKind kind = DestKind::None;
            RE::TESObjectCELL* cell = nullptr;
            RE::ObjectRefHandle ref;
            bool has_point = false;
            RE::NiPoint3 point;
            std::string text = "in place";
        };

        struct State
        {
            std::vector<Settlement> settlements;
            int inns = 0;

            Phase phase = Phase::Idle;
            float clock = 0.0f;
            float black_seconds = 0.0f;
            float fall_seconds = 3.0f;
            float fade_in_seconds = 3.0f;
            float black_start = 2.75f; // D199
            bool lying = false; // the knock-out was taken: the body is down by animation
            bool fell = false;  // D199: the ragdoll fall was asked for
            // D315: the animated fall - 0 none, 1 waiting for the ACK, 2 playing.
            int collapse = 0;
            float collapse_ack_at = 0.0f;
            unsigned collapse_done = 0;
            float ragdoll_black_start = 2.75f; // the black of the fall it falls back to
            bool pose_logged = false; // D199: the mid-fall pose probe
            Apply::FaintDecision decision;
            Destination dest;
            std::vector<RE::ActorHandle> followers; // standing, near: they go along
            bool work_done = false;
            bool work_queued = false;
            bool controls_off = false;
            int gold_taken = 0;

            bool arrival_pending = false;
            float arrival_clock = 0.0f;

            bool wake_pending = false;
            bool fire_confirmed = false;
            float wake_body = 0.0f;
            float wake_wetness = 0.0f;

            RE::ObjectRefHandle fire;

            std::string last_order;
            bool order_primed = false;

            std::mt19937 rng{ std::random_device{}() };
        };

        State& S()
        {
            static State state;
            return state;
        }

        float Units(float meters)
        {
            return meters * Mapper::kUnitsPerMeter;
        }

        float Meters(float units)
        {
            return units / Mapper::kUnitsPerMeter;
        }

        float Distance2D(const RE::NiPoint3& a, const RE::NiPoint3& b)
        {
            const float dx = a.x - b.x;
            const float dy = a.y - b.y;
            return std::sqrt(dx * dx + dy * dy);
        }

        bool HasKeyword(const RE::BGSLocation* location, std::string_view keyword)
        {
            return location && location->HasKeywordString(keyword);
        }

        bool IsSettlement(const RE::BGSLocation* location)
        {
            for (const auto type : kSettlementTypes) {
                if (HasKeyword(location, type)) {
                    return true;
                }
            }
            return false;
        }

        // The settlement a location belongs to: itself or the first mother
        // that is one.
        RE::BGSLocation* SettlementOf(RE::BGSLocation* location)
        {
            int guard = 0;
            for (RE::BGSLocation* l = location; l && guard < 16; l = l->parentLoc, ++guard) {
                if (IsSettlement(l)) {
                    return l;
                }
            }
            return nullptr;
        }

        // D216: the hold a location belongs to - itself or the first mother
        // with LocTypeHold (measured on the nine vanilla holds and Solstheim).
        RE::BGSLocation* HoldOf(RE::BGSLocation* location)
        {
            int guard = 0;
            for (RE::BGSLocation* l = location; l && guard < 16; l = l->parentLoc, ++guard) {
                if (HasKeyword(l, "LocTypeHold")) {
                    return l;
                }
            }
            return nullptr;
        }

        Settlement* Find(RE::BGSLocation* location)
        {
            for (auto& s : S().settlements) {
                if (s.location == location) {
                    return &s;
                }
            }
            return nullptr;
        }

        RE::NiPointer<RE::TESObjectREFR> MarkerOf(const RE::BGSLocation* location)
        {
            return location ? location->worldLocMarker.get() : RE::NiPointer<RE::TESObjectREFR>{};
        }

        // Where the player is on the map: the player in the open; inside, the
        // marker of the first location up the chain that has one outside.
        bool MapOrigin(RE::PlayerCharacter* player, RE::NiPoint3& at, RE::TESWorldSpace*& world)
        {
            RE::TESObjectCELL* cell = player->GetParentCell();
            if (cell && cell->IsExteriorCell()) {
                at = player->GetPosition();
                world = player->GetWorldspace();
                return world != nullptr;
            }
            int guard = 0;
            for (RE::BGSLocation* l = player->GetCurrentLocation(); l && guard < 16; l = l->parentLoc, ++guard) {
                const auto marker = MarkerOf(l);
                if (marker && marker->GetWorldspace()) {
                    at = marker->GetPosition();
                    world = marker->GetWorldspace();
                    return true;
                }
            }
            return false;
        }

        struct SettlementHit
        {
            Settlement* settlement = nullptr; // D210: the one drawn
            float distance_m = -1.0f;         // the NEAREST open one: the chance reads this
            float picked_m = -1.0f;           // the drawn one
            int closed_skipped = 0; // D185: settlements passed over as closed
            int hold_skipped = 0;   // D216: open settlements of another hold
            const Interior* interior = nullptr; // D210: the interior drawn, or none (the marker)
        };

        // D185: the places closed to the player until they join, resolved
        // from [Desmaio] sLugaresFechados at each faint (joining changes it,
        // and a faint is rare).
        struct ClosedRule
        {
            RE::BGSLocation* place = nullptr;
            RE::BGSKeyword* place_keyword = nullptr; // D193: every settlement carrying it
            RE::TESFaction* faction = nullptr;
            RE::TESQuest* quest = nullptr;
            RE::TESRace* race = nullptr; // D193
            int stage = -1;
        };

        std::vector<ClosedRule> ClosedRules()
        {
            std::vector<ClosedRule> rules;
            auto* handler = RE::TESDataHandler::GetSingleton();
            if (!handler) {
                return rules;
            }
            const Apply::ClosedPlaceList list = Apply::ParseClosedPlaces(Config::Get().Consequences().resgate_lugares_fechados);
            for (const auto& entry : list.places) {
                ClosedRule rule;
                rule.place = handler->LookupForm<RE::BGSLocation>(entry.place.local_id, entry.place.plugin);
                if (!rule.place) {
                    rule.place_keyword = handler->LookupForm<RE::BGSKeyword>(entry.place.local_id, entry.place.plugin);
                }
                bool key_ok = !entry.has_key; // D193: no key = closed, no exception
                if (entry.has_key) {
                    rule.faction = handler->LookupForm<RE::TESFaction>(entry.key.local_id, entry.key.plugin);
                    if (!rule.faction) {
                        rule.quest = handler->LookupForm<RE::TESQuest>(entry.key.local_id, entry.key.plugin);
                    }
                    if (!rule.faction && !rule.quest) {
                        rule.race = handler->LookupForm<RE::TESRace>(entry.key.local_id, entry.key.plugin);
                    }
                    key_ok = rule.faction || rule.quest || rule.race;
                }
                rule.stage = entry.stage;
                const bool place_ok = rule.place || rule.place_keyword;
                if (place_ok && key_ok) {
                    rules.push_back(rule);
                } else {
                    // A plugin not in the load order lands here too: its place
                    // does not exist, so the rule has nothing to close.
                    spdlog::info("RESCUE closed place {}|{:06X}>{}|{:06X} not resolved (place={:d} key={:d}) - ignored.", entry.place.plugin,
                        entry.place.local_id, entry.has_key ? entry.key.plugin : std::string("-"), entry.key.local_id, place_ok, key_ok);
                }
            }
            return rules;
        }

        bool RuleNames(const ClosedRule& rule, const RE::BGSLocation* location)
        {
            if (rule.place) {
                return rule.place == location;
            }
            return rule.place_keyword && location && location->HasKeyword(rule.place_keyword);
        }

        // Closed = some rule names the place and none of its keys opens it.
        bool IsClosedTo(RE::PlayerCharacter* player, const RE::BGSLocation* location, const std::vector<ClosedRule>& rules)
        {
            bool named = false;
            for (const auto& rule : rules) {
                if (!RuleNames(rule, location)) {
                    continue;
                }
                named = true;
                if (rule.faction && player->IsInFaction(rule.faction)) {
                    return false;
                }
                if (rule.quest && rule.quest->GetCurrentStageID() >= static_cast<std::uint16_t>((std::max)(0, rule.stage))) {
                    return false;
                }
                if (rule.race && player->GetRace() == rule.race) {
                    return false;
                }
            }
            return named;
        }

        std::string NameOf(const RE::BGSLocation* location)
        {
            const char* name = location ? location->GetName() : nullptr;
            return name ? std::string(name) : std::string{};
        }

        bool HasAnyKeyword(const RE::BGSLocation* location, const std::vector<std::string>& keywords)
        {
            for (const auto& keyword : keywords) {
                if (HasKeyword(location, keyword)) {
                    return true;
                }
            }
            return false;
        }

        // D210: closed anywhere from the interior's own location up to its
        // settlement - a closed hall inside an open town stays out.
        bool ChainClosed(RE::PlayerCharacter* player, RE::BGSLocation* from, const RE::BGSLocation* settlement,
            const std::vector<ClosedRule>& rules)
        {
            int guard = 0;
            for (RE::BGSLocation* l = from; l && guard < 16; l = l->parentLoc, ++guard) {
                if (IsClosedTo(player, l, rules)) {
                    return true;
                }
                if (l == settlement) {
                    break;
                }
            }
            return false;
        }

        // D210: inside the drawn settlement, an interior among the habitable
        // ones: a keyword of sInterioresResgate, none of sInterioresFora,
        // nothing closed on its chain; the inn weighs fPesoEstalagem, the
        // rest 1. None: the settlement's marker.
        const Interior* DrawInterior(RE::PlayerCharacter* player, const Settlement& settlement, const std::vector<ClosedRule>& closed,
            const Apply::ConsequenceParams& params)
        {
            const std::vector<std::string> wanted = Apply::SplitKeywordList(params.resgate_interiores);
            const std::vector<std::string> left_out = Apply::SplitKeywordList(params.resgate_interiores_fora);
            std::vector<const Interior*> pool;
            std::vector<float> weights;
            int out_keyword = 0;
            int out_closed = 0;
            std::string list;
            // D347: the keywords that decide, read once per interior.
            std::vector<std::string> asked = wanted;
            asked.insert(asked.end(), left_out.begin(), left_out.end());
            asked.emplace_back("LocTypeInn");
            asked.emplace_back("LocTypeTemple");
            std::string left_list;
            for (const auto& interior : settlement.interiors) {
                std::vector<std::string> present;
                for (const auto& k : asked) {
                    if (HasKeyword(interior.location, k)) {
                        present.push_back(k);
                    }
                }
                const float weight = Apply::RescueInteriorWeight(present, wanted, left_out, params);
                if (!(weight > 0.0f)) {
                    ++out_keyword;
                    if (!left_list.empty()) {
                        left_list += "; ";
                    }
                    left_list += std::format("{:08X} '{}'", interior.cell->GetFormID(), NameOf(interior.location));
                    continue;
                }
                if (ChainClosed(player, interior.location, settlement.location, closed)) {
                    ++out_closed;
                    continue;
                }
                pool.push_back(&interior);
                weights.push_back(weight);
                if (!list.empty()) {
                    list += "; ";
                }
                list += std::format("{:08X} '{}' inn={:d} w={:.2f}", interior.cell->GetFormID(), NameOf(interior.location), interior.inn, weight);
            }
            if (pool.empty()) {
                spdlog::info("RESCUE interior settlement='{}' indexed={} candidates=0 left_out={} closed={} left=[{}] picked=marker",
                    NameOf(settlement.location), settlement.interiors.size(), out_keyword, out_closed, left_list);
                return nullptr;
            }
            std::uniform_real_distribution<float> u(0.0f, 1.0f);
            const float roll = u(S().rng);
            const std::size_t pick = Apply::PickWeighted(weights, roll);
            const Interior* chosen = pool[pick < pool.size() ? pick : 0];
            spdlog::info("RESCUE interior settlement='{}' indexed={} candidates={} left_out={} closed={} left=[{}] [{}] roll={:.3f} picked={:08X} '{}' inn={:d}",
                NameOf(settlement.location), settlement.interiors.size(), pool.size(), out_keyword, out_closed, left_list, list, roll,
                chosen->cell->GetFormID(), NameOf(chosen->location), chosen->inn);
            return chosen;
        }

        // D210: the settlement is drawn among the nearest open ones (Apply::
        // RescueCandidates), the nearer the likelier; inside one already,
        // it is the only candidate. The chance keeps the nearest distance.
        SettlementHit DrawSettlement(RE::PlayerCharacter* player)
        {
            SettlementHit hit;
            const auto& params = Config::Get().Consequences();
            const std::vector<ClosedRule> closed = ClosedRules();
            std::vector<Settlement*> found;
            std::vector<float> distances;
            bool own_settlement = false;
            // Inside a settlement already: distance zero - unless it is closed
            // to the player (D185), and then the nearest open ones serve.
            if (RE::BGSLocation* own = SettlementOf(player->GetCurrentLocation())) {
                if (Settlement* s = Find(own)) {
                    if (!IsClosedTo(player, own, closed)) {
                        found.push_back(s);
                        distances.push_back(0.0f);
                        own_settlement = true;
                    }
                }
            }
            if (!own_settlement) {
                RE::NiPoint3 at;
                RE::TESWorldSpace* world = nullptr;
                if (!MapOrigin(player, at, world)) {
                    spdlog::info("RESCUE draw settlements=0 reason=no-map-origin");
                    return hit;
                }
                for (auto& s : S().settlements) {
                    const auto marker = MarkerOf(s.location);
                    if (!marker || marker->GetWorldspace() != world) {
                        continue;
                    }
                    if (IsClosedTo(player, s.location, closed)) {
                        ++hit.closed_skipped;
                        continue;
                    }
                    found.push_back(&s);
                    distances.push_back(Meters(Distance2D(at, marker->GetPosition())));
                }
            }
            if (found.empty()) {
                spdlog::info("RESCUE draw settlements=0 closed_skipped={}", hit.closed_skipped);
                return hit;
            }
            // The chance reads the nearest open settlement, of any hold.
            float nearest_any = distances.front();
            for (const float d : distances) {
                nearest_any = (std::min)(nearest_any, d);
            }
            // D216: the draw stays in the hold the player fell in. The hold
            // comes from the player's location; in the wild (most exterior
            // cells carry no location) from the nearest open settlement's.
            // Unknown: every open settlement, as before.
            RE::BGSLocation* hold = HoldOf(player->GetCurrentLocation());
            const char* hold_from = hold ? "location" : "-";
            if (!own_settlement) {
                if (!hold) {
                    std::size_t nearest = 0;
                    for (std::size_t i = 1; i < distances.size(); ++i) {
                        if (distances[i] < distances[nearest]) {
                            nearest = i;
                        }
                    }
                    hold = found[nearest]->hold;
                    hold_from = hold ? "nearest" : "-";
                }
                std::vector<std::uint32_t> holds;
                holds.reserve(found.size());
                for (const Settlement* s : found) {
                    holds.push_back(s->hold ? s->hold->GetFormID() : 0u);
                }
                const std::vector<std::size_t> keep = Apply::SameHold(holds, hold ? hold->GetFormID() : 0u);
                hit.hold_skipped = static_cast<int>(found.size() - keep.size());
                std::vector<Settlement*> kept_found;
                std::vector<float> kept_distances;
                for (const std::size_t i : keep) {
                    kept_found.push_back(found[i]);
                    kept_distances.push_back(distances[i]);
                }
                found.swap(kept_found);
                distances.swap(kept_distances);
            }
            const std::vector<std::size_t> candidates = Apply::RescueCandidates(distances, params);
            if (candidates.empty()) {
                return hit;
            }
            const float local_cutoff = distances[candidates.front()] + Apply::kRescueNeighbourhoodMeters;
            for (std::size_t i = 0; i < distances.size(); ++i) {
                if (i != candidates.front() && distances[i] > local_cutoff) {
                    spdlog::info("RESCUE destination omitted reason=neighbourhood settlement='{}' d={:.1f} local_cutoff={:.1f}",
                        NameOf(found[i]->location), distances[i], local_cutoff);
                }
            }
            std::vector<float> weights;
            std::string list;
            for (const std::size_t i : candidates) {
                const float weight = Apply::RescueSettlementWeight(distances[i], params.resgate_sorteio_escala_m);
                weights.push_back(weight);
                if (!list.empty()) {
                    list += "; ";
                }
                list += std::format("'{}' d={:.0f} w={:.3f}", NameOf(found[i]->location), distances[i], weight);
            }
            std::uniform_real_distribution<float> u(0.0f, 1.0f);
            const float roll = u(S().rng);
            const std::size_t pick = Apply::PickWeighted(weights, roll);
            const std::size_t chosen = candidates[pick < candidates.size() ? pick : 0];
            hit.settlement = found[chosen];
            hit.distance_m = own_settlement ? distances[candidates.front()] : nearest_any;
            hit.picked_m = distances[chosen];
            spdlog::info("RESCUE draw own={:d} hold='{}' hold_from={} hold_skipped={} open={} closed_skipped={} radius_m={:.0f} max={} scale_m={:.0f} candidates={} [{}] roll={:.3f} picked='{}' d={:.0f} nearest_m={:.0f}",
                own_settlement, hold ? NameOf(hold) : std::string{}, hold_from, hit.hold_skipped, found.size(), hit.closed_skipped,
                params.resgate_sorteio_raio_m, params.resgate_sorteio_quantos,
                params.resgate_sorteio_escala_m, candidates.size(), list, roll, NameOf(hit.settlement->location), hit.picked_m, hit.distance_m);
            hit.interior = DrawInterior(player, *hit.settlement, closed, params);
            return hit;
        }

        // The road: a placed piece whose model is a road mesh (Apply::IsRoadModel).
        float NearestRoad(RE::PlayerCharacter* player, float reach_m)
        {
            auto* tes = RE::TES::GetSingleton();
            if (!tes || reach_m <= 0.0f) {
                return -1.0f;
            }
            const RE::NiPoint3 at = player->GetPosition();
            float best = (std::numeric_limits<float>::max)();
            tes->ForEachReferenceInRange(player, Units(reach_m), [&](RE::TESObjectREFR* ref) {
                RE::TESBoundObject* base = ref ? ref->GetBaseObject() : nullptr;
                if (!base || !base->Is(RE::FormType::Static)) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const auto* model = base->As<RE::TESModel>();
                const char* path = model ? model->GetModel() : nullptr;
                if (path && Apply::IsRoadModel(path)) {
                    best = (std::min)(best, Distance2D(at, ref->GetPosition()));
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
            return best == (std::numeric_limits<float>::max)() ? -1.0f : Meters(best);
        }

        // The shade: the nearest tree. The spot is at its foot, on the side
        // facing the player.
        float NearestShade(RE::PlayerCharacter* player, float reach_m, RE::NiPoint3& spot)
        {
            auto* tes = RE::TES::GetSingleton();
            if (!tes || reach_m <= 0.0f) {
                return -1.0f;
            }
            const RE::NiPoint3 at = player->GetPosition();
            float best = (std::numeric_limits<float>::max)();
            RE::NiPoint3 tree;
            tes->ForEachReferenceInRange(player, Units(reach_m), [&](RE::TESObjectREFR* ref) {
                RE::TESBoundObject* base = ref ? ref->GetBaseObject() : nullptr;
                if (base && base->Is(RE::FormType::Tree) && !ref->IsDisabled()) {
                    const float d = Distance2D(at, ref->GetPosition());
                    if (d < best) {
                        best = d;
                        tree = ref->GetPosition();
                    }
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
            if (best == (std::numeric_limits<float>::max)()) {
                return -1.0f;
            }
            const float len = (std::max)(best, 1.0f);
            const float off = (std::min)(Units(1.5f), len);
            spot = tree;
            spot.x += (at.x - tree.x) / len * off;
            spot.y += (at.y - tree.y) / len * off;
            float h = 0.0f;
            if (tes->GetLandHeight(spot, h) && std::isfinite(h)) {
                spot.z = h;
            }
            return Meters(best);
        }

        // Water: rings around the player; a point is water when the cell's
        // water stands above the land there. The shore is the last dry point
        // walking back toward the player.
        float NearestShore(RE::PlayerCharacter* player, float reach_m, RE::NiPoint3& shore)
        {
            auto* tes = RE::TES::GetSingleton();
            if (!tes || reach_m <= 0.0f) {
                return -1.0f;
            }
            const RE::NiPoint3 at = player->GetPosition();
            const auto wet = [tes](const RE::NiPoint3& p, float& land, float& water) {
                RE::TESObjectCELL* cell = tes->GetCell(p);
                if (!cell || !tes->GetLandHeight(p, land) || !std::isfinite(land)) {
                    return false;
                }
                if (!cell->GetWaterHeight(p, water) || !std::isfinite(water)) {
                    return false;
                }
                return water > land + kWaterDepthUnits;
            };
            for (float r = kWaterRingMeters; r <= reach_m + 0.01f; r += kWaterRingMeters) {
                for (int k = 0; k < kWaterDirections; ++k) {
                    const float a = 6.2831853f * static_cast<float>(k) / static_cast<float>(kWaterDirections);
                    const float dx = std::cos(a);
                    const float dy = std::sin(a);
                    RE::NiPoint3 p{ at.x + dx * Units(r), at.y + dy * Units(r), at.z };
                    float land = 0.0f;
                    float water = 0.0f;
                    if (!wet(p, land, water)) {
                        continue;
                    }
                    // Back toward the player, one meter at a time, to dry land.
                    for (float back = r - 1.0f; back >= 0.0f; back -= 1.0f) {
                        RE::NiPoint3 q{ at.x + dx * Units(back), at.y + dy * Units(back), at.z };
                        float l = 0.0f;
                        float w = 0.0f;
                        if (!wet(q, l, w)) {
                            if (tes->GetLandHeight(q, l) && std::isfinite(l)) {
                                q.z = l;
                            }
                            shore = q;
                            return back;
                        }
                    }
                    shore = at; // the player already lies at the edge
                    return 0.0f;
                }
            }
            return -1.0f;
        }

        // D234: the nearest dry point from a faint in water - rings out from
        // the player until the land stands above the water there.
        float NearestDry(RE::PlayerCharacter* player, float reach_m, RE::NiPoint3& dry)
        {
            auto* tes = RE::TES::GetSingleton();
            if (!tes || reach_m <= 0.0f) {
                return -1.0f;
            }
            const RE::NiPoint3 at = player->GetPosition();
            for (float r = kWaterRingMeters; r <= reach_m + 0.01f; r += kWaterRingMeters) {
                for (int k = 0; k < kWaterDirections; ++k) {
                    const float a = 6.2831853f * static_cast<float>(k) / static_cast<float>(kWaterDirections);
                    const RE::NiPoint3 p{ at.x + std::cos(a) * Units(r), at.y + std::sin(a) * Units(r), at.z };
                    RE::TESObjectCELL* cell = tes->GetCell(p);
                    float land = 0.0f;
                    if (!cell || !tes->GetLandHeight(p, land) || !std::isfinite(land)) {
                        continue;
                    }
                    float water = 0.0f;
                    const bool has_water = cell->GetWaterHeight(p, water) && std::isfinite(water);
                    if (has_water && land < water + kWaterDepthUnits) {
                        continue;
                    }
                    dry = RE::NiPoint3{ p.x, p.y, land };
                    return r;
                }
            }
            return -1.0f;
        }

        // The exit: a door in this cell whose other side is outside. The
        // spot is where using that door would put the player.
        float NearestExit(RE::PlayerCharacter* player, float reach_m, Destination& dest)
        {
            RE::TESObjectCELL* cell = player->GetParentCell();
            if (!cell || !cell->IsInteriorCell()) {
                return -1.0f;
            }
            const RE::NiPoint3 at = player->GetPosition();
            float best = (std::numeric_limits<float>::max)();
            cell->ForEachReference([&](RE::TESObjectREFR* ref) {
                RE::TESBoundObject* base = ref ? ref->GetBaseObject() : nullptr;
                if (!base || !base->Is(RE::FormType::Door)) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const auto* teleport = ref->extraList.GetByType<RE::ExtraTeleport>();
                if (!teleport || !teleport->teleportData) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const auto linked = teleport->teleportData->linkedDoor.get();
                RE::TESObjectCELL* other = linked ? linked->GetParentCell() : nullptr;
                if (!other || !other->IsExteriorCell()) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const float d = Distance2D(at, ref->GetPosition());
                if (d < best) {
                    best = d;
                    dest.kind = DestKind::Ref;
                    dest.ref = linked->CreateRefHandle();
                    dest.has_point = true;
                    dest.point = teleport->teleportData->position;
                    dest.text = std::format("exit door {:08X} -> {:08X}", ref->GetFormID(), linked->GetFormID());
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
            if (best == (std::numeric_limits<float>::max)()) {
                return -1.0f;
            }
            (void)reach_m; // the reach is the Apply's call; the reader only measures
            return Meters(best);
        }

        // D215: inside an inhabited interior, the spot farthest from the
        // heat. The spots are where the cell's doors put a player coming in
        // (the arrival point stored on the other side of each door); the one
        // whose nearest heat source is farthest wins (Apply::CoolestSpot).
        float CoolestSpotInside(RE::PlayerCharacter* player, Destination& dest, float& heat_m)
        {
            heat_m = -1.0f;
            RE::TESObjectCELL* cell = player->GetParentCell();
            if (!cell || !cell->IsInteriorCell()) {
                return -1.0f;
            }
            const std::vector<RE::NiPoint3> heat = Reader::Get().HeatPositionsInCell(cell);
            std::vector<RE::NiPoint3> spots;
            std::vector<RE::FormID> doors;
            cell->ForEachReference([&](RE::TESObjectREFR* ref) {
                RE::TESBoundObject* base = ref ? ref->GetBaseObject() : nullptr;
                if (!base || !base->Is(RE::FormType::Door)) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const auto* teleport = ref->extraList.GetByType<RE::ExtraTeleport>();
                if (!teleport || !teleport->teleportData) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const auto linked = teleport->teleportData->linkedDoor.get();
                const auto* back = linked ? linked->extraList.GetByType<RE::ExtraTeleport>() : nullptr;
                if (!back || !back->teleportData) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                spots.push_back(back->teleportData->position);
                doors.push_back(ref->GetFormID());
                return RE::BSContainer::ForEachResult::kContinue;
            });
            std::vector<float> nearest_heat;
            for (const auto& spot : spots) {
                float best = -1.0f;
                for (const auto& h : heat) {
                    const float d = Meters(spot.GetDistance(h));
                    if (best < 0.0f || d < best) {
                        best = d;
                    }
                }
                nearest_heat.push_back(best);
            }
            const std::size_t pick = Apply::CoolestSpot(nearest_heat);
            if (pick >= spots.size()) {
                spdlog::info("RESCUE cool spot none doors=0 heat={}", heat.size());
                return -1.0f;
            }
            heat_m = nearest_heat[pick];
            dest.kind = DestKind::Point;
            dest.has_point = true;
            dest.point = spots[pick];
            dest.text = std::format("inside, by door {:08X}, {:.1f} m from the nearest fire", doors[pick], heat_m);
            spdlog::info("RESCUE cool spot doors={} heat={} picked={:08X} heat_m={:.1f}", spots.size(), heat.size(), doors[pick], heat_m);
            return Meters(Distance2D(player->GetPosition(), spots[pick]));
        }

        struct FollowerRead
        {
            bool standing = false;
            bool down = false;
            std::vector<RE::ActorHandle> nearby;
        };

        FollowerRead ReadFollowers(RE::PlayerCharacter* player, float reach_m)
        {
            FollowerRead out;
            auto* lists = RE::ProcessLists::GetSingleton();
            if (!lists) {
                return out;
            }
            const RE::NiPoint3 at = player->GetPosition();
            const float reach = Units(reach_m);
            lists->ForEachHighActor([&](RE::Actor* actor) {
                if (!actor || actor == player || !actor->IsPlayerTeammate() || actor->IsDead() || !actor->Is3DLoaded()) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                if (actor->GetParentCell() != player->GetParentCell() || Distance2D(at, actor->GetPosition()) > reach) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                if (Npcs::IsColdDown(actor)) {
                    out.down = true;
                } else {
                    out.standing = true;
                    out.nearby.push_back(actor->GetHandle());
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
            return out;
        }

        RE::ControlMap::UEFlag LockedControls()
        {
            using F = RE::ControlMap::UEFlag;
            const auto bits = static_cast<std::uint32_t>(F::kMovement) | static_cast<std::uint32_t>(F::kLooking)
                            | static_cast<std::uint32_t>(F::kActivate) | static_cast<std::uint32_t>(F::kFighting)
                            | static_cast<std::uint32_t>(F::kSneaking) | static_cast<std::uint32_t>(F::kJumping)
                            | static_cast<std::uint32_t>(F::kPOVSwitch) | static_cast<std::uint32_t>(F::kMainFour);
            return static_cast<F>(bits);
        }

        void SetControls(bool enabled)
        {
            auto& s = S();
            if (auto* map = RE::ControlMap::GetSingleton()) {
                if (!enabled && !s.controls_off) {
                    map->ToggleControls(LockedControls(), false, false);
                    s.controls_off = true;
                } else if (enabled && s.controls_off) {
                    map->ToggleControls(LockedControls(), true, false);
                    s.controls_off = false;
                }
            }
        }

        class NoAnswer final : public RE::BSScript::IStackCallbackFunctor
        {
        public:
            void operator()(RE::BSScript::Variable) override {}
            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
        };

        // D162: why the body cannot go down by animation now, or null.
        const char* NoAnimation(RE::PlayerCharacter* player)
        {
            RE::AIProcess* process = player->GetActorRuntimeData().currentProcess;
            const RE::ActorState* state = player->AsActorState();
            if (!process || !state) {
                return "noactor";
            }
            if (player->IsDead()) {
                return "dead";
            }
            if (player->IsOnMount()) {
                return "mounted";
            }
            if (state->IsSwimming()) {
                return "swimming";
            }
            if (state->IsSitting()) {
                return "sitting";
            }
            if (player->IsInKillMove()) {
                return "killmove";
            }
            if (const RE::TESRace* race = player->GetRace()) {
                const char* id = race->GetFormEditorID();
                if (Mapper::MapForm(id ? id : "", false) != Engine::Thermal::ActorForm::None) {
                    return "transformed";
                }
            }
            return nullptr;
        }

        bool PlayIdle(RE::PlayerCharacter* player, RE::FormID id, const char* what)
        {
            RE::AIProcess* process = player->GetActorRuntimeData().currentProcess;
            auto* idle = RE::TESForm::LookupByID<RE::TESIdleForm>(id);
            if (!process || !idle) {
                spdlog::info("RESCUE idle {} id={:08X} ok=0 skip={}", what, id, idle ? "noprocess" : "noform");
                return false;
            }
            // true means the request was taken, not that the pose showed -
            // that is for the eye (TESTPLAN).
            const bool ok = process->PlayIdle(player, idle, nullptr);
            spdlog::info("RESCUE idle {} id={:08X} ok={:d}", what, id, ok);
            return ok;
        }

        // D199 probe: where the body is - the knock state, the ragdoll flag,
        // and the head node's height above the actor's feet (standing ~120
        // units, crouched well under that, lying near the ground).
        void LogPose(RE::PlayerCharacter* player, const char* when)
        {
            const RE::ActorState* state = player->AsActorState();
            const int knock = state ? static_cast<int>(state->GetKnockState()) : -1;
            float head = -1.0f;
            if (RE::NiAVObject* root = player->Get3D(false)) {
                if (RE::NiAVObject* node = root->GetObjectByName(RE::BSFixedString("NPC Head [Head]"))) {
                    head = node->world.translate.z - player->GetPosition().z;
                }
            }
            spdlog::info("RESCUE pose when={} knock={} ragdoll={:d} head_above_feet={:.1f}", when, knock,
                player->IsInRagdollState(), head);
        }

        // D199: the fall is a short ragdoll (KnockExplosion, the push of
        // [Consequencias] fDesmaioEmpurrao): the body goes to the ground.
        // Where the body cannot fall (mounted, swimming...), only the fade.
        // D315: the records of the animated fall, resolved once.
        struct CollapseForms
        {
            bool resolved = false;
            RE::TESGlobal* selector = nullptr;
            RE::EffectSetting* ack = nullptr;
            RE::BGSSoundDescriptorForm* sound = nullptr;
        };

        CollapseForms& Collapse()
        {
            static CollapseForms f;
            if (!f.resolved) {
                f.resolved = true;
                if (auto* handler = RE::TESDataHandler::GetSingleton()) {
                    f.selector = handler->LookupForm<RE::TESGlobal>(LW_COLLAPSE_SELECTOR, LW_CORE_PLUGIN_NAME);
                    f.ack = handler->LookupForm<RE::EffectSetting>(LW_COLLAPSE_ACK_EFFECT, LW_CORE_PLUGIN_NAME);
                    f.sound = handler->LookupForm<RE::BGSSoundDescriptorForm>(LW_COLLAPSE_SOUND, LW_CORE_PLUGIN_NAME);
                }
                spdlog::info("RESCUE collapse forms selector={:d} ack={:d} sound={:d}", f.selector != nullptr, f.ack != nullptr,
                    f.sound != nullptr);
            }
            return f;
        }

        void SetSelector(float value)
        {
            if (RE::TESGlobal* selector = Collapse().selector) {
                selector->value = value;
            }
        }

        void Fall(RE::PlayerCharacter* player);

        // D315: asks the OAR clip. true = asked; the ACK is awaited.
        bool StartCollapse(RE::PlayerCharacter* player)
        {
            auto& s = S();
            const auto& params = Config::Get().Consequences();
            s.collapse = 0;
            if (!params.resgate_queda_animada) {
                spdlog::info("RESCUE collapse ok=0 skip=off");
                return false;
            }
            if (const char* skip = NoAnimation(player)) {
                spdlog::info("RESCUE collapse ok=0 skip={}", skip);
                return false;
            }
            const auto& f = Collapse();
            if (!f.selector || !f.ack) {
                spdlog::info("RESCUE collapse ok=0 skip=noform");
                return false;
            }
            SetSelector(1.0f);
            const bool sent = player->NotifyAnimationGraph("IdleCowering");
            if (!sent) {
                SetSelector(0.0f);
                spdlog::info("RESCUE collapse asked event=IdleCowering sent=0 fallback=ragdoll");
                return false;
            }
            s.collapse = 1;
            s.collapse_done = 0;
            s.collapse_ack_at = 0.0f;
            spdlog::info("RESCUE collapse asked event=IdleCowering sent={:d} wait={:.1f}s", sent, params.resgate_queda_ack_espera);
            return true;
        }

        void PlayCollapseSound(RE::PlayerCharacter* player, const char* which, float volume, float at)
        {
            RE::BGSSoundDescriptorForm* sound = Collapse().sound;
            auto* audio = RE::BSAudioManager::GetSingleton();
            bool ok = false;
            if (sound && audio) {
                RE::BSSoundHandle handle;
                if (audio->GetSoundHandle(handle, sound)) {
                    handle.SetVolume(volume);
                    handle.SetObjectToFollow(player->Get3D());
                    ok = handle.Play();
                }
            }
            spdlog::info("RESCUE collapse sound={} volume={:.2f} at={:.2f} ok={:d}", which, volume, at, ok);
        }

        // D315: the clip is over - the selector off, the graph back to default.
        void EndCollapse(RE::PlayerCharacter* player, const char* why)
        {
            auto& s = S();
            if (s.collapse == 0) {
                return;
            }
            s.collapse = 0;
            SetSelector(0.0f);
            const bool ok = player && player->NotifyAnimationGraph("IdleForceDefaultState");
            spdlog::info("RESCUE collapse end why={} exit=IdleForceDefaultState ok={:d}", why, ok);
        }

        // D315: per frame while falling - the ACK, the two sounds, the black.
        void CollapseFrame(RE::PlayerCharacter* player)
        {
            auto& s = S();
            const auto& params = Config::Get().Consequences();
            if (s.collapse == 1) {
                RE::MagicTarget* target = player->AsMagicTarget();
                if (target && Collapse().ack && target->HasMagicEffect(Collapse().ack)) {
                    s.collapse = 2;
                    s.collapse_ack_at = s.clock;
                    spdlog::info("RESCUE collapse ack=1 after={:.2f}", s.clock);
                } else if (s.clock > (std::max)(0.0f, params.resgate_queda_ack_espera)) {
                    s.collapse = 0;
                    SetSelector(0.0f);
                    spdlog::info("RESCUE collapse ack=0 waited={:.2f} fallback=ragdoll", s.clock);
                    Fall(player);
                    s.clock = 0.0f;
                    s.black_start = s.ragdoll_black_start;
                }
                return;
            }
            if (s.collapse != 2) {
                return;
            }
            const float since = s.clock - s.collapse_ack_at;
            const Apply::CollapseStep step = Apply::CollapseCues(since, s.collapse_done, params);
            if (step.fire & Apply::kCollapseKnees) {
                PlayCollapseSound(player, "knees", params.resgate_queda_volume_joelhos, since);
            }
            if (step.fire & Apply::kCollapseBody) {
                PlayCollapseSound(player, "body", params.resgate_queda_volume_corpo, since);
            }
            if (step.late) {
                spdlog::info("RESCUE collapse sound dropped late={} at={:.2f}", step.late, since);
            }
            if (step.fire & Apply::kCollapseBlack) {
                s.black_start = s.clock;
            }
            s.collapse_done |= step.fire | step.late;
        }

        void Fall(RE::PlayerCharacter* player)
        {
            auto& s = S();
            s.fell = false;
            if (const char* skip = NoAnimation(player)) {
                spdlog::info("RESCUE fall ok=0 skip={} (fade only)", skip);
                return;
            }
            RE::AIProcess* process = player->GetActorRuntimeData().currentProcess;
            const float push = Config::Get().Consequences().desmaio_empurrao;
            process->KnockExplosion(player, player->GetPosition(), std::isfinite(push) ? push : 0.0f);
            s.fell = true;
            spdlog::info("RESCUE fall kind=ragdoll ok=1 push={:.2f}", std::isfinite(push) ? push : 0.0f);
        }

        // The body goes down by animation, or not at all. Where the
        // animation cannot play, only the fade.
        void LieDown(RE::PlayerCharacter* player, const char* when)
        {
            auto& s = S();
            if (const char* skip = NoAnimation(player)) {
                spdlog::info("RESCUE lie {} ok=0 skip={} (fade only)", when, skip);
                s.lying = false;
                return;
            }
            s.lying = PlayIdle(player, kIdleKnockOut, when) || s.lying;
        }

        void GetUp(RE::PlayerCharacter* player)
        {
            auto& s = S();
            if (!s.lying) {
                return;
            }
            s.lying = false;
            if (!PlayIdle(player, kIdleGetUp, "getup")) {
                PlayIdle(player, kIdleStop, "stop");
            }
        }

        // Game.FadeOutGame(false, true, hold, fade): black at once, held for
        // `hold` seconds, then back in `fade`.
        void HoldBlack(float hold)
        {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm) {
                spdlog::warn("RESCUE black skipped: no VM");
                return;
            }
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback = RE::make_smart<NoAnswer>();
            const float fade = S().fade_in_seconds;
            auto* args = RE::MakeFunctionArguments(false, true, static_cast<float>(hold), static_cast<float>(fade));
            const bool queued = vm->DispatchStaticCall("Game", "FadeOutGame", args, callback);
            spdlog::info("RESCUE black hold={:.1f}s fade={:.1f}s queued={:d}", hold, fade, queued);
        }

        // D260: first person - the game's own fade to black over `seconds`,
        // in place of the fall the camera cannot see.
        void FadeToBlack(float seconds)
        {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm) {
                spdlog::warn("RESCUE blackout skipped: no VM");
                return;
            }
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback = RE::make_smart<NoAnswer>();
            auto* args = RE::MakeFunctionArguments(true, true, 0.0f, static_cast<float>(seconds));
            const bool queued = vm->DispatchStaticCall("Game", "FadeOutGame", args, callback);
            spdlog::info("RESCUE blackout fade={:.1f}s queued={:d}", seconds, queued);
        }

        // The clock moves: hour of the day and the days passed together. The
        // engine rolls the day over an hour past 24 (inferred, T-item).
        void AdvanceHours(float hours)
        {
            auto* calendar = RE::Calendar::GetSingleton();
            if (!calendar || !calendar->gameHour || !calendar->gameDaysPassed || !(hours > 0.0f)) {
                spdlog::warn("RESCUE hours skipped hours={:.2f} calendar={:d}", hours, calendar != nullptr);
                return;
            }
            const float before_hour = calendar->gameHour->value;
            const float before_days = calendar->gameDaysPassed->value;
            calendar->gameHour->value += hours;
            calendar->gameDaysPassed->value += hours / 24.0f;
            spdlog::info("RESCUE hours +{:.2f} hour {:.2f} -> {:.2f} days_passed {:.4f} -> {:.4f}", hours, before_hour,
                calendar->gameHour->value, before_days, calendar->gameDaysPassed->value);
        }

        int Rob(RE::PlayerCharacter* player, float fraction)
        {
            auto* gold = RE::TESForm::LookupByID<RE::TESBoundObject>(kGold);
            if (!gold || !(fraction > 0.0f)) {
                return 0;
            }
            const std::int32_t have = player->GetItemCount(gold);
            const auto take = static_cast<std::int32_t>(std::floor(static_cast<float>(have) * fraction));
            if (take > 0) {
                player->RemoveItem(gold, take, RE::ITEM_REMOVE_REASON::kSteal, nullptr, nullptr);
            }
            spdlog::info("RESCUE robbed gold_before={} fraction={:.3f} taken={}", have, fraction, take);
            return take > 0 ? take : 0;
        }

        void RemoveFire(const char* reason)
        {
            auto& handle = S().fire;
            if (const auto fire = handle.get()) {
                spdlog::info("RESCUE fire removed ref={:08X} reason={}", fire->GetFormID(), reason);
                fire->Disable();
                fire->SetDelete(true);
            }
            handle = {};
        }

        void LightFire(RE::PlayerCharacter* player)
        {
            auto& s = S();
            auto* base = RE::TESForm::LookupByID<RE::TESBoundObject>(Camp::CampfireBase());
            if (!base) {
                spdlog::warn("RESCUE fire skipped: no campfire base");
                return;
            }
            auto* tes = RE::TES::GetSingleton();
            const auto* cell = player->GetParentCell();
            if (!tes || !cell || !cell->IsAttached() || cell->IsInteriorCell()) {
                spdlog::info("RESCUE fire skipped: exterior destination not attached");
                return;
            }
            const RE::NiPoint3 origin = player->GetPosition();
            const float heading = player->GetAngleZ();
            for (const float radius_m : { 1.5f, 2.2f, 3.0f }) {
                for (int i = 0; i < 8; ++i) {
                    const float angle = heading + static_cast<float>(i) * 0.78539816f;
                    RE::NiPoint3 at = origin + RE::NiPoint3(std::sin(angle) * Units(radius_m), std::cos(angle) * Units(radius_m), 0.0f);
                    if (tes->GetCell(at) != cell) {
                        spdlog::info("RESCUE fire candidate refused reason=cell at=({:.1f},{:.1f})", at.x, at.y);
                        continue;
                    }
                    const auto ground = Camp::RescueFireSupport(player, at);
                    if (!ground) {
                        continue;
                    }
                    at.z = *ground;
                    const auto fire = player->PlaceObjectAtMe(base, false);
                    if (!fire) {
                        spdlog::warn("RESCUE fire place failed at=({:.1f},{:.1f},{:.1f})", at.x, at.y, at.z);
                        return;
                    }
                    RemoveFire("replaced");
                    fire->SetPosition(at);
                    fire->SetAngle(RE::NiPoint3(0.0f, 0.0f, heading));
                    fire->Update3DPosition(true);
                    s.fire = fire->CreateRefHandle();
                    s.fire_confirmed = static_cast<bool>(s.fire.get());
                    spdlog::info("RESCUE fire placed ref={:08X} at=({:.1f},{:.1f},{:.1f}) distance_m={:.2f} ground={:.1f}",
                        fire->GetFormID(), at.x, at.y, at.z, origin.GetDistance(at) / Units(1.0f), *ground);
                    return;
                }
            }
            spdlog::warn("RESCUE fire skipped: no firm dry ground near destination");
        }

        void BringFollowers(RE::PlayerCharacter* player)
        {
            auto& s = S();
            int moved = 0;
            for (const auto& handle : s.followers) {
                if (const auto actor = handle.get()) {
                    actor->MoveTo(player);
                    ++moved;
                }
            }
            spdlog::info("RESCUE followers moved={}", moved);
        }

        void Arrive(RE::PlayerCharacter* player)
        {
            auto& s = S();
            if (s.dest.has_point) {
                player->SetPosition(s.dest.point, true);
            }
            if (s.decision.outcome == FaintOutcome::Seguidor) {
                LightFire(player);
            }
            if (s.decision.follower_goes) {
                BringFollowers(player);
            }
            if (s.lying) {
                LieDown(player, "arrived");
            }
            const RE::NiPoint3 at = player->GetPosition();
            const RE::TESObjectCELL* cell = player->GetParentCell();
            spdlog::info("RESCUE arrived cell={:08X} at=({:.1f},{:.1f},{:.1f})", cell ? cell->GetFormID() : 0, at.x, at.y, at.z);
            // A load screen may have cut the fade: black again for what is left.
            const float left = s.black_seconds - s.clock;
            if (left > 0.5f) {
                HoldBlack(left);
            }
        }

        void DoWork(RE::PlayerCharacter* player)
        {
            auto& s = S();
            const Apply::FaintDecision& d = s.decision;
            AdvanceHours(d.hours);
            if (d.outcome == FaintOutcome::Roubado) {
                s.gold_taken = Rob(player, d.gold_fraction);
            }
            s.wake_pending = true;
            s.fire_confirmed = false;
            s.wake_body = d.body_temp;
            s.wake_wetness = d.wetness;
            switch (s.dest.kind) {
            case DestKind::Cell:
                if (s.dest.cell) {
                    const bool ok = player->CenterOnCell(s.dest.cell);
                    spdlog::info("RESCUE move kind=cell cell={:08X} ok={:d}", s.dest.cell->GetFormID(), ok);
                    s.arrival_pending = ok;
                }
                break;
            case DestKind::Ref:
                if (const auto ref = s.dest.ref.get()) {
                    player->MoveTo(ref.get());
                    spdlog::info("RESCUE move kind=ref ref={:08X}", ref->GetFormID());
                    s.arrival_pending = true;
                }
                break;
            case DestKind::Point:
                player->SetPosition(s.dest.point, true);
                spdlog::info("RESCUE move kind=point at=({:.1f},{:.1f},{:.1f})", s.dest.point.x, s.dest.point.y, s.dest.point.z);
                s.arrival_pending = true;
                break;
            case DestKind::None:
                spdlog::info("RESCUE move kind=none");
                if (d.outcome == FaintOutcome::Seguidor) {
                    LightFire(player);
                }
                break;
            }
            s.arrival_clock = 0.0f;
        }

        bool Arrived(RE::PlayerCharacter* player)
        {
            auto& s = S();
            RE::TESObjectCELL* cell = player->GetParentCell();
            if (!cell || !cell->IsAttached()) {
                return false;
            }
            if (s.dest.kind == DestKind::Cell) {
                return cell == s.dest.cell;
            }
            if (s.dest.kind == DestKind::Ref) {
                const auto ref = s.dest.ref.get();
                return ref && ref->GetParentCell() && player->GetWorldspace() == ref->GetWorldspace()
                    && Distance2D(player->GetPosition(), ref->GetPosition()) < Units(50.0f);
            }
            return true;
        }

        // The black is over: the fade back starts, the body still down. The
        // faint is held from here, so the fade and the get-up never faint.
        void StartWaking()
        {
            auto& s = S();
            const auto& params = Config::Get().Consequences();
            Consequences::HoldFaint(params.resgate_intervalo_apos_acordar_segundos);
            // D199: the fade back opens on the body down, and the get-up
            // follows - the ragdoll got up on its own in the black.
            if (s.fell && !s.lying) {
                if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                    LieDown(player, "wake");
                }
            }
            s.phase = Phase::Waking;
            s.clock = 0.0f;
            spdlog::info("RESCUE waking fade={:.1f}s lying={:d} hold_faint={:.0f}s", s.fade_in_seconds, s.lying,
                params.resgate_intervalo_apos_acordar_segundos);
        }

        // The screen is back: say what happened, and get up.
        void Wake(RE::PlayerCharacter* player)
        {
            auto& s = S();
            const auto& params = Config::Get().Consequences();
            const auto fire = s.fire.get();
            const bool fire_confirmed = s.fire_confirmed && fire && !fire->IsDisabled() && !fire->IsMarkedForDeletion();
            const std::string message = Apply::FaintWakeText(s.decision, s.gold_taken, fire_confirmed);
            if (params.resgate_caixa_ao_acordar) {
                RE::DebugMessageBox(message.c_str());
            } else {
                RE::SendHUDMessage::ShowHUDMessage(message.c_str());
            }
            Intro::Note(Apply::IntroEvent::Faint, "wake"); // Fase 18: shows once the box is closed
            const bool was_lying = s.lying;
            GetUp(player);
            const RE::NiPoint3 at = player->GetPosition();
            spdlog::info("RESCUE wake outcome={} side={} hours={:.2f} gold_taken={} moved={:d} body={:.2f} wet={:.3f} dest='{}' at=({:.1f},{:.1f},{:.1f}) box={:d} getup={:d} fire={:08X} msg='{}'",
                Apply::ToString(s.decision.outcome), Apply::ToString(s.decision.side), s.decision.hours, s.gold_taken,
                s.dest.kind != DestKind::None, s.decision.body_temp, s.decision.wetness, s.dest.text, at.x, at.y, at.z,
                params.resgate_caixa_ao_acordar, was_lying, fire_confirmed ? fire->GetFormID() : 0, message);
            s.phase = Phase::Rising;
            Runtime::Hud::SetBlackout(false);
            s.clock = 0.0f;
        }

        void Finish()
        {
            auto& s = S();
            SetControls(true);
            spdlog::info("RESCUE done controls=on");
            s.phase = Phase::Idle;
            Runtime::Hud::SetBlackout(false);
        }

        Destination DestinationFor(const Apply::FaintDecision& d, const SettlementHit& settlement, const RE::NiPoint3& shore,
            const RE::NiPoint3& shade, const Destination& exit, const Destination& inside, const RE::NiPoint3& dry)
        {
            Destination dest;
            switch (d.outcome) {
            case FaintOutcome::Aldeia:
                if (settlement.settlement) {
                    const char* name = settlement.settlement->location->GetName();
                    if (settlement.interior) {
                        dest.kind = DestKind::Cell;
                        dest.cell = settlement.interior->cell;
                        dest.text = std::format("{} cell {:08X} '{}' of '{}'", settlement.interior->inn ? "inn" : "interior", dest.cell->GetFormID(),
                            NameOf(settlement.interior->location), name ? name : "");
                    } else if (const auto marker = MarkerOf(settlement.settlement->location)) {
                        dest.kind = DestKind::Ref;
                        dest.ref = marker->CreateRefHandle();
                        dest.text = std::format("marker {:08X} of '{}'", marker->GetFormID(), name ? name : "");
                    }
                }
                break;
            case FaintOutcome::Agua:
                if (shore.x != 0.0f || shore.y != 0.0f) {
                    dest.kind = DestKind::Point;
                    dest.has_point = true;
                    dest.point = shore;
                    dest.text = "shore";
                }
                break;
            case FaintOutcome::Sombra:
                if (shade.x != 0.0f || shade.y != 0.0f) {
                    dest.kind = DestKind::Point;
                    dest.has_point = true;
                    dest.point = shade;
                    dest.text = "tree shade";
                }
                break;
            case FaintOutcome::Saida:
                dest = exit;
                break;
            case FaintOutcome::Dentro:
                dest = inside;
                break;
            default:
                break;
            }
            if (d.moves && dest.kind == DestKind::None) {
                dest.text = "none found - stays in place";
            }
            if (d.outcome == FaintOutcome::Seguidor) {
                dest.text = "in place, with the follower";
            }
            // D234: out of the water, whatever the outcome said.
            if (d.to_dry) {
                dest.kind = DestKind::Point;
                dest.has_point = true;
                dest.point = dry;
                dest.text = "dry ground";
            }
            return dest;
        }

        Apply::FaintRolls Draw()
        {
            auto& rng = S().rng;
            std::uniform_real_distribution<float> u(0.0f, 1.0f);
            Apply::FaintRolls r;
            r.rescue = u(rng);
            r.who = u(rng);
            r.robbery = u(rng);
            r.death = u(rng);
            r.hours = u(rng);
            r.gold = u(rng);
            return r;
        }
    }

    void Initialize()
    {
        auto& s = S();
        s.settlements.clear();
        s.inns = 0;
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler) {
            spdlog::error("RESCUE index: no TESDataHandler - the cold rescue has no settlements.");
            return;
        }
        for (RE::BGSLocation* location : handler->GetFormArray<RE::BGSLocation>()) {
            if (location && IsSettlement(location)) {
                s.settlements.push_back({ location, {}, HoldOf(location) });
            }
        }
        // D210: the interiors of each settlement - an interior cell whose
        // location sits under that settlement (not the settlement itself).
        // One cell per location: the first one found serves.
        std::size_t interiors = 0;
        for (std::uint32_t i = 0; i < handler->interiorCells.size(); ++i) {
            RE::TESObjectCELL* cell = handler->interiorCells[i];
            RE::BGSLocation* location = cell ? cell->GetLocation() : nullptr;
            if (!location) {
                continue;
            }
            Settlement* settlement = Find(SettlementOf(location->parentLoc));
            if (!settlement || settlement->location == location) {
                continue;
            }
            bool seen = false;
            for (const auto& interior : settlement->interiors) {
                if (interior.location == location) {
                    seen = true;
                    break;
                }
            }
            if (seen) {
                continue;
            }
            const bool inn = HasKeyword(location, "LocTypeInn");
            settlement->interiors.push_back({ cell, location, inn });
            ++interiors;
        }
        int markers = 0;
        int with_inn = 0;
        for (const auto& settlement : s.settlements) {
            markers += MarkerOf(settlement.location) ? 1 : 0;
            for (const auto& interior : settlement.interiors) {
                if (interior.inn) {
                    ++with_inn;
                    break;
                }
            }
        }
        s.inns = with_inn;
        spdlog::info("RESCUE index settlements={} with_marker={} with_inn={} interiors={}", s.settlements.size(), markers, s.inns, interiors);
    }

    void Reset(const char* reason)
    {
        auto& s = S();
        if (s.phase != Phase::Idle) {
            spdlog::info("RESCUE abort reason={} phase={}", reason, static_cast<int>(s.phase));
        }
        s.phase = Phase::Idle;
        Runtime::Hud::SetBlackout(false);
        s.arrival_pending = false;
        s.wake_pending = false;
        s.lying = false;
        s.fell = false;
        // D315: a save made mid-fall keeps the selector at 1 - never on load.
        EndCollapse(RE::PlayerCharacter::GetSingleton(), reason);
        SetSelector(0.0f);
        s.followers.clear();
        RemoveFire(reason);
        s.order_primed = false;
        // A save made mid-sequence never stores the lock (the lock is the
        // ControlMap's), but give the controls back on every load anyway.
        if (s.controls_off) {
            SetControls(true);
        }
    }

    Apply::FaintDecision Begin(RE::PlayerCharacter* player, FaintSide side, bool death_enabled, float wetness,
        const char* reason, std::optional<FaintOutcome> forced)
    {
        auto& s = S();
        const auto& params = Config::Get().Consequences();

        Apply::FaintWorld w;
        w.side = side;
        w.death_enabled = death_enabled;
        w.wetness = wetness;
        RE::TESObjectCELL* cell = player->GetParentCell();
        w.interior = cell && cell->IsInteriorCell();

        const SettlementHit settlement = DrawSettlement(player);
        w.settlement_m = settlement.distance_m;
        w.settlement_destination = settlement.settlement != nullptr;
        w.road_reader = true;
        w.road_m = w.interior ? -1.0f : NearestRoad(player, params.resgate_estrada_alcance_m);

        const FollowerRead followers = ReadFollowers(player, params.resgate_seguidor_alcance_m);
        w.follower_standing = followers.standing;
        w.follower_down = followers.down;

        // The heat readers reach as far as the follower could carry.
        const float carry = followers.standing ? (std::max)(1.0f, params.resgate_calor_seguidor_alcance) : 1.0f;
        RE::NiPoint3 shore{};
        RE::NiPoint3 shade{};
        Destination exit;
        Destination inside;
        float inside_heat_m = -1.0f;
        if (side == FaintSide::Calor) {
            if (w.interior) {
                // D215: an inhabited interior keeps the player inside.
                const std::vector<std::string> wanted = Apply::SplitKeywordList(params.resgate_interiores);
                const std::vector<std::string> left_out = Apply::SplitKeywordList(params.resgate_interiores_fora);
                const RE::BGSLocation* here = player->GetCurrentLocation();
                w.inhabited = HasAnyKeyword(here, wanted) && !HasAnyKeyword(here, left_out);
                if (w.inhabited) {
                    w.cool_m = CoolestSpotInside(player, inside, inside_heat_m);
                }
                spdlog::info("RESCUE interior location='{}' inhabited={:d} cool_m={:.1f} cool_heat_m={:.1f}", NameOf(here), w.inhabited,
                    w.cool_m, inside_heat_m);
                w.exit_m = NearestExit(player, params.resgate_calor_saida_alcance_m * carry, exit);
            } else {
                w.water_m = NearestShore(player, params.resgate_calor_agua_alcance_m * carry, shore);
                w.shade_m = NearestShade(player, params.resgate_calor_sombra_alcance_m * carry, shade);
            }
        }

        // D234: in water at the faint - swimming, or water above the feet.
        RE::NiPoint3 dry{};
        bool swimming = false;
        float depth = 0.0f;
        {
            const RE::ActorState* state = player->AsActorState();
            swimming = state && state->IsSwimming();
            const RE::NiPoint3 pos = player->GetPosition();
            float water = 0.0f;
            if (cell && cell->GetWaterHeight(pos, water) && std::isfinite(water)) {
                depth = (std::max)(0.0f, water - pos.z);
            }
            w.in_water = swimming || depth > 0.0f;
            if (w.in_water) {
                w.dry_m = NearestDry(player, params.resgate_seco_alcance_m, dry);
            }
        }

        const Apply::FaintRolls rolls = Draw();
        const Apply::FaintDecision d = forced ? Apply::ForceFaint(*forced, w, params, rolls) : Apply::DecideFaint(w, params, rolls);
        const RE::NiPoint3 at = player->GetPosition();
        // D230: the death draw too - it decides a failed rescue on the lethal level.
        const Apply::RescueDeathDraw death = Apply::RescueDeath(w, params, rolls);
        spdlog::info("RESCUE decide reason={} forced={} side={} outcome={} chance={:.3f} part_settlement={:.3f} part_road={:.3f} part_follower={:.3f}"
                     " roll_rescue={:.3f} roll_death={:.3f} death_chance={:.3f} interior={:d} settlement_m={:.1f} settlement='{}' picked_m={:.1f} dest_interior='{}' inn={:d} closed_skipped={} road_m={:.1f} on_road={:d}"
                     " follower_standing={:d} follower_down={:d} followers_near={} water_m={:.1f} shade_m={:.1f} exit_m={:.1f}"
                     " death_enabled={:d} wet={:.3f} hours={:.2f} gold_fraction={:.3f} at=({:.1f},{:.1f},{:.1f})",
            reason, forced ? Apply::ToString(*forced) : "-", Apply::ToString(side), Apply::ToString(d.outcome), d.chance,
            d.part_settlement, d.part_road, d.part_follower, rolls.rescue, death.roll, death.chance, w.interior, w.settlement_m,
            settlement.settlement && settlement.settlement->location->GetName() ? settlement.settlement->location->GetName() : "",
            settlement.picked_m, settlement.interior ? NameOf(settlement.interior->location) : std::string{},
            settlement.interior && settlement.interior->inn, settlement.closed_skipped, w.road_m, d.on_road, w.follower_standing, w.follower_down,
            followers.nearby.size(), w.water_m, w.shade_m, w.exit_m, w.death_enabled, w.wetness, d.hours, d.gold_fraction, at.x, at.y,
            at.z);

        if (w.in_water) {
            spdlog::info("RESCUE water swimming={:d} depth={:.1f} dry_m={:.1f} reach_m={:.0f} to_dry={:d} redirected={:d} at_dry=({:.1f},{:.1f},{:.1f})",
                swimming, depth, w.dry_m, params.resgate_seco_alcance_m, d.to_dry, d.water_redirected, dry.x, dry.y, dry.z);
        }

        if (d.outcome == FaintOutcome::Morte) {
            return d;
        }

        s.decision = d;
        s.dest = DestinationFor(d, settlement, shore, shade, exit, inside, dry);
        s.followers = followers.nearby;
        s.phase = Phase::Falling;
        s.clock = 0.0f;
        // D260: the camera decides the fall - first person cannot see it.
        const RE::PlayerCamera* camera = RE::PlayerCamera::GetSingleton();
        const bool first_person = camera && camera->IsInFirstPerson();
        const bool comparison_fade = Config::Get().Debug().player_faint_fade_only;
        const Apply::FaintTimes times = Apply::FaintTimesOf(params, first_person, comparison_fade);
        s.fall_seconds = times.fall;
        s.black_seconds = times.black;
        s.fade_in_seconds = times.fade_in;
        s.black_start = times.black_start;
        s.pose_logged = false;
        s.work_done = false;
        s.work_queued = false;
        s.gold_taken = 0;
        s.arrival_pending = false;
        s.lying = false;
        SetControls(false);
        s.collapse = 0;
        s.ragdoll_black_start = times.black_start;
        if (times.blackout) {
            s.fell = false;
            if (comparison_fade) {
                spdlog::info("RESCUE player fall comparison=fade_only graph=0 ragdoll=0");
            }
            FadeToBlack(times.fall);
        } else if (StartCollapse(player)) {
            s.fell = false;
            s.black_start = std::numeric_limits<float>::infinity(); // D315: the ACK sets it
        } else {
            Fall(player);
        }
        spdlog::info("RESCUE begin outcome={} dest='{}' fall={:.1f}s black_start={:.2f}s black={:.1f}s fade={:.1f}s fell={:d} first_person={:d} blackout={:d}",
            Apply::ToString(d.outcome), s.dest.text, s.fall_seconds, s.black_start, s.black_seconds, s.fade_in_seconds, s.fell,
            first_person, times.blackout);
        return d;
    }

    bool Active()
    {
        return S().phase != Phase::Idle;
    }

    void Update(RE::PlayerCharacter* player, float frame_delta)
    {
        auto& s = S();
        if (!player || !(frame_delta > 0.0f) || !std::isfinite(frame_delta)) {
            return;
        }

        // The follower's fire goes once the player has walked away from it.
        if (const auto fire = s.fire.get()) {
            if (fire->GetWorldspace() != player->GetWorldspace()
                || Distance2D(fire->GetPosition(), player->GetPosition()) > Units(kFireCleanupMeters)) {
                RemoveFire("distance");
            }
        }

        if (s.phase == Phase::Idle) {
            return;
        }
        s.clock += frame_delta;
        if (s.phase == Phase::Falling) {
            if (!s.pose_logged && s.clock >= 1.5f) {
                s.pose_logged = true;
                LogPose(player, "fall+1.5s");
            }
            CollapseFrame(player);
            if (s.clock >= s.black_start) {
                if (s.collapse != 0) {
                    // D315: the black hides the way out of the clip; the body
                    // is laid down again for the wake, as after the ragdoll.
                    EndCollapse(player, "black");
                    s.fell = true;
                }
                LogPose(player, "black");
                HoldBlack(s.black_seconds);
                s.phase = Phase::Black;
                Runtime::Hud::SetBlackout(true); // D190: no bar in the black
                s.clock = 0.0f;
            }
            return;
        }
        if (s.phase == Phase::Waking) {
            if (s.clock >= s.fade_in_seconds) {
                Wake(player);
            }
            return;
        }
        if (s.phase == Phase::Rising) {
            if (s.clock >= kRiseSeconds) {
                Finish();
            }
            return;
        }
        // Phase::Black
        if (!s.work_done && s.clock >= kWorkDelaySeconds) {
            s.work_done = true;
            // The move runs as a task, out of the player's own update.
            if (auto* tasks = SKSE::GetTaskInterface()) {
                s.work_queued = true;
                tasks->AddTask([]() {
                    auto& st = S();
                    st.work_queued = false;
                    if (st.phase == Phase::Black) {
                        if (auto* p = RE::PlayerCharacter::GetSingleton()) {
                            DoWork(p);
                        }
                    }
                });
            } else {
                DoWork(player);
            }
        }
        if (s.work_queued) {
            return;
        }
        if (s.arrival_pending) {
            s.arrival_clock += frame_delta;
            if (Arrived(player)) {
                s.arrival_pending = false;
                Arrive(player);
            } else if (s.arrival_clock > kArrivalTimeoutSeconds) {
                spdlog::warn("RESCUE arrival timeout dest='{}'", s.dest.text);
                s.arrival_pending = false;
            }
            return; // wake only after the arrival
        }
        if (s.work_done && s.clock >= s.black_seconds) {
            StartWaking();
        }
    }

    bool TakeWake(Mapper::ActorThermalState& state)
    {
        auto& s = S();
        if (!s.wake_pending) {
            return false;
        }
        s.wake_pending = false;
        spdlog::info("RESCUE wake_state body {:.2f} -> {:.2f} wet {:.3f} -> {:.3f}", state.body_temp, s.wake_body, state.wetness,
            s.wake_wetness);
        state.body_temp = s.wake_body;
        state.wetness = s.wake_wetness;
        return true;
    }

    void PollDebugOrder(RE::PlayerCharacter* player, const std::string& order, float wetness)
    {
        auto& s = S();
        if (!s.order_primed) {
            s.last_order = order;
            s.order_primed = true;
            return;
        }
        if (order == s.last_order || !player) {
            return;
        }
        s.last_order = order;
        if (order.empty()) {
            return;
        }
        if (Active()) {
            spdlog::warn("RESCUE order ignored: '{}' (a sequence is running)", order);
            return;
        }
        const std::string verb = order.substr(0, order.find('/'));
        FaintOutcome forced = FaintOutcome::NoLugar;
        std::optional<FaintOutcome> imposed;
        FaintSide side = FaintSide::Frio;
        if (verb == "frio" || verb == "calor") {
            side = verb == "frio" ? FaintSide::Frio : FaintSide::Calor;
        } else if (Apply::ParseFaintOutcome(verb, forced)) {
            imposed = forced;
            side = (forced == FaintOutcome::Sombra || forced == FaintOutcome::Agua || forced == FaintOutcome::Saida
                       || forced == FaintOutcome::Dentro)
                     ? FaintSide::Calor
                     : FaintSide::Frio;
        } else {
            spdlog::warn("RESCUE order ignored: '{}' (aldeia|seguidor|roubado|lugar|morte|sombra|agua|saida|dentro|frio|calor + /N)", order);
            return;
        }
        spdlog::info("RESCUE order '{}' side={} forced={}", order, Apply::ToString(side), imposed ? Apply::ToString(*imposed) : "-");
        const Apply::FaintDecision d = Begin(player, side, false, wetness, "debug", imposed);
        if (d.outcome == FaintOutcome::Morte) {
            // The harness never kills: a forced death is logged, not run.
            spdlog::info("RESCUE order death not executed (harness)");
        }
    }
}
