#include "Runtime/Camp.h"

#include "Mapper/CampPlan.h"
#include "Runtime/Config.h"
#include "Runtime/Reader.h"
#include "Runtime/Tick.h"

#include <array>
#include <cmath>
#include <format>
#include <limits>
#include <vector>

namespace Longwinter::Runtime::Camp
{
    namespace
    {
#include "Mapper/CampPluginIds.inc"

        // Vanilla, Skyrim.esm: a lenha que o jogador ja conhece, e a fogueira
        // que a semente de calor ja reconhece como Large - posta assim, ela
        // aquece sem nada novo (HeatSeed.cpp).
        constexpr RE::FormID kFirewood01 = 0x06F993;
        constexpr RE::FormID kCampfireLandBurning = 0x035F47;

        struct Forms
        {
            bool ready = false;
            std::unordered_map<std::uint32_t, RE::TESBoundObject*> kit_by_local;
            std::unordered_map<std::uint32_t, RE::TESBoundObject*> placed_by_local;
            std::unordered_map<RE::FormID, std::uint32_t> kit_local_by_id;
            std::unordered_map<RE::FormID, std::uint32_t> placed_local_by_id;
            std::unordered_map<RE::FormID, Mapper::Shelter> tent_bases;
            RE::TESBoundObject* firewood = nullptr;
            RE::TESBoundObject* campfire = nullptr;
            RE::SpellItem* power_pitch = nullptr;
            RE::SpellItem* power_break = nullptr;
            std::string last_order;
            bool order_primed = false;

            // Fase 5: the conjured shelters, by kind (the index is the kind).
            struct Conjured
            {
                const Mapper::ConjuredShelterEntry* entry = nullptr;
                RE::TESBoundObject* tent = nullptr;
                RE::TESBoundObject* bed = nullptr;
                RE::TESGlobal* placed_at = nullptr;
                RE::TESGlobal* tent_ref = nullptr;
                RE::TESGlobal* bed_ref = nullptr;
                RE::TESGlobal* fire_ref = nullptr;
                bool ready = false;
            };
            std::array<Conjured, 2> conjured{};
            std::unordered_map<RE::FormID, Mapper::ConjuredShelter> conjured_bases;
        };

        Forms& F()
        {
            static Forms forms;
            return forms;
        }

        std::string Describe(const std::vector<Mapper::MaterialScore>& scores)
        {
            if (scores.empty()) {
                return "-";
            }
            std::string out;
            for (const auto& score : scores) {
                if (!out.empty()) {
                    out += ',';
                }
                out += std::format("{}:{:.2f}", Mapper::ToString(score.material), score.score);
            }
            return out;
        }

        // Os recrutados perto; o jogador e o holder 0.
        std::vector<RE::Actor*> Group(RE::PlayerCharacter* player, const Mapper::MapperParams& params)
        {
            std::vector<RE::Actor*> group{ player };
            auto* lists = RE::ProcessLists::GetSingleton();
            if (!lists) {
                return group;
            }
            const RE::NiPoint3 origin = player->GetPosition();
            lists->ForEachHighActor([&](RE::Actor* actor) {
                if (!actor || actor == player || actor->IsDead()) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                Mapper::GroupMember member;
                member.recruited = actor->IsPlayerTeammate();
                member.distance_units = origin.GetDistance(actor->GetPosition());
                if (Mapper::CountsForGroupSweep(member, params)) {
                    group.push_back(actor);
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
            return group;
        }

        struct Placed
        {
            std::vector<Mapper::PlacedPiece> pieces;
            std::vector<RE::TESObjectREFR*> refs;
        };

        // O que e nosso e esta montado no raio de levantar, pelo base form.
        Placed ScanPlaced(RE::PlayerCharacter* player, const Mapper::MapperParams& params)
        {
            Placed out;
            auto* tes = RE::TES::GetSingleton();
            if (!tes) {
                return out;
            }
            const auto& forms = F();
            const RE::NiPoint3 origin = player->GetPosition();
            tes->ForEachReferenceInRange(player, params.acampamento_raio_metros * Mapper::kUnitsPerMeter, [&](RE::TESObjectREFR* ref) {
                if (!ref || ref->IsDisabled()) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const RE::TESBoundObject* base = ref->GetBaseObject();
                if (!base) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const auto it = forms.placed_local_by_id.find(base->GetFormID());
                if (it != forms.placed_local_by_id.end()) {
                    out.pieces.push_back({ it->second, origin.GetDistance(ref->GetPosition()) });
                    out.refs.push_back(ref);
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
            return out;
        }

        // Poe `base` no deslocamento pedido, no chao do terreno quando ha
        // terreno (TES::GetLandHeight), na altura do jogador quando nao ha.
        RE::TESObjectREFR* Place(RE::PlayerCharacter* player, RE::TESBoundObject* base, const Mapper::Placement& at, bool persist)
        {
            if (!base) {
                return nullptr;
            }
            const RE::NiPointer<RE::TESObjectREFR> ref = player->PlaceObjectAtMe(base, persist);
            if (!ref) {
                return nullptr;
            }
            RE::NiPoint3 position = player->GetPosition();
            position.x += at.dx;
            position.y += at.dy;
            if (auto* tes = RE::TES::GetSingleton()) {
                float land = 0.0f;
                if (tes->GetLandHeight(position, land) && std::isfinite(land)) {
                    position.z = land;
                }
            }
            ref->SetPosition(position);
            ref->SetAngle(RE::NiPoint3(0.0f, 0.0f, at.angle_z));
            ref->Update3DPosition(true);
            return ref.get();
        }

        void Notify(const char* text)
        {
            RE::SendHUDMessage::ShowHUDMessage(text);
        }

        // So do canal do harness (D043): "kit/N/<EditorID>" da UM kit do
        // catalogo ao jogador. O jogador nao tem este caminho - kit se compra
        // ou se fabrica. Existe porque o FormID de runtime de um ESPFE depende
        // da posicao dele na ordem de carga, e um cenario com FExxx escrito a
        // mao quebra calado quando outro plugin leve entra antes. O id de
        // runtime sai no log, que e a medicao.
        void GiveKit(RE::PlayerCharacter* player, const std::string& order)
        {
            const auto& forms = F();
            const auto slash = order.rfind('/');
            const std::string_view wanted = slash == std::string::npos ? std::string_view{} : std::string_view(order).substr(slash + 1);
            for (const auto& entry : Mapper::CampCatalog()) {
                if (wanted != entry.editor_id) {
                    continue;
                }
                const auto it = forms.kit_by_local.find(entry.kit_local);
                if (!player || it == forms.kit_by_local.end() || !it->second) {
                    break;
                }
                player->AddObjectToContainer(it->second, nullptr, 1, nullptr);
                spdlog::info("CAMP kit given editor_id={} form={:08X}", entry.editor_id, it->second->GetFormID());
                return;
            }
            spdlog::warn("CAMP kit refused order='{}' reason=unknown_or_unresolved", order);
        }

        Forms::Conjured& ConjuredOf(Mapper::ConjuredShelter kind)
        {
            return F().conjured[static_cast<std::size_t>(kind)];
        }

        // A created reference is 0xFF000000 plus 24 bits, and the GLOB keeps
        // the 24 bits: a float has a 24-bit mantissa, so every integer up to
        // 2^24 passes through it EXACTLY. Do not change the format to
        // something that looks safer - it is exact, and a GLOB is what the
        // save carries without a co-save (D071, D079).
        constexpr RE::FormID kCreatedRefPrefix = 0xFF000000;

        float StoreRef(const RE::TESObjectREFR* ref)
        {
            if (!ref || (ref->GetFormID() & 0xFF000000) != kCreatedRefPrefix) {
                return 0.0f;
            }
            return static_cast<float>(ref->GetFormID() & 0x00FFFFFF);
        }

        RE::TESObjectREFR* LoadRef(const RE::TESGlobal* global)
        {
            if (!global || !std::isfinite(global->value) || global->value < 1.0f || global->value > 16777215.0f) {
                return nullptr;
            }
            const auto low = static_cast<RE::FormID>(global->value);
            return RE::TESForm::LookupByID<RE::TESObjectREFR>(kCreatedRefPrefix | low);
        }

        void SetGlobal(RE::TESGlobal* global, float value)
        {
            if (global) {
                global->value = value;
            }
        }

        float HoursPassed()
        {
            const RE::Calendar* calendar = RE::Calendar::GetSingleton();
            return calendar ? calendar->GetHoursPassed() : std::numeric_limits<float>::quiet_NaN();
        }

        // Deletes what the GLOBs point at, and clears them. Returns how many
        // references it found.
        int RemoveConjured(Mapper::ConjuredShelter kind, const char* reason)
        {
            auto& c = ConjuredOf(kind);
            if (!c.ready) {
                return 0;
            }
            int removed = 0;
            for (RE::TESGlobal* global : { c.tent_ref, c.bed_ref, c.fire_ref }) {
                if (RE::TESObjectREFR* ref = LoadRef(global)) {
                    ref->Disable();
                    ref->SetDelete(true);
                    ++removed;
                }
                SetGlobal(global, 0.0f);
            }
            SetGlobal(c.placed_at, 0.0f);
            spdlog::info("MAGIC shelter removed kind={} reason={} refs={}", Mapper::ToString(kind), reason, removed);
            return removed;
        }
    }

    const std::unordered_map<RE::FormID, Mapper::Shelter>& TentBases()
    {
        return F().tent_bases;
    }

    const std::unordered_map<RE::FormID, std::uint32_t>& PlacedLocals()
    {
        return F().placed_local_by_id;
    }

    RE::FormID CampfireBase()
    {
        const auto* campfire = F().campfire;
        return campfire ? campfire->GetFormID() : 0;
    }

    const std::unordered_map<RE::FormID, Mapper::ConjuredShelter>& ConjuredBases()
    {
        return F().conjured_bases;
    }

    void ConjureShelter(RE::PlayerCharacter* player, Mapper::ConjuredShelter kind, const char* source)
    {
        auto& c = ConjuredOf(kind);
        if (!player || !c.ready || !F().campfire) {
            spdlog::info("MAGIC shelter refused kind={} source={} reason=forms_missing", Mapper::ToString(kind), source);
            return;
        }
        const RE::TESObjectCELL* cell = player->GetParentCell();
        if (!cell || cell->IsInteriorCell()) {
            spdlog::info("MAGIC shelter refused kind={} source={} reason=interior", Mapper::ToString(kind), source);
            Notify("You cannot conjure a shelter indoors.");
            return;
        }
        const float now = HoursPassed();
        if (!std::isfinite(now)) {
            spdlog::info("MAGIC shelter refused kind={} source={} reason=no_calendar", Mapper::ToString(kind), source);
            return;
        }
        // One of each kind at a time: casting again moves it here.
        RemoveConjured(kind, "recast");

        const auto& mapper = Config::Get().Mapper();
        const float heading = player->GetAngleZ();
        const Mapper::Shelter shelter{ c.entry->grade, c.entry->material };
        // Persistent, all of them: the deadline can fall with the player far
        // away, and the GLOB finds the reference by id only if it persists.
        RE::TESObjectREFR* tent = Place(player, c.tent, Mapper::PlaceTent(heading), true);
        if (!tent) {
            spdlog::warn("MAGIC shelter refused kind={} source={} reason=place_failed", Mapper::ToString(kind), source);
            return;
        }
        RE::TESObjectREFR* bed = c.bed ? Place(player, c.bed, Mapper::PlaceBed(heading, shelter, mapper), true) : nullptr;
        RE::TESObjectREFR* fire = c.entry->campfire
            ? Place(player, F().campfire, Mapper::PlaceCampfire(heading, shelter, mapper), true) : nullptr;

        SetGlobal(c.tent_ref, StoreRef(tent));
        SetGlobal(c.bed_ref, StoreRef(bed));
        SetGlobal(c.fire_ref, StoreRef(fire));
        SetGlobal(c.placed_at, now);
        spdlog::info("MAGIC shelter conjured kind={} source={} tent={:08X} bed={:08X} fire={:08X} at_hours={:.3f} lasts_hours={:.2f}",
            Mapper::ToString(kind), source, tent->GetFormID(), bed ? bed->GetFormID() : 0, fire ? fire->GetFormID() : 0, now,
            Mapper::ConjuredShelterHours(kind, mapper));
        Notify(kind == Mapper::ConjuredShelter::Maior ? "You conjure a camp." : "You conjure a shelter.");
    }

    void UpdateConjured()
    {
        const auto& mapper = Config::Get().Mapper();
        for (const Mapper::ConjuredShelter kind : { Mapper::ConjuredShelter::Menor, Mapper::ConjuredShelter::Maior }) {
            const auto& c = ConjuredOf(kind);
            if (!c.ready || !c.tent_ref || c.tent_ref->value < 1.0f) {
                continue; // nothing conjured
            }
            const float now = HoursPassed();
            if (!std::isfinite(now)) {
                continue; // no clock this tick is not a deadline
            }
            if (Mapper::ConjuredShelterExpired(kind, c.placed_at->value, now, mapper)) {
                spdlog::info("MAGIC shelter expired kind={} placed_hours={:.3f} now_hours={:.3f}", Mapper::ToString(kind),
                    c.placed_at->value, now);
                RemoveConjured(kind, "expired");
                Notify(kind == Mapper::ConjuredShelter::Maior ? "Your conjured camp fades." : "Your conjured shelter fades.");
            }
        }
    }

    class SpellCastSink final : public RE::BSTEventSink<RE::TESSpellCastEvent>
    {
    public:
        static SpellCastSink* GetSingleton()
        {
            static SpellCastSink sink;
            return &sink;
        }

        RE::BSEventNotifyControl ProcessEvent(const RE::TESSpellCastEvent* a_event, RE::BSTEventSource<RE::TESSpellCastEvent>*) override
        {
            const auto& forms = F();
            if (!a_event || !forms.ready || !a_event->object) {
                return RE::BSEventNotifyControl::kContinue;
            }
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (a_event->object.get() != player) {
                return RE::BSEventNotifyControl::kContinue;
            }
            const bool pitch = forms.power_pitch && a_event->spell == forms.power_pitch->GetFormID();
            const bool strike = forms.power_break && a_event->spell == forms.power_break->GetFormID();
            if (!pitch && !strike) {
                return RE::BSEventNotifyControl::kContinue;
            }
            // Fora do despacho do evento: executar colocando e apagando refs
            // no meio dele nao e o lugar.
            if (const auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask([pitch]() {
                    if (auto* p = RE::PlayerCharacter::GetSingleton()) {
                        pitch ? Mount(p, "power") : Strike(p, "power");
                    }
                });
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    void Initialize()
    {
        auto& forms = F();
        forms = Forms{};
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler) {
            spdlog::error("Camp: TESDataHandler unavailable - camping disabled.");
            return;
        }

        // LookupForm<T> filtra pelo FormType EXATO de T, e TESBoundObject nao e
        // o FormType de record nenhum - o template devolvia null para toda
        // forma (a primeira rodada da Etapa C travou nisso). O nao-template
        // devolve a TESForm, e As<> converte por FormType (FormTraits.h).
        const auto bound = [handler](RE::FormID local, std::string_view plugin) -> RE::TESBoundObject* {
            auto* form = handler->LookupForm(local, plugin);
            return form ? form->As<RE::TESBoundObject>() : nullptr;
        };

        int missing = 0;
        for (const auto& entry : Mapper::CampCatalog()) {
            auto* kit = bound(entry.kit_local, LW_CAMP_PLUGIN_NAME);
            auto* placed = bound(entry.placed_local, LW_CAMP_PLUGIN_NAME);
            if (!kit || !placed) {
                ++missing;
                spdlog::warn("Camp: {} (kit {:03X}, placed {:03X}) not found in {}.", entry.editor_id, entry.kit_local,
                    entry.placed_local, LW_CAMP_PLUGIN_NAME);
                continue;
            }
            forms.kit_by_local[entry.kit_local] = kit;
            forms.placed_by_local[entry.placed_local] = placed;
            forms.kit_local_by_id[kit->GetFormID()] = entry.kit_local;
            forms.placed_local_by_id[placed->GetFormID()] = entry.placed_local;
            if (entry.kind == Mapper::CampPieceKind::Tent) {
                forms.tent_bases[placed->GetFormID()] = { entry.grade, entry.material };
            }
        }
        // Fase 5: the conjured shelters. Their tents go into tent_bases -
        // they shelter like any tent - and into conjured_bases for the rest;
        // NEVER into placed_local_by_id, which breaking camp reads (D099).
        int conjured_missing = 0;
        for (const auto& entry : Mapper::ConjuredShelterCatalog()) {
            auto& c = forms.conjured[static_cast<std::size_t>(entry.kind)];
            const auto global = [handler](std::uint32_t local) -> RE::TESGlobal* {
                return local ? handler->LookupForm<RE::TESGlobal>(local, LW_CORE_PLUGIN_NAME) : nullptr;
            };
            c.entry = &entry;
            c.tent = bound(entry.tent_local, LW_CORE_PLUGIN_NAME);
            c.bed = entry.bed_local ? bound(entry.bed_local, LW_CORE_PLUGIN_NAME) : nullptr;
            c.placed_at = global(entry.glob_placed_at);
            c.tent_ref = global(entry.glob_tent);
            c.bed_ref = global(entry.glob_bed);
            c.fire_ref = global(entry.glob_fire);
            c.ready = c.tent && c.placed_at && c.tent_ref && (entry.bed_local == 0 || (c.bed && c.bed_ref))
                && (!entry.campfire || c.fire_ref);
            if (!c.ready) {
                ++conjured_missing;
                spdlog::warn("Camp: conjured {} (tent {:03X}) not resolved in {}.", Mapper::ToString(entry.kind),
                    entry.tent_local, LW_CORE_PLUGIN_NAME);
                continue;
            }
            forms.tent_bases[c.tent->GetFormID()] = { entry.grade, entry.material };
            forms.conjured_bases[c.tent->GetFormID()] = entry.kind;
        }
        spdlog::info("Camp: {} of {} conjured shelters resolved.", Mapper::ConjuredShelterCatalog().size() - conjured_missing,
            Mapper::ConjuredShelterCatalog().size());

        forms.firewood = bound(kFirewood01, "Skyrim.esm");
        forms.campfire = bound(kCampfireLandBurning, "Skyrim.esm");
        forms.power_pitch = handler->LookupForm<RE::SpellItem>(LW_CAMP_POWER_PITCH, LW_CAMP_PLUGIN_NAME);
        forms.power_break = handler->LookupForm<RE::SpellItem>(LW_CAMP_POWER_BREAK, LW_CAMP_PLUGIN_NAME);

        forms.ready = missing == 0 && forms.firewood && forms.campfire && forms.power_pitch && forms.power_break;
        spdlog::info("Camp: {} of {} catalog entries resolved, firewood={} campfire={} powers={}/{} - {}.",
            Mapper::CampCatalog().size() - missing, Mapper::CampCatalog().size(), forms.firewood != nullptr,
            forms.campfire != nullptr, forms.power_pitch != nullptr, forms.power_break != nullptr,
            forms.ready ? "ready" : "DISABLED");

        if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
            events->AddEventSink<RE::TESSpellCastEvent>(SpellCastSink::GetSingleton());
            spdlog::info("Camp: TESSpellCastEvent sink registered.");
        }
    }

    void OnGameLoaded(const char* reason)
    {
        auto& forms = F();
        // O canal do harness executa quando o texto MUDA; a ordem que ja
        // estava no .ini antes da carga e passado, nao ordem nova.
        forms.order_primed = false;
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!forms.ready || !player) {
            return;
        }
        int added = 0;
        for (RE::SpellItem* power : { forms.power_pitch, forms.power_break }) {
            if (!player->HasSpell(power)) {
                player->AddSpell(power);
                ++added;
            }
        }
        spdlog::info("Camp: powers checked ({}), {} added.", reason, added);
    }

    void PollDebugOrder(RE::PlayerCharacter* player, const std::string& order)
    {
        auto& forms = F();
        if (!forms.order_primed) {
            forms.last_order = order;
            forms.order_primed = true;
            return;
        }
        if (order == forms.last_order) {
            return;
        }
        forms.last_order = order;
        const std::string_view verb = std::string_view(order).substr(0, order.find('/'));
        if (verb == "montar") {
            Mount(player, "debug");
        } else if (verb == "levantar") {
            Strike(player, "debug");
        } else if (verb == "kit") {
            GiveKit(player, order);
        } else if (!order.empty()) {
            spdlog::warn("CAMP order ignored: '{}' (expected montar/N, levantar/N or kit/N/<EditorID>)", order);
        }
    }

    void Mount(RE::PlayerCharacter* player, const char* source)
    {
        const auto& forms = F();
        if (!player || !forms.ready) {
            spdlog::info("CAMP mount refused source={} reason=forms_missing", source);
            return;
        }
        const auto& mapper = Config::Get().Mapper();
        const auto& thermal = Config::Get().Thermal();

        const auto group = Group(player, mapper);
        const auto placed = ScanPlaced(player, mapper);

        Mapper::MountRequest request;
        const RE::TESObjectCELL* cell = player->GetParentCell();
        request.interior = !cell || cell->IsInteriorCell();
        request.camp_nearby = Mapper::CampTentNearby(placed.pieces, mapper);
        for (int holder = 0; holder < static_cast<int>(group.size()); ++holder) {
            const auto counts = group[holder]->GetInventoryCounts([&](RE::TESBoundObject& object) {
                return &object == forms.firewood || forms.kit_local_by_id.contains(object.GetFormID());
            });
            for (const auto& [object, count] : counts) {
                if (count <= 0) {
                    continue;
                }
                if (object == forms.firewood) {
                    request.firewood.push_back({ holder, count });
                } else if (const auto it = forms.kit_local_by_id.find(object->GetFormID()); it != forms.kit_local_by_id.end()) {
                    request.kits.push_back({ it->second, holder, count });
                }
            }
        }

        // O material pelo modelo (D037): o encanamento inteiro com cada
        // candidato, a partir do estado termico de agora.
        const Mapper::Harvest harvest = Reader::Get().Harvest(player, mapper);
        const Mapper::ActorThermalState state = Tick::PlayerState();
        const Mapper::CellTemperatureState cells = Tick::CellsSnapshot();
        const auto plan = Mapper::PlanMount(request, mapper, [&](const Mapper::Shelter& shelter, bool with_campfire) {
            return Mapper::ScoreShelterByModel(shelter, with_campfire, harvest, state, cells, mapper, thermal);
        });

        if (plan.refusal != Mapper::MountRefusal::None) {
            spdlog::info("CAMP mount refused source={} reason={} group={} kits={} firewood_holders={}", source,
                Mapper::ToString(plan.refusal), group.size(), request.kits.size(), request.firewood.size());
            Notify(plan.refusal == Mapper::MountRefusal::AlreadyCamped ? "You have already made camp here."
                   : plan.refusal == Mapper::MountRefusal::Interior    ? "You cannot make camp indoors."
                                                                       : "You have nothing to make camp with.");
            return;
        }

        const float heading = player->GetAngleZ();
        Mapper::Shelter tent_shelter;
        std::string tent_id = "-";
        int tent_holder = -1;
        if (plan.tent) {
            const auto& entry = *plan.tent->entry;
            if (Place(player, forms.placed_by_local.at(entry.placed_local), Mapper::PlaceTent(heading), true)) {
                group[plan.tent->holder]->RemoveItem(forms.kit_by_local.at(entry.kit_local), 1,
                    RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                tent_shelter = { entry.grade, entry.material };
                tent_id = entry.editor_id;
                tent_holder = plan.tent->holder;
            }
        }

        int firewood_used = 0;
        bool campfire = false;
        if (plan.campfire && Place(player, forms.campfire, Mapper::PlaceCampfire(heading, tent_shelter, mapper), false)) {
            for (const auto& take : plan.firewood_takes) {
                group[take.holder]->RemoveItem(forms.firewood, take.count, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                firewood_used += take.count;
            }
            campfire = true;
        }

        int stations = 0;
        std::string station_ids;
        for (std::size_t i = 0; i < plan.stations.size(); ++i) {
            const auto& take = plan.stations[i];
            const auto& entry = *take.entry;
            // A permanente persiste: levantar precisa acha-la de novo. A
            // descartavel fica no chao, e nao ha motivo para pesar no save.
            if (Place(player, forms.placed_by_local.at(entry.placed_local),
                    Mapper::PlaceStation(heading, static_cast<int>(i), tent_shelter, mapper), entry.permanent)) {
                group[take.holder]->RemoveItem(forms.kit_by_local.at(entry.kit_local), 1,
                    RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                ++stations;
                station_ids += (station_ids.empty() ? "" : ",") + std::string(entry.editor_id);
            }
        }

        spdlog::info("CAMP mount source={} tent={} holder={} materials={} campfire={:d} firewood={} stations={} [{}] group={} heading={:.3f}",
            source, tent_id, tent_holder, Describe(plan.material_scores), campfire, firewood_used, stations,
            station_ids.empty() ? "-" : station_ids, group.size(), heading);
        Notify("You make camp.");
    }

    void Strike(RE::PlayerCharacter* player, const char* source)
    {
        const auto& forms = F();
        if (!player || !forms.ready) {
            spdlog::info("CAMP strike refused source={} reason=forms_missing", source);
            return;
        }
        const auto& mapper = Config::Get().Mapper();
        const auto placed = ScanPlaced(player, mapper);
        const auto plan = Mapper::PlanStrike(placed.pieces, mapper);
        if (plan.back_to_player.empty()) {
            spdlog::info("CAMP strike refused source={} reason=nothing_nearby left_behind={}", source, plan.left_behind.size());
            Notify("There is no camp of yours to break here.");
            return;
        }

        std::string ids;
        for (const auto& item : plan.back_to_player) {
            RE::TESObjectREFR* ref = placed.refs[item.index];
            player->AddObjectToContainer(forms.kit_by_local.at(item.entry->kit_local), nullptr, 1, nullptr);
            ref->Disable();
            ref->SetDelete(true);
            ids += (ids.empty() ? "" : ",") + std::string(item.entry->editor_id);
        }
        spdlog::info("CAMP strike source={} back={} [{}] left_behind={}", source, plan.back_to_player.size(), ids,
            plan.left_behind.size());
        Notify("You break camp.");
    }
}
