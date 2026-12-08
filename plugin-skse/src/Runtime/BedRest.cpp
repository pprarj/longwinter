#include "Runtime/BedRest.h"

#include "Mapper/CampPluginIds.inc"
#include "Runtime/CampPersistence.h"
#include "Runtime/Config.h"
#include "Runtime/Rescue.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace Longwinter::Runtime::BedRest
{
    namespace
    {
        using Phase = Mapper::BedRestPhase;
        using Action = Mapper::BedRestAction;

        struct CameraView
        {
            RE::NiPointer<RE::NiNode> root;
            RE::CameraState mode = RE::CameraState::kTotal;
        };

        struct Rest
        {
            RE::FormID marker = 0;
            RE::ObjectRefHandle bed;
            RE::ObjectRefHandle tent;
            RE::ObjectRefHandle mat;
            RE::NiPointer<RE::NiNode> third_person_root;
            RE::NiPointer<RE::NiNode> next_camera;
            CameraView sleep_view;
            Mapper::TentChoice choice = Mapper::TentChoice::Stay;
            std::optional<Mapper::TentChoice> next;
            Phase phase = Phase::Loading;
            float elapsed = 0.0f;
            bool exit = false;
            bool recovered = false;
            bool entry_accepted = false;
        };

        Rest g_rest;
        bool g_check_load = false;
        std::optional<Continuation> g_continuation;
        struct SleepHandoff
        {
            Continuation target;
            RE::FormID source;
            RE::FormID destination;
            bool recovered;
            RE::FormID release_cell;
            CameraView view;
            Mapper::BedSleepProgress progress;
        };
        std::optional<SleepHandoff> g_sleep;
        constexpr auto kDirectSleepHint = "Once standing, activate your bedroll and choose Go to Bed.";

        RE::TESFurniture* Base(std::uint32_t local)
        {
            auto* handler = RE::TESDataHandler::GetSingleton();
            return handler ? handler->LookupForm<RE::TESFurniture>(local, LW_CORE_PLUGIN_NAME) : nullptr;
        }

        bool Live(const RE::TESObjectREFR* ref)
        {
            return ref && !ref->IsDisabled() && !ref->IsDeleted() && !ref->IsMarkedForDeletion();
        }

        bool IsMarker(const RE::TESObjectREFR* ref)
        {
            const auto* base = ref && ref->IsDynamicForm() ? ref->GetBaseObject() : nullptr;
            return base && (base == Base(LW_BED_REST_SIT) || base == Base(LW_BED_REST_LIE));
        }

        bool Interrupted(const RE::PlayerCharacter& player)
        {
            const auto* state = player.AsActorState();
            return Rescue::Active() || player.IsDead() || player.IsInCombat() || player.IsInKillMove() ||
                player.IsOnMount() || !state || state->IsSwimming() || state->IsWeaponDrawn();
        }

        bool OwnsView(const CameraView& view, const RE::PlayerCamera* camera, const RE::PlayerCharacter& player)
        {
            return view.root && camera && camera->cameraRoot == view.root && camera->cameraTarget.get().get() == &player;
        }

        CameraView ReadView(const RE::PlayerCamera* camera, const RE::PlayerCharacter& player)
        {
            if (!camera || !camera->cameraRoot || camera->cameraTarget.get().get() != &player) {
                return {};
            }
            if (camera->IsInFirstPerson()) {
                return { camera->cameraRoot, RE::CameraState::kFirstPerson };
            }
            if (camera->IsInThirdPerson()) {
                return { camera->cameraRoot, RE::CameraState::kThirdPerson };
            }
            return {};
        }

        void FinishSleep(const char* outcome, bool fallback = false)
        {
            if (!g_sleep) {
                return;
            }
            spdlog::info("CAMP bed sleep handoff source={:08X} bed={:08X} result={} attempted={} elapsed={:.2f}",
                g_sleep->source, g_sleep->destination, outcome, g_sleep->progress.attempted, g_sleep->progress.elapsed);
            g_sleep.reset();
            if (fallback) {
                RE::SendHUDMessage::ShowHUDMessage(kDirectSleepHint);
            }
        }

        void AbortSleepBeforeRelease(const char* outcome, bool notify)
        {
            if (g_rest.next == Mapper::TentChoice::Sleep) {
                g_rest.next.reset();
                spdlog::info("CAMP bed sleep handoff source={:08X} result={} attempted=false", g_rest.marker, outcome);
                if (notify) {
                    RE::SendHUDMessage::ShowHUDMessage(kDirectSleepHint);
                }
            }
        }

        struct SleepMenuSink final : RE::BSTEventSink<RE::MenuOpenCloseEvent>
        {
            RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* event,
                RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
            {
                if (g_sleep && g_sleep->progress.attempted && event && event->opening &&
                    std::string_view(event->menuName.c_str()) == RE::SleepWaitMenu::MENU_NAME) {
                    const auto* player = RE::PlayerCharacter::GetSingleton();
                    auto* ui = RE::UI::GetSingleton();
                    const auto menu = ui ? ui->GetMenu<RE::SleepWaitMenu>() : RE::GPtr<RE::SleepWaitMenu>{};
                    const auto occupied = player ? player->GetOccupiedFurniture().get() : RE::NiPointer<RE::TESObjectREFR>{};
                    if (player && menu && Mapper::ConfirmsBedSleep(g_sleep->destination,
                            occupied ? occupied->GetFormID() : 0, false, menu->GetRuntimeData().isSleeping) &&
                        Live(g_sleep->target.bed.get().get()) &&
                        Live(g_sleep->target.tent.get().get())) {
                        FinishSleep("sleep_menu");
                    }
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        void UpdateSleepHandoff(RE::PlayerCharacter& player, float delta)
        {
            if (!g_sleep) {
                return;
            }
            const auto bed = g_sleep->target.bed.get();
            const auto tent = g_sleep->target.tent.get();
            const auto occupied = player.GetOccupiedFurniture().get();
            const auto* state = player.AsActorState();
            const auto* cell = bed ? bed->GetParentCell() : nullptr;
            const auto* player_cell = player.GetParentCell();
            const bool same_cell = player_cell && player_cell->GetFormID() == g_sleep->release_cell;
            const bool live = Live(bed.get()) && Live(tent.get()) && bed->Is3DLoaded() && tent->Is3DLoaded() &&
                cell && cell->IsAttached() && player.GetWorldspace() == bed->GetWorldspace() &&
                (!cell->IsInteriorCell() || cell == player_cell) &&
                player.GetPosition().GetDistance(bed->GetPosition()) <= 160.0f;
            const bool same_bed = occupied && occupied.get() == bed.get();
            const bool legitimate_occupation = !occupied || (g_sleep->progress.attempted && same_bed);
            const bool valid = live && (same_cell || (g_sleep->progress.attempted && player_cell == cell)) &&
                legitimate_occupation && !Interrupted(player) && !g_rest.marker;
            auto* ui = RE::UI::GetSingleton();
            const auto* map = RE::ControlMap::GetSingleton();
            auto* camera = RE::PlayerCamera::GetSingleton();
            const bool control_camera = camera && camera->cameraTarget.get().get() == &player &&
                (camera->IsInFirstPerson() || camera->IsInThirdPerson());
            const bool free = state && state->GetSitSleepState() == RE::SIT_SLEEP_STATE::kNormal && !occupied &&
                !player.IsMoving() && !player.IsSneaking();
            const bool game_view = ui && !ui->GameIsPaused() &&
                !ui->IsItemMenuOpen() && !ui->IsApplicationMenuOpen() && !ui->IsMenuOpen(RE::MessageBoxMenu::MENU_NAME);
            const auto* controller = g_sleep->recovered && !g_sleep->progress.attempted ? player.GetCharController() : nullptr;
            const bool on_ground = controller && controller->context.currentState == RE::hkpCharacterStateType::kOnGround;
            const bool movement_owned = controller && player.GetPlayerControls();
            const bool standing = free && on_ground && !player.IsInMidair() && !player.IsInRagdollState();
            const bool controls = free && control_camera && game_view && map && map->IsMovementControlsEnabled() &&
                map->IsLookingControlsEnabled() && map->IsActivateControlsEnabled() && (!g_sleep->recovered || movement_owned);
            const bool furniture_camera = camera && camera->currentState && camera->currentState->id == RE::CameraState::kFurniture;
            const bool restore_view = game_view && furniture_camera && OwnsView(g_sleep->view, camera, player);
            const bool native_sleep = Mapper::ConfirmsBedSleep(g_sleep->destination, occupied ? occupied->GetFormID() : 0,
                state && state->GetSitSleepState() == RE::SIT_SLEEP_STATE::kIsSleeping, false);
            switch (Mapper::StepBedSleepHandoff(g_sleep->progress,
                { valid, g_sleep->recovered, controls, native_sleep, standing, restore_view }, delta)) {
            case Mapper::BedSleepAction::Wait:
                break;
            case Mapper::BedSleepAction::RestoreCamera: {
                // After an exact release, restore only the view recorded on the source marker.
                const auto mode = g_sleep->view.mode;
                if (mode == RE::CameraState::kFirstPerson) {
                    camera->ForceFirstPerson();
                } else if (mode == RE::CameraState::kThirdPerson) {
                    camera->ForceThirdPerson();
                }
                const auto after = camera->currentState ? static_cast<int>(camera->currentState->id) : -1;
                spdlog::info("CAMP bed sleep handoff source={:08X} bed={:08X} result=camera_requested mode={} state_after={}",
                    g_sleep->source, g_sleep->destination, static_cast<int>(mode), after);
                break;
            }
            case Mapper::BedSleepAction::Activate: {
                // Sleep/Wait pauses the frame hook, so confirm that route on menu open.
                static SleepMenuSink sink;
                static bool registered = false;
                if (!registered) {
                    ui->AddEventSink(&sink);
                    registered = true;
                }
                g_continuation = g_sleep->target;
                spdlog::info("CAMP bed sleep handoff source={:08X} bed={:08X} result=controls_ready stable={:.2f} recovered={}",
                    g_sleep->source, g_sleep->destination, g_sleep->progress.stable, g_sleep->recovered);
                break;
            }
            case Mapper::BedSleepAction::Confirm:
                FinishSleep("native_sleep");
                break;
            case Mapper::BedSleepAction::Fallback:
                if (g_sleep->recovered && !g_sleep->progress.attempted) {
                    spdlog::info("CAMP bed sleep recovery source={:08X} valid={} cell_same={} free={} grounded={} mover={} camera={} controls={}",
                        g_sleep->source, valid, same_cell, free, on_ground, movement_owned, control_camera, controls);
                }
                FinishSleep(!valid ? "target_or_player_changed" : g_sleep->progress.attempted ? "no_native_confirmation" :
                    g_sleep->recovered ? "recovery_not_ready" : "controls_not_ready", true);
                break;
            }
        }

        bool CanEnter(const RE::PlayerCharacter& player)
        {
            const auto* state = player.AsActorState();
            const auto* map = RE::ControlMap::GetSingleton();
            auto* ui = RE::UI::GetSingleton();
            return !Interrupted(player) && state && state->GetSitSleepState() == RE::SIT_SLEEP_STATE::kNormal &&
                !player.IsMoving() && !player.IsSneaking() && !player.GetOccupiedFurniture() &&
                ui && !ui->GameIsPaused() && map && map->IsActivateControlsEnabled();
        }

        void To(Phase phase)
        {
            g_rest.phase = phase;
            g_rest.elapsed = 0.0f;
        }

        void ReturnCamera(RE::PlayerCharacter& player, const RE::TESObjectREFR& marker,
            const Mapper::BedRestObservation& reading)
        {
            if (!g_rest.third_person_root || g_rest.phase != Phase::Resting) {
                return;
            }
            auto* camera = RE::PlayerCamera::GetSingleton();
            const auto target = camera ? camera->cameraTarget.get() : RE::NiPointer<RE::Actor>{};
            auto* ui = RE::UI::GetSingleton();
            const auto* map = RE::ControlMap::GetSingleton();
            const bool same = camera && camera->cameraRoot.get() == g_rest.third_person_root.get() &&
                target.get() == &player;
            const bool furniture = camera && camera->currentState && camera->currentState->id == RE::CameraState::kFurniture;
            const bool looking = ui && !ui->GameIsPaused() && !ui->IsItemMenuOpen() && !ui->IsApplicationMenuOpen() &&
                map && map->IsLookingControlsEnabled();
            if (Mapper::BedRestCanReturnCamera(g_rest.phase, reading, same, furniture, looking)) {
                camera->ForceThirdPerson();
                const auto after = camera->currentState ? static_cast<int>(camera->currentState->id) : -1;
                spdlog::info("CAMP bed camera marker={:08X} from=furniture requested=third_person state_after={}",
                    g_rest.marker, after);
                const auto mat = g_rest.mat.get();
                LogFrame("awake_camera", player, marker, mat.get());
            } else if (Config::Get().Debug().dump_tick) {
                spdlog::info("CAMP bed camera marker={:08X} skipped same={} furniture={} looking={} occupied={} ready={} stop={}",
                    g_rest.marker, same, furniture, looking, reading.occupied, reading.marker_ready, reading.stop);
            }
            // A single observation once the owned pose is stable. Never force
            // again if another system changed the camera or took the controls.
            g_rest.third_person_root.reset();
        }

        void Retire(RE::TESObjectREFR* marker, const char* reason)
        {
            spdlog::info("CAMP bed pose release marker={:08X} reason={}", g_rest.marker, reason);
            if (Live(marker)) {
                marker->Disable();
                marker->SetDelete(true);
            }
            CampPersistence::SetBedRestMarker(0);
            g_rest = {};
        }

        void RecoverSavedMarker(RE::PlayerCharacter& player)
        {
            g_check_load = false;
            const auto occupied = player.GetOccupiedFurniture().get();
            const auto saved_id = CampPersistence::BedRestMarker();
            const auto* saved = RE::TESForm::LookupByID<RE::TESObjectREFR>(saved_id);
            const auto* marker = IsMarker(occupied.get()) ? occupied.get() : IsMarker(saved) ? saved : nullptr;
            if (!marker) {
                CampPersistence::SetBedRestMarker(0);
                return;
            }
            g_rest.marker = marker->GetFormID();
            To(Phase::Reloading);
            CampPersistence::SetBedRestMarker(g_rest.marker);
            spdlog::info("CAMP bed pose reload marker={:08X} has_cosave={}", g_rest.marker, saved_id != 0);
        }
    }

    bool Available()
    {
        return Base(LW_BED_REST_SIT) && Base(LW_BED_REST_LIE);
    }

    bool Start(RE::PlayerCharacter& player, RE::TESObjectREFR& bed, RE::TESObjectREFR& tent,
        RE::TESObjectREFR& mat, const Mapper::LaidPiece& placement, Mapper::TentChoice choice,
        RE::NiPointer<RE::NiNode> carried_camera)
    {
        if (g_rest.marker || Interrupted(player) || player.GetOccupiedFurniture() ||
            !placement.support_z || !Live(&bed) || !Live(&tent)) {
            return false;
        }
        auto* cell = bed.GetParentCell();
        if (!cell || !cell->IsAttached()) {
            return false;
        }
        auto* furniture = Base(choice == Mapper::TentChoice::Sit ? LW_BED_REST_SIT : LW_BED_REST_LIE);
        if (!furniture) {
            return false;
        }
        const auto marker = bed.PlaceObjectAtMe(furniture, true);
        if (!marker) {
            return false;
        }
        CancelSleepHandoff();
        const RE::NiPoint3 position{ placement.x, placement.y, *placement.support_z };
        marker->SetPosition(position);
        marker->SetAngle({ 0.0f, 0.0f, placement.angle_z });
        marker->Update3DPosition(true);
        g_rest.marker = marker->GetFormID();
        g_rest.bed = bed.CreateRefHandle();
        g_rest.tent = tent.CreateRefHandle();
        g_rest.mat = mat.CreateRefHandle();
        g_rest.third_person_root = std::move(carried_camera);
        g_rest.choice = choice;
        CampPersistence::SetBedRestMarker(g_rest.marker);
        To(Phase::Loading);
        spdlog::info("CAMP bed pose request choice={} bed={:08X} marker={:08X} xyz=({:.1f},{:.1f},{:.1f}) yaw={:.3f}",
            Mapper::ToString(choice), bed.GetFormID(), g_rest.marker, position.x, position.y, position.z, placement.angle_z);
        return true;
    }

    void Load()
    {
        g_rest = {};
        g_check_load = true;
        g_continuation.reset();
        g_sleep.reset();
    }

    void Update(RE::PlayerCharacter* player, float delta)
    {
        if ((!g_check_load && !g_rest.marker && !g_sleep) || !player || !player->Is3DLoaded()) {
            return;
        }
        UpdateSleepHandoff(*player, delta);
        if (g_check_load) {
            RecoverSavedMarker(*player);
        }
        if (!g_rest.marker) {
            return;
        }
        auto* marker = RE::TESForm::LookupByID<RE::TESObjectREFR>(g_rest.marker);
        if (!Live(marker) || !IsMarker(marker)) {
            AbortSleepBeforeRelease("missing_source", true);
            Retire(nullptr, "missing_marker");
            return;
        }
        if (g_rest.third_person_root || g_rest.next_camera) {
            const auto* camera = RE::PlayerCamera::GetSingleton();
            if (camera && camera->IsInFirstPerson()) {
                g_rest.third_person_root.reset();
                g_rest.next_camera.reset();
            }
        }

        const auto occupied = player->GetOccupiedFurniture().get();
        const auto* state = player->AsActorState();
        const auto sit_state = state ? state->GetSitSleepState() : RE::SIT_SLEEP_STATE::kNormal;
        const bool seated = sit_state == RE::SIT_SLEEP_STATE::kIsSitting;
        const bool ours = occupied.get() == marker;
        const bool detached = !ours && (occupied || sit_state == RE::SIT_SLEEP_STATE::kNormal);
        const auto tent = g_rest.tent.get();
        const bool live_tent = Live(tent.get()) && tent->Is3DLoaded();
        const auto* cell = marker->GetParentCell();
        const bool ready = marker->Is3DLoaded() && cell && cell->IsAttached();
        const bool start_ok = g_rest.phase != Phase::Loading || CanEnter(*player);
        const bool interrupted = Interrupted(*player);
        if (interrupted || !live_tent) {
            AbortSleepBeforeRelease("target_or_player_changed", true);
            g_rest.next.reset();
            g_rest.next_camera.reset();
        }
        g_rest.exit |= interrupted || !start_ok ||
            (g_rest.phase != Phase::Reloading && g_rest.phase != Phase::Leaving && !live_tent);
        g_rest.elapsed += std::clamp(delta, 0.0f, 0.2f);
        if (g_rest.phase == Phase::Leaving && g_rest.elapsed >= 5.2f && !detached) {
            AbortSleepBeforeRelease("release_not_confirmed", true);
        }

        const Mapper::BedRestObservation reading{ g_rest.elapsed, ready, ours, seated, detached, g_rest.exit };
        ReturnCamera(*player, *marker, reading);
        const auto action = Mapper::StepBedRest(g_rest.phase, reading);
        switch (action) {
        case Action::Enter: {
            To(Phase::Entering);
            const auto* camera = RE::PlayerCamera::GetSingleton();
            g_rest.sleep_view = ReadView(camera, *player);
            const bool carried = static_cast<bool>(g_rest.third_person_root);
            const auto mode = camera && camera->currentState ? static_cast<int>(camera->currentState->id) : -1;
            if (camera && camera->cameraRoot && Mapper::BedRestKeepEntryCamera(
                    camera->cameraTarget.get().get() == player, camera->IsInThirdPerson(),
                    camera->currentState && camera->currentState->id == RE::CameraState::kFurniture,
                    camera->cameraRoot == g_rest.third_person_root)) {
                g_rest.third_person_root = camera->cameraRoot;
            } else {
                g_rest.third_person_root.reset();
            }
            g_rest.entry_accepted = marker->ActivateRef(player, 0, nullptr, 0, false);
            if (!g_rest.entry_accepted) {
                g_rest.third_person_root.reset();
            }
            spdlog::info("CAMP bed pose activate marker={:08X} accepted={} camera_entry={} carried={} camera_pending={}",
                g_rest.marker, g_rest.entry_accepted, mode, carried, static_cast<bool>(g_rest.third_person_root));
            break;
        }
        case Action::Rest: {
            To(Phase::Resting);
            spdlog::info("CAMP bed pose seated marker={:08X}", g_rest.marker);
            const auto mat = g_rest.mat.get();
            LogFrame("awake_pose", *player, *marker, mat.get());
            break;
        }
        case Action::Leave: {
            To(Phase::Leaving);
            g_rest.third_person_root.reset();
            const bool accepted = sit_state == RE::SIT_SLEEP_STATE::kWantToStand ||
                marker->ActivateRef(player, 0, nullptr, 0, false);
            spdlog::info("CAMP bed pose stand marker={:08X} accepted={} state_before={} state_after={}",
                g_rest.marker, accepted, static_cast<int>(sit_state), state ? static_cast<int>(state->GetSitSleepState()) : -1);
            break;
        }
        case Action::Retire:
            if (const auto next = Mapper::BedRestAfterRelease(g_rest.phase, g_rest.next,
                    !occupied && sit_state == RE::SIT_SLEEP_STATE::kNormal)) {
                Continuation target{ g_rest.bed, g_rest.tent, *next, std::move(g_rest.next_camera) };
                if (*next == Mapper::TentChoice::Sleep) {
                    const auto bed = g_rest.bed.get();
                    const auto* player_cell = player->GetParentCell();
                    g_sleep = SleepHandoff{ std::move(target), g_rest.marker, bed ? bed->GetFormID() : 0, g_rest.recovered,
                        player_cell ? player_cell->GetFormID() : 0, std::move(g_rest.sleep_view), {} };
                    spdlog::info("CAMP bed sleep handoff source={:08X} bed={:08X} result=released recovered={}",
                        g_sleep->source, g_sleep->destination, g_sleep->recovered);
                } else {
                    g_continuation = std::move(target);
                }
            } else {
                AbortSleepBeforeRelease("release_not_confirmed", true);
            }
            Retire(marker, g_rest.phase == Phase::Loading || g_rest.phase == Phase::Entering ? "no_entry" : "unoccupied");
            break;
        case Action::Recover:
            // A failed furniture exit can be broken by moving to the same
            // loaded anchor. Never move a different actor or cross cells.
            if (!g_rest.recovered && ready && cell == player->GetParentCell() &&
                player->GetPosition().GetDistance(marker->GetPosition()) < 150.0f &&
                !Interrupted(*player)) {
                const auto* camera = RE::PlayerCamera::GetSingleton();
                const auto mode = camera && camera->currentState ? static_cast<int>(camera->currentState->id) : -1;
                if (!OwnsView(g_rest.sleep_view, camera, *player) || !camera->currentState ||
                    (camera->currentState->id != g_rest.sleep_view.mode && camera->currentState->id != RE::CameraState::kFurniture)) {
                    g_rest.sleep_view = {};
                }
                g_rest.recovered = true;
                player->MoveTo(marker);
                spdlog::warn("CAMP bed pose recovery marker={:08X} state_before={} camera_before={} saved_view={}", g_rest.marker,
                    static_cast<int>(sit_state), mode, static_cast<int>(g_rest.sleep_view.mode));
            }
            break;
        case Action::Wait:
            break;
        }
    }

    void ObserveInput(const RE::InputEvent* inputs)
    {
        if (!g_sleep && g_rest.phase != Phase::Resting && g_rest.phase != Phase::Entering && g_rest.phase != Phase::Leaving) {
            return;
        }
        auto* ui = RE::UI::GetSingleton();
        const auto* events = RE::UserEvents::GetSingleton();
        const auto* map = RE::ControlMap::GetSingleton();
        if (!ui || ui->GameIsPaused() || ui->IsItemMenuOpen() || ui->IsApplicationMenuOpen() || !events || !map) {
            return;
        }
        for (auto* e = inputs; e; e = e->next) {
            if (const auto* stick = e->AsThumbstickEvent(); stick && stick->IsLeft() &&
                std::hypot(stick->xValue, stick->yValue) >= 0.25f) {
                CancelSleepHandoff();
                g_rest.exit = true;
                g_rest.next.reset();
                g_rest.next_camera.reset();
                return;
            }
            const auto* button = e->AsButtonEvent();
            if (!button || !button->IsPressed()) {
                continue;
            }
            const std::string_view mapped(button->GetUserEvent().c_str());
            const auto event = mapped.empty() ? map->GetUserEventName(button->GetIDCode(), button->GetDevice()) : mapped;
            if (button->IsDown() && (g_sleep || g_rest.next == Mapper::TentChoice::Sleep) &&
                (event == events->jump.c_str() || event == events->activate.c_str() || event == events->wait.c_str())) {
                CancelSleepHandoff();
                continue;
            }
            if (event == events->togglePOV.c_str()) {
                g_rest.third_person_root.reset();
                g_rest.next_camera.reset();
                if (button->IsDown()) {
                    g_rest.sleep_view = {};
                    if (g_sleep) {
                        g_sleep->view = {};
                    }
                }
                continue;
            }
            if (event == events->forward.c_str() || event == events->back.c_str() ||
                event == events->strafeLeft.c_str() || event == events->strafeRight.c_str()) {
                CancelSleepHandoff();
                g_rest.exit = true;
                g_rest.next.reset();
                g_rest.next_camera.reset();
                return;
            }
        }
    }

    FurnitureUse ReadUse(RE::FormID furniture, bool in_furniture_transition)
    {
        auto marker = g_rest.marker;
        if (!marker && g_check_load) {
            const auto* occupied = furniture ? RE::TESForm::LookupByID<RE::TESObjectREFR>(furniture) : nullptr;
            marker = IsMarker(occupied) ? furniture : CampPersistence::BedRestMarker();
        }
        const auto* ref = marker ? RE::TESForm::LookupByID<RE::TESObjectREFR>(marker) : nullptr;
        const bool preparing = g_rest.marker && g_rest.phase == Phase::Loading && !g_rest.exit && !furniture;
        if (!Live(ref) || !IsMarker(ref) || (!preparing &&
            !Mapper::BedRestInUse(g_rest.marker ? g_rest.phase : Phase::Reloading, g_rest.entry_accepted,
                furniture == marker, furniture && furniture != marker, in_furniture_transition))) {
            return {};
        }
        const auto tent = g_rest.tent.get();
        return { marker, Live(tent.get()) ? tent->GetFormID() : 0 };
    }

    std::optional<Menu> ActiveMenu()
    {
        if (!g_rest.marker || g_rest.phase != Phase::Resting || g_rest.exit) {
            return std::nullopt;
        }
        const auto* player = RE::PlayerCharacter::GetSingleton();
        const auto* state = player ? player->AsActorState() : nullptr;
        if (!state || state->GetSitSleepState() != RE::SIT_SLEEP_STATE::kIsSitting) {
            return std::nullopt;
        }
        const auto occupied = player->GetOccupiedFurniture().get();
        if (occupied && occupied->GetFormID() != g_rest.marker) {
            return std::nullopt;
        }
        return Menu{ g_rest.marker, g_rest.choice == Mapper::TentChoice::Sit ?
            Mapper::CampMenu::Sitting : Mapper::CampMenu::LyingDown };
    }

    void Choose(RE::FormID marker, Mapper::TentChoice choice)
    {
        const auto menu = ActiveMenu();
        if (!menu || menu->marker != marker) {
            return;
        }
        const auto options = Mapper::CampMenuChoices(menu->kind);
        if (std::ranges::find(options, choice) == options.end() || choice == Mapper::TentChoice::Stay) {
            return;
        }
        if (Mapper::IsBedRestFollowUp(choice)) {
            g_rest.next = choice;
            const auto* player = RE::PlayerCharacter::GetSingleton();
            const auto* camera = RE::PlayerCamera::GetSingleton();
            const auto occupied = player ? player->GetOccupiedFurniture().get() : RE::NiPointer<RE::TESObjectREFR>{};
            if (choice == Mapper::TentChoice::Sleep) {
                if (!occupied || occupied->GetFormID() != marker) {
                    g_rest.sleep_view = {};
                } else if (auto view = ReadView(camera, *player); view.root) {
                    g_rest.sleep_view = std::move(view);
                } else if (!OwnsView(g_rest.sleep_view, camera, *player) || !camera->currentState ||
                    camera->currentState->id != RE::CameraState::kFurniture) {
                    g_rest.sleep_view = {};
                }
            } else if (occupied && occupied->GetFormID() == marker && camera && camera->IsInThirdPerson() &&
                camera->cameraTarget.get().get() == player) {
                g_rest.next_camera = camera->cameraRoot;
            }
        }
        g_rest.exit = true;
    }

    std::optional<Continuation> TakeContinuation()
    {
        return std::exchange(g_continuation, std::nullopt);
    }

    void ReportSleepActivation(RE::FormID bed, bool accepted)
    {
        if (g_sleep && (!bed || g_sleep->destination == bed) && !accepted) {
            FinishSleep("activation_refused", true);
        }
    }

    void CancelSleepHandoff()
    {
        AbortSleepBeforeRelease("cancelled_by_player", false);
        FinishSleep("cancelled_by_player");
        if (g_continuation && g_continuation->choice == Mapper::TentChoice::Sleep) {
            g_continuation.reset();
        }
    }

    void LogFrame(const char* event, const RE::PlayerCharacter& player, const RE::TESObjectREFR& furniture,
        const RE::TESObjectREFR* mat)
    {
        if (!Config::Get().Debug().dump_tick) {
            return;
        }
        const auto* camera = RE::PlayerCamera::GetSingleton();
        const auto at = furniture.GetPosition();
        const auto angle = furniture.GetAngle();
        const auto actor = player.GetPosition();
        const auto eye = camera && camera->cameraRoot ? camera->cameraRoot->world.translate : RE::NiPoint3{};
        const auto mode = camera && camera->currentState ? static_cast<int>(camera->currentState->id) : -1;
        auto* root = player.Get3D(false);
        const auto* head = root ? root->GetObjectByName(RE::BSFixedString("NPC Head [Head]")) : nullptr;
        const auto* pelvis = root ? root->GetObjectByName(RE::BSFixedString("NPC Pelvis [Pelv]")) : nullptr;
        const auto head_pos = head ? head->world.translate : RE::NiPoint3{};
        const auto pelvis_pos = pelvis ? pelvis->world.translate : RE::NiPoint3{};
        spdlog::info("CAMP bed frame event={} furniture={:08X} camera_state={} camera_root=({:.1f},{:.1f},{:.1f}) "
                     "actor=({:.1f},{:.1f},{:.1f}) anchor=({:.1f},{:.1f},{:.1f}) pitch={:.3f} yaw={:.3f} "
                     "head={:d}/({:.1f},{:.1f},{:.1f}) pelvis={:d}/({:.1f},{:.1f},{:.1f})",
            event, furniture.GetFormID(), mode, eye.x, eye.y, eye.z, actor.x, actor.y, actor.z,
            at.x, at.y, at.z, angle.x, angle.z, head != nullptr, head_pos.x, head_pos.y, head_pos.z,
            pelvis != nullptr, pelvis_pos.x, pelvis_pos.y, pelvis_pos.z);

        const auto* surface = Live(mat) ? mat->Get3D() : nullptr;
        if (!surface || !std::isfinite(surface->world.scale) || surface->world.scale <= 0.0f) {
            if (mat) {
                spdlog::info("CAMP bed fit event={} furniture={:08X} art={:08X} result=mesh_unavailable",
                    event, furniture.GetFormID(), mat->GetFormID());
            }
            return;
        }
        const auto& frame = surface->world;
        const auto local = frame.rotate.Transpose();
        const std::array<const RE::NiAVObject*, 7> bones{ root, head, pelvis,
            root ? root->GetObjectByName(RE::BSFixedString("NPC L Foot [Lft ]")) : nullptr,
            root ? root->GetObjectByName(RE::BSFixedString("NPC R Foot [Rft ]")) : nullptr,
            root ? root->GetObjectByName(RE::BSFixedString("NPC L Toe0 [LToe]")) : nullptr,
            root ? root->GetObjectByName(RE::BSFixedString("NPC R Toe0 [RToe]")) : nullptr };
        constexpr std::array names{ "root", "head", "pelvis", "left_foot", "right_foot", "left_toe", "right_toe" };
        spdlog::info("CAMP bed fit event={} furniture={:08X} base={:08X} art={:08X} art_base={:08X} scale={:.3f}",
            event, furniture.GetFormID(), furniture.GetBaseObject() ? furniture.GetBaseObject()->GetFormID() : 0,
            mat->GetFormID(), mat->GetBaseObject() ? mat->GetBaseObject()->GetFormID() : 0, frame.scale);
        for (std::size_t i = 0; i < bones.size(); ++i) {
            const auto* node = bones[i];
            const auto point = node ? (local * (node->world.translate - frame.translate)) / frame.scale : RE::NiPoint3{};
            spdlog::info("CAMP bed fit art={:08X} bone={} present={} local=({:.2f},{:.2f},{:.2f})",
                mat->GetFormID(), names[i], node != nullptr, point.x, point.y, point.z);
        }
    }
}
