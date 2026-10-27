#include "Runtime/Npcs.h"

#include "Apply/ActorAxes.h"
#include "Apply/FollowerConsequences.h"
#include "Apply/NpcConsequences.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/ActorRoster.h"
#include "Mapper/ActorTier.h"
#include "Mapper/Assemble.h"
#include "Mapper/Dump.h"
#include "Runtime/Config.h"
#include "Runtime/Consequences.h"
#include "Runtime/Contract.h"
#include "Runtime/Reader.h"

#include <chrono>
#include <cmath>
#include <vector>

namespace Longwinter::Runtime::Npcs
{
    namespace
    {
        using Apply::Axis;
        using Apply::kAxisCount;

        Mapper::ActorRoster& Roster()
        {
            static Mapper::ActorRoster roster;
            return roster;
        }

        RE::ActorValue ValueOf(std::size_t slot)
        {
            switch (slot) {
            case static_cast<std::size_t>(Axis::Health):
                return RE::ActorValue::kHealth;
            case static_cast<std::size_t>(Axis::Magicka):
                return RE::ActorValue::kMagickaRateMult;
            case static_cast<std::size_t>(Axis::Speed):
                return RE::ActorValue::kSpeedMult;
            case static_cast<std::size_t>(Axis::WeaponRight):
                return RE::ActorValue::kWeaponSpeedMult;
            case static_cast<std::size_t>(Axis::WeaponLeft):
                return RE::ActorValue::kLeftWeaponSpeedMultiply;
            case static_cast<std::size_t>(Axis::Bow):
                return RE::ActorValue::kBowSpeedBonus;
            case Mapper::kRefreshSlot:
                return RE::ActorValue::kCarryWeight;
            default:
                return RE::ActorValue::kNone;
            }
        }

        void Mod(RE::ActorValueOwner* owner, RE::ActorValue av, float delta)
        {
            if (owner && av != RE::ActorValue::kNone && delta != 0.0f) {
                owner->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary, av, delta);
            }
        }

        // The roster's way back to an actor it can only name. An actor that is
        // gone, or not an actor any more, keeps its entry for another try.
        bool Remove(std::uint32_t actor_id, std::size_t slot, float delta)
        {
            RE::TESForm* form = RE::TESForm::LookupByID(actor_id);
            auto* actor = form ? form->As<RE::Actor>() : nullptr;
            if (!actor || actor->IsDeleted()) {
                return false;
            }
            RE::ActorValueOwner* owner = actor->AsActorValueOwner();
            if (!owner) {
                return false;
            }
            Mod(owner, ValueOf(slot), delta);
            spdlog::info("NPC leave id={:08X} slot={} delta={:.4f}", actor_id, slot, delta);
            return true;
        }

        bool InHighProcess(RE::Actor* actor)
        {
            const RE::AIProcess* process = actor->GetActorRuntimeData().currentProcess;
            return process && process->InHighProcess();
        }

        // One axis through its ledger, the same rule the player's uses.
        float StepAxis(RE::ActorValueOwner* owner, Mapper::RosterEntry& entry, Axis axis, const Apply::Consequences& c,
            const Apply::ConsequenceParams& params)
        {
            const std::size_t i = static_cast<std::size_t>(axis);
            const RE::ActorValue av = ValueOf(i);
            Apply::AxisReading reading;
            reading.base = axis == Axis::Health ? owner->GetPermanentActorValue(av) : owner->GetBaseActorValue(av);
            reading.current = owner->GetActorValue(av);
            reading.ours = entry.ledgers[i].Applied();
            const float delta =
                entry.ledgers[i].Step(Apply::AxisTarget(axis, c, reading, params), Apply::AxisMinStep(axis, reading, params));
            Mod(owner, av, delta);
            return delta;
        }

        // The follower's movement refresh, by mode: none, a pulse no save can
        // catch standing, or the player's standing alternation (test arm only).
        void RefreshSpeed(RE::ActorValueOwner* owner, Mapper::RosterEntry& entry, bool speed_moved,
            const Apply::ConsequenceParams& params)
        {
            const float nudge = std::isfinite(params.refresco_carga) ? params.refresco_carga : 0.0f;
            Apply::ModifierLedger& standing = entry.ledgers[Mapper::kRefreshSlot];
            if (params.seguidor_refresco == 2) {
                if (speed_moved) {
                    entry.refresh_high = !entry.refresh_high;
                }
                Mod(owner, RE::ActorValue::kCarryWeight, standing.Step(entry.refresh_high ? nudge : 0.0f));
                return;
            }
            Mod(owner, RE::ActorValue::kCarryWeight, standing.Zero());
            entry.refresh_high = false;
            if (params.seguidor_refresco == 1 && speed_moved && nudge != 0.0f) {
                Mod(owner, RE::ActorValue::kCarryWeight, nudge);
                Mod(owner, RE::ActorValue::kCarryWeight, -nudge);
            }
        }

        struct Outcome
        {
            float magicka_penalty = 0.0f;
            float damage_points = 0.0f;
            bool down = false;
            bool faint = false;
        };

        Outcome ApplyNpc(RE::ActorValueOwner* owner, Mapper::RosterEntry& entry, const Apply::Consequences& c,
            const Apply::ConsequenceParams& params)
        {
            // The NPC table carries one axis, and only that one is stepped:
            // nothing else the table might someday hold reaches the actor
            // without this line changing too. Every other ledger goes to
            // zero - a dismissed follower becomes an NPC with a follower's
            // modifiers still on it.
            StepAxis(owner, entry, Axis::Magicka, c, params);
            for (std::size_t i = 0; i < Mapper::kLedgerSlots; ++i) {
                if (i != static_cast<std::size_t>(Axis::Magicka)) {
                    Mod(owner, ValueOf(i), entry.ledgers[i].Zero());
                }
            }
            entry.refresh_high = false;
            return { c.magicka_regen_penalty, 0.0f, false, false };
        }

        Outcome ApplyFollower(RE::Actor* actor, RE::ActorValueOwner* owner, Mapper::RosterEntry& entry,
            const Apply::FollowerConsequences& fc, const Apply::ConsequenceParams& params)
        {
            Outcome out;
            const Apply::Consequences& c = fc.consequences;
            out.magicka_penalty = c.magicka_regen_penalty;

            const float max_health = actor->GetActorValueMax(RE::ActorValue::kHealth);
            RE::ActorState* state = actor->AsActorState();
            const bool bleeding = state && state->IsBleedingOut();

            if (fc.down && !bleeding) {
                // Down only where the game cannot let it die: an essential
                // actor at zero goes into bleedout. Everyone else stays at the
                // damage floor the table already stops at.
                const bool allowed = (params.seguidor_bleedout >= 1 && actor->IsEssential())
                                  || (params.seguidor_bleedout >= 2 && actor->IsProtected());
                if (allowed) {
                    const float health = owner->GetActorValue(RE::ActorValue::kHealth);
                    owner->DamageActorValue(RE::ActorValue::kHealth, health + 1.0f);
                    out.down = true;
                }
            } else if (!bleeding) {
                if (c.faint) {
                    owner->DamageActorValue(RE::ActorValue::kStamina, owner->GetActorValue(RE::ActorValue::kStamina));
                    if (RE::AIProcess* process = actor->GetActorRuntimeData().currentProcess) {
                        const float push = std::isfinite(params.desmaio_empurrao) ? params.desmaio_empurrao : 0.0f;
                        process->KnockExplosion(actor, actor->GetPosition(), push);
                    }
                    out.faint = true;
                }
                if (c.health_damage > 0.0f && max_health > 0.0f) {
                    out.damage_points = c.health_damage * max_health;
                    owner->DamageActorValue(RE::ActorValue::kHealth, out.damage_points);
                }
            }

            bool speed_moved = false;
            for (std::size_t i = 0; i < kAxisCount; ++i) {
                const float delta = StepAxis(owner, entry, static_cast<Axis>(i), c, params);
                speed_moved = speed_moved || (static_cast<Axis>(i) == Axis::Speed && delta != 0.0f);
            }
            RefreshSpeed(owner, entry, speed_moved, params);
            return out;
        }
    }

    void Update(float delta_seconds, std::uint64_t tick, Mapper::CellTemperatureState& cells)
    {
        auto& config = Config::Get();
        const auto& params = config.Consequences();
        auto& roster = Roster();

        if (!params.npc_ligado) {
            // Off: everything this module put on anyone comes back off, and
            // nobody is harvested.
            if (roster.Size() > 0) {
                roster.LeaveAll(Remove);
                spdlog::info("NPCS off - roster={} after taking everything back.", roster.Size());
            }
            return;
        }
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!lists) {
            return;
        }

        const auto begin = std::chrono::steady_clock::now();
        const auto& mapper = config.Mapper();
        const auto& thermal = config.Thermal();
        const bool dump = config.Debug().dump_tick;

        // Collect first, act after: the list is the engine's, and nothing
        // done to an actor should run while the engine's list is walked.
        std::vector<RE::Actor*> listed;
        lists->ForEachHighActor([&](RE::Actor* actor) {
            if (actor) {
                listed.push_back(actor);
            }
            return RE::BSContainer::ForEachResult::kContinue;
        });

        int npcs = 0;
        int followers = 0;
        int refused = 0;
        int ignored = 0;
        for (RE::Actor* actor : listed) {
            Mapper::ActorFacts facts;
            facts.is_player = actor->IsPlayerRef();
            facts.is_person = Mapper::IsPerson(Reader::Get().RaceKeywordIds(actor));
            facts.in_high_process = InHighProcess(actor);
            facts.is_teammate = actor->IsPlayerTeammate();
            facts.is_dead = actor->IsDead();
            facts.is_disabled = actor->IsDisabled();
            const Mapper::ActorTier tier = Mapper::Classify(facts);
            if (tier != Mapper::ActorTier::Npc && tier != Mapper::ActorTier::Follower) {
                ++ignored; // the player has its own path; creatures and the dead none
                continue;
            }
            Mapper::RosterEntry* entry = roster.Admit(actor->GetFormID(), tier, tick, params.npc_teto_atores);
            if (!entry) {
                ++refused;
                continue;
            }
            RE::ActorValueOwner* owner = actor->AsActorValueOwner();
            if (!owner) {
                continue;
            }

            const Mapper::Harvest harvest = Reader::Get().HarvestNpc(actor, mapper);
            const bool follower = tier == Mapper::ActorTier::Follower;
            const Engine::Thermal::ThermalParams tick_params =
                follower ? Consequences::TickParams(thermal, entry->state.body_temp, entry->state.exposure_debt) : thermal;
            const Mapper::Assembled assembled = Mapper::Assemble(harvest, entry->state, cells, delta_seconds, mapper, thermal);
            const Engine::Thermal::ThermalOutput output = Engine::Thermal::Tick(assembled.input, tick_params);
            entry->state = Mapper::Advance(assembled.input, output);
            Contract::Stage(actor->GetFormID(), Mapper::ContractReadingOf(output.body_temp, output.stage, assembled.shelter.grade));

            Apply::ConsequenceInput in;
            in.difficulty = assembled.input.difficulty;
            const float max_health = actor->GetActorValueMax(RE::ActorValue::kHealth);
            in.health_fraction = max_health > 0.0f ? owner->GetActorValue(RE::ActorValue::kHealth) / max_health : 1.0f;
            in.delta_seconds = delta_seconds;
            in.transformed = assembled.input.actor_form == Engine::Thermal::ActorForm::Lobisomem
                          || assembled.input.actor_form == Engine::Thermal::ActorForm::VampireLord;

            Outcome outcome;
            if (follower) {
                ++followers;
                outcome = ApplyFollower(actor, owner, *entry, Apply::EvaluateFollower(output, in, params, entry->consequence), params);
            } else {
                ++npcs;
                outcome = ApplyNpc(owner, *entry, Apply::EvaluateNpc(output, in, params), params);
            }

            if (dump) {
                spdlog::info("NPC id={:08X} tier={} cell={:08X} pieces={} body={:.2f} stage={} debt={:.2f} mag_pen={:.3f} "
                             "lg_mag={:.4f} dmg={:.2f} down={:d} faint={:d} lg_speed={:.3f} hp={:.2f}",
                    actor->GetFormID(), Mapper::ToString(tier), harvest.cell.cell_id, harvest.clothing.size(), output.body_temp,
                    Mapper::ToString(output.stage), output.exposure_debt, outcome.magicka_penalty,
                    entry->ledgers[static_cast<std::size_t>(Axis::Magicka)].Applied(), outcome.damage_points, outcome.down,
                    outcome.faint, entry->ledgers[static_cast<std::size_t>(Axis::Speed)].Applied(),
                    owner->GetActorValue(RE::ActorValue::kHealth));
            }
        }

        // Walks the roster, not the list: whoever left high process is found
        // here, and nowhere else.
        roster.Sweep(tick, Remove);

        const auto end = std::chrono::steady_clock::now();
        if (dump) {
            spdlog::info("NPCS listed={} high_actors={} npcs={} followers={} refused={} ignored={} roster={} us={:.1f}",
                listed.size(), lists->numberHighActors, npcs, followers, refused, ignored, roster.Size(),
                std::chrono::duration<double, std::micro>(end - begin).count());
        }
    }

    void Reset()
    {
        Roster().Clear();
    }
}
