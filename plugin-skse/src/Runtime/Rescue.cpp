#include "Runtime/Rescue.h"

#include "Mapper/Body.h"
#include "Mapper/MapperParams.h"
#include "Runtime/Camp.h"
#include "Runtime/Config.h"
#include "Runtime/Consequences.h"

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
        // (read 2026-11-04). The knock-out is the one the vanilla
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

        struct Settlement
        {
            RE::BGSLocation* location = nullptr;
            RE::TESObjectCELL* inn_cell = nullptr;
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
            bool lying = false; // the knock-out was taken: the body is down by animation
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
            Settlement* settlement = nullptr;
            float distance_m = -1.0f;
        };

        SettlementHit NearestSettlement(RE::PlayerCharacter* player)
        {
            SettlementHit hit;
            // Inside a settlement already: distance zero.
            if (RE::BGSLocation* own = SettlementOf(player->GetCurrentLocation())) {
                if (Settlement* s = Find(own)) {
                    hit.settlement = s;
                    hit.distance_m = 0.0f;
                    return hit;
                }
            }
            RE::NiPoint3 at;
            RE::TESWorldSpace* world = nullptr;
            if (!MapOrigin(player, at, world)) {
                return hit;
            }
            float best = (std::numeric_limits<float>::max)();
            for (auto& s : S().settlements) {
                const auto marker = MarkerOf(s.location);
                if (!marker || marker->GetWorldspace() != world) {
                    continue;
                }
                const float d = Distance2D(at, marker->GetPosition());
                if (d < best) {
                    best = d;
                    hit.settlement = &s;
                }
            }
            if (hit.settlement) {
                hit.distance_m = Meters(best);
            }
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
                if (!actor || actor == player || !actor->IsPlayerTeammate() || actor->IsDead()) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                if (actor->GetParentCell() != player->GetParentCell() || Distance2D(at, actor->GetPosition()) > reach) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const RE::ActorState* state = actor->AsActorState();
                if (state && state->IsBleedingOut()) {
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

        // The body goes down by animation, or not at all: no ragdoll in the
        // rescue. Where the animation cannot play, only the fade.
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

        void LightFire(RE::PlayerCharacter* player)
        {
            auto& s = S();
            auto* base = RE::TESForm::LookupByID<RE::TESBoundObject>(Camp::CampfireBase());
            if (!base) {
                spdlog::warn("RESCUE fire skipped: no campfire base");
                return;
            }
            RE::NiPoint3 at = player->GetPosition();
            const float heading = player->GetAngleZ();
            at.x += std::sin(heading) * Units(1.5f);
            at.y += std::cos(heading) * Units(1.5f);
            if (auto* tes = RE::TES::GetSingleton()) {
                float h = 0.0f;
                if (tes->GetLandHeight(at, h) && std::isfinite(h)) {
                    at.z = h;
                }
            }
            const auto fire = player->PlaceObjectAtMe(base, false);
            if (!fire) {
                spdlog::warn("RESCUE fire place failed");
                return;
            }
            fire->SetPosition(at);
            s.fire = fire->CreateRefHandle();
            spdlog::info("RESCUE fire placed ref={:08X} at=({:.1f},{:.1f},{:.1f})", fire->GetFormID(), at.x, at.y, at.z);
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
            s.wake_body = d.body_temp;
            s.wake_wetness = d.wetness;
            if (d.outcome == FaintOutcome::Seguidor) {
                LightFire(player);
            }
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
                if (d.follower_goes) {
                    BringFollowers(player);
                }
                if (s.lying) {
                    LieDown(player, "moved");
                }
                break;
            case DestKind::None:
                spdlog::info("RESCUE move kind=none");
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
            const std::string message = Apply::FaintWakeText(s.decision, s.gold_taken);
            if (params.resgate_caixa_ao_acordar) {
                RE::DebugMessageBox(message.c_str());
            } else {
                RE::SendHUDMessage::ShowHUDMessage(message.c_str());
            }
            const bool was_lying = s.lying;
            GetUp(player);
            const RE::NiPoint3 at = player->GetPosition();
            spdlog::info("RESCUE wake outcome={} side={} hours={:.2f} gold_taken={} moved={:d} body={:.2f} wet={:.3f} dest='{}' at=({:.1f},{:.1f},{:.1f}) box={:d} getup={:d} msg='{}'",
                Apply::ToString(s.decision.outcome), Apply::ToString(s.decision.side), s.decision.hours, s.gold_taken,
                s.dest.kind != DestKind::None, s.decision.body_temp, s.decision.wetness, s.dest.text, at.x, at.y, at.z,
                params.resgate_caixa_ao_acordar, was_lying, message);
            s.phase = Phase::Rising;
            s.clock = 0.0f;
        }

        void Finish()
        {
            auto& s = S();
            SetControls(true);
            spdlog::info("RESCUE done controls=on");
            s.phase = Phase::Idle;
        }

        Destination DestinationFor(const Apply::FaintDecision& d, const SettlementHit& settlement, const RE::NiPoint3& shore,
            const RE::NiPoint3& shade, const Destination& exit)
        {
            Destination dest;
            switch (d.outcome) {
            case FaintOutcome::Aldeia:
                if (settlement.settlement) {
                    const char* name = settlement.settlement->location->GetName();
                    if (settlement.settlement->inn_cell) {
                        dest.kind = DestKind::Cell;
                        dest.cell = settlement.settlement->inn_cell;
                        dest.text = std::format("inn cell {:08X} of '{}'", dest.cell->GetFormID(), name ? name : "");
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
            default:
                break;
            }
            if (d.moves && dest.kind == DestKind::None) {
                dest.text = "none found - stays in place";
            }
            if (d.outcome == FaintOutcome::Seguidor) {
                dest.text = "in place, by the follower's fire";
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
                s.settlements.push_back({ location, nullptr });
            }
        }
        // The inn of each settlement: an interior cell whose location is an
        // inn under that settlement. The first one found serves.
        for (std::uint32_t i = 0; i < handler->interiorCells.size(); ++i) {
            RE::TESObjectCELL* cell = handler->interiorCells[i];
            RE::BGSLocation* location = cell ? cell->GetLocation() : nullptr;
            if (!location || !HasKeyword(location, "LocTypeInn")) {
                continue;
            }
            if (Settlement* settlement = Find(SettlementOf(location->parentLoc))) {
                if (!settlement->inn_cell) {
                    settlement->inn_cell = cell;
                    ++s.inns;
                }
            }
        }
        int markers = 0;
        for (const auto& settlement : s.settlements) {
            markers += MarkerOf(settlement.location) ? 1 : 0;
        }
        spdlog::info("RESCUE index settlements={} with_marker={} with_inn={}", s.settlements.size(), markers, s.inns);
    }

    void Reset(const char* reason)
    {
        auto& s = S();
        if (s.phase != Phase::Idle) {
            spdlog::info("RESCUE abort reason={} phase={}", reason, static_cast<int>(s.phase));
        }
        s.phase = Phase::Idle;
        s.arrival_pending = false;
        s.wake_pending = false;
        s.lying = false;
        s.followers.clear();
        s.fire = {};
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

        const SettlementHit settlement = NearestSettlement(player);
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
        if (side == FaintSide::Calor) {
            if (w.interior) {
                w.exit_m = NearestExit(player, params.resgate_calor_saida_alcance_m * carry, exit);
            } else {
                w.water_m = NearestShore(player, params.resgate_calor_agua_alcance_m * carry, shore);
                w.shade_m = NearestShade(player, params.resgate_calor_sombra_alcance_m * carry, shade);
            }
        }

        const Apply::FaintRolls rolls = Draw();
        const Apply::FaintDecision d = forced ? Apply::ForceFaint(*forced, w, params, rolls) : Apply::DecideFaint(w, params, rolls);
        const RE::NiPoint3 at = player->GetPosition();
        spdlog::info("RESCUE decide reason={} forced={} side={} outcome={} chance={:.3f} part_settlement={:.3f} part_road={:.3f} part_follower={:.3f}"
                     " roll_rescue={:.3f} interior={:d} settlement_m={:.1f} settlement='{}' inn={:d} road_m={:.1f} on_road={:d}"
                     " follower_standing={:d} follower_down={:d} followers_near={} water_m={:.1f} shade_m={:.1f} exit_m={:.1f}"
                     " death_enabled={:d} wet={:.3f} hours={:.2f} gold_fraction={:.3f} at=({:.1f},{:.1f},{:.1f})",
            reason, forced ? Apply::ToString(*forced) : "-", Apply::ToString(side), Apply::ToString(d.outcome), d.chance,
            d.part_settlement, d.part_road, d.part_follower, rolls.rescue, w.interior, w.settlement_m,
            settlement.settlement && settlement.settlement->location->GetName() ? settlement.settlement->location->GetName() : "",
            settlement.settlement && settlement.settlement->inn_cell, w.road_m, d.on_road, w.follower_standing, w.follower_down,
            followers.nearby.size(), w.water_m, w.shade_m, w.exit_m, w.death_enabled, w.wetness, d.hours, d.gold_fraction, at.x, at.y,
            at.z);

        if (d.outcome == FaintOutcome::Morte) {
            return d;
        }

        s.decision = d;
        s.dest = DestinationFor(d, settlement, shore, shade, exit);
        s.followers = followers.nearby;
        s.phase = Phase::Falling;
        s.clock = 0.0f;
        const Apply::FaintTimes times = Apply::FaintTimesOf(params);
        s.fall_seconds = times.fall;
        s.black_seconds = times.black;
        s.fade_in_seconds = times.fade_in;
        s.work_done = false;
        s.work_queued = false;
        s.gold_taken = 0;
        s.arrival_pending = false;
        s.lying = false;
        SetControls(false);
        LieDown(player, "fall");
        spdlog::info("RESCUE begin outcome={} dest='{}' fall={:.1f}s black={:.1f}s fade={:.1f}s lying={:d}", Apply::ToString(d.outcome),
            s.dest.text, s.fall_seconds, s.black_seconds, s.fade_in_seconds, s.lying);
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
            if (fire->GetParentCell() != player->GetParentCell()
                && Distance2D(fire->GetPosition(), player->GetPosition()) > Units(kFireCleanupMeters)) {
                spdlog::info("RESCUE fire removed ref={:08X}", fire->GetFormID());
                fire->Disable();
                fire->SetDelete(true);
                s.fire = {};
            }
        }

        if (s.phase == Phase::Idle) {
            return;
        }
        s.clock += frame_delta;
        if (s.phase == Phase::Falling) {
            if (s.clock >= s.fall_seconds) {
                HoldBlack(s.black_seconds);
                s.phase = Phase::Black;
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
            side = (forced == FaintOutcome::Sombra || forced == FaintOutcome::Agua || forced == FaintOutcome::Saida)
                     ? FaintSide::Calor
                     : FaintSide::Frio;
        } else {
            spdlog::warn("RESCUE order ignored: '{}' (aldeia|seguidor|roubado|lugar|morte|sombra|agua|saida|frio|calor + /N)", order);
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
