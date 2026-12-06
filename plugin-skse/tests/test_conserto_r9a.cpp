// test_conserto_r9a.cpp
// Longwinter - conserto da rodada 9, etapa A: the camp and the powers
// (D301-D308).
//
// The cooking pot beside the fire, facing it (D301); the alchemy table
// turned 180 (D302); the blueprint button for a lone campfire (D303); the
// ground under the tent door (D305); the hands warmed by a fire (D306); the
// fixed powers ring of the camp wheel (D308).

#include "TestFramework.h"

#include "Apply/Visual.h"
#include "Apply/HeatPreview.h"
#include "Apply/HudFont.h"
#include "Engine/Thermal/StageTable.h"
#include "Mapper/Camp.h"
#include "Mapper/CampPlan.h"
#include "Mapper/CampWheel.h"
#include "Mapper/HeatSeed.h"
#include "Mapper/Ini.h"
#include "Mapper/MapperParams.h"

#include <cmath>
#include <limits>
#include <latch>
#include <string>
#include <thread>
#include <vector>

namespace
{
    namespace M = Longwinter::Mapper;
    namespace A = Longwinter::Apply;

    constexpr float kPi = 3.14159265f;

    const M::CampCatalogEntry* TentOf(M::ShelterGrade grade)
    {
        for (const auto& entry : M::CampCatalog()) {
            if (entry.kind == M::CampPieceKind::Tent && entry.grade == grade && entry.material == M::ShelterMaterial::Encerada) {
                return &entry;
            }
        }
        return nullptr;
    }

    const M::CampCatalogEntry* StationOf(M::StationKind station, bool permanent)
    {
        for (const auto& entry : M::CampCatalog()) {
            if (entry.kind == M::CampPieceKind::Station && entry.station == station && entry.permanent == permanent) {
                return &entry;
            }
        }
        return nullptr;
    }

    M::PieceSurvey FlatTent(float center_z, float door_z)
    {
        M::PieceSurvey ps;
        ps.role = M::LaidRole::Tent;
        ps.footprint_m = 2.0f;
        for (auto& s : ps.samples) {
            s.has_ground = true;
            s.ground_z = center_z;
        }
        ps.has_door = true;
        ps.door.has_ground = true;
        ps.door.ground_z = door_z;
        return ps;
    }

    M::SiteSurvey SiteOf(const M::PieceSurvey& piece)
    {
        M::SiteSurvey survey;
        survey.pieces.push_back(piece);
        return survey;
    }
}

LW_TEST(Rodada17_HandWarmingUsesTheNearestQualifiedRealFire)
{
    const auto sample = [](std::uint32_t ref, std::uint32_t base, M::HeatTier tier, float metres) {
        const float distance = metres * M::kUnitsPerMeter;
        return M::NearbyHeat{ tier, distance, M::HandWarmingFire{ ref, base, distance } };
    };
    const auto reach = [](const std::vector<M::NearbyHeat>& nearby) {
        return M::HandWarmingInReach(M::FindHandWarmingFire(nearby));
    };
    // Frozen Hearth 15:40:15.289. The old selector had no campfire distance.
    // The old log has distances and tiers, but has no reference IDs.
    const std::vector hearth{
        sample(2, 0x35F4A, M::HeatTier::Medium, 2.76f),
        sample(3, 0x35F4A, M::HeatTier::Medium, 3.83f),
        sample(1, 0x35F4A, M::HeatTier::Medium, 1.61f),
        M::NearbyHeat{ M::HeatTier::Small, 20.0f },
        M::NearbyHeat{ M::HeatTier::Large, 10.0f }
    };
    const auto fire = M::FindHandWarmingFire(hearth);
    LW_CHECK(fire.has_value());
    LW_CHECK_EQ(fire->ref, 1U);
    LW_CHECK_NEAR(fire->real_distance_units / M::kUnitsPerMeter, 1.61f, 0.0001f);
    A::ColdSignInput input{ Longwinter::Engine::Thermal::Stage::ComFrio, 0.0f, 0.27f, 0.0f };
    const A::VisualParams params;
    const auto reason = A::ColdSignWanted(input, params);
    LW_CHECK(!A::ColdSignAtFire(input, reason)); // 0.2.76
    input.near_heat = M::HandWarmingInReach(fire);
    LW_CHECK(A::ColdSignAtFire(input, reason));
    LW_CHECK(A::ColdSignSettled(4.68f, 12.99f, params));
    LW_CHECK(!A::ColdSignSettled(3.97f, 3.97f, params));
    LW_CHECK(!A::ColdSignSettled(0.00f, 6.27f, params));
    input.in_combat = true;
    LW_CHECK(!A::ColdSignAtFire(input, A::ColdSignWanted(input, params)));
    input.in_combat = false;
    input.enemy_near = true;
    LW_CHECK(!A::ColdSignAtFire(input, A::ColdSignWanted(input, params)));

    LW_CHECK(reach({ sample(4, 0x35F47, M::HeatTier::Large, 3.0f) })); // vanilla and rescue
    const auto own = sample(5, 0xFE0B48C3, M::HeatTier::Large, 1.77f);
    LW_CHECK(reach({ own })); // physical camp entrance
    auto rear = sample(5, 0xFE0B48C3, M::HeatTier::Large, 5.285f);
    rear.distance_units = 1.77f * M::kUnitsPerMeter; // retained heat under canvas
    LW_CHECK(!reach({ rear }));
    LW_CHECK(!reach({ M::NearbyHeat{ M::HeatTier::Small, 15.0f }, M::NearbyHeat{ M::HeatTier::Other, 20.0f } }));
    LW_CHECK(!reach({ sample(6, 0x35F49, M::HeatTier::Large, std::numeric_limits<float>::quiet_NaN()) }));
    LW_CHECK_EQ(M::FindHandWarmingFire(hearth, 2)->ref, 2U);
    LW_CHECK(!M::FindHandWarmingFire(hearth, 9)); // extinguished own source, other fires may remain
    for (const auto& entry : M::HeatSeed()) {
        if (entry.local_form_id == 0x035F47 || entry.local_form_id == 0x035F49 || entry.local_form_id == 0x035F4A) {
            LW_CHECK(entry.warms_hands);
        }
        if (entry.tier == M::HeatTier::Small || entry.tier == M::HeatTier::Other || entry.local_form_id == 0x0FFF43
            || entry.local_form_id == 0x108D70) {
            LW_CHECK(!entry.warms_hands);
        }
    }
}

LW_TEST(Rodada18_ReturnToTheSameFireArmsOneAttemptPerNewRest)
{
    using Longwinter::Engine::Thermal::Stage;
    A::ColdSignTimer arms;
    A::WarmHandsRest rest;
    A::VisualParams params;
    A::ColdSignInput input;
    input.near_heat = true;
    input.stage = Stage::Congelando;
    LW_CHECK(arms.Advance(true, 0.0f, params.sinal_frio_intervalo_segundos));
    arms.Played();
    LW_CHECK(!rest.Due(5.58f, params)); // 16:53:12.202
    LW_CHECK(rest.Due(8.62f, params));  // 16:53:15.242, hearth 1.89 m
    LW_CHECK(A::WarmHandsWanted(input, params) == A::ColdSignReason::Fire);
    rest.Attempted();
    LW_CHECK(!rest.Due(30.0f, params)); // Activate or a refused request spends this pause
    rest.Observe(false, false);        // a menu did not move the actor
    LW_CHECK(!rest.Due(40.0f, params));
    rest.Observe(true, false);         // 16:53:22.371 movement, same hearth
    LW_CHECK(!rest.Due(0.0f, params));  // 16:53:24.256, moving at 2.63 m
    LW_CHECK(!rest.Due(3.018f, params)); // 16:53:27.274, hearth 2.26 m
    LW_CHECK(!rest.Due(5.999f, params));
    LW_CHECK(rest.Due(6.026f, params));  // 16:53:30.282 if the stop followed the moving sample
    LW_CHECK(!arms.Advance(true, 15.04f, params.sinal_frio_intervalo_segundos));
    for (auto stage : { Stage::Fresco, Stage::Morno }) {
        input.stage = stage;
        LW_CHECK(A::WarmHandsWanted(input, params) == A::ColdSignReason::Fire);
    }
    input.in_combat = true;
    LW_CHECK(A::WarmHandsWanted(input, params) == A::ColdSignReason::Combat);
    input.in_combat = false;
    input.enemy_near = true;
    LW_CHECK(A::WarmHandsWanted(input, params) == A::ColdSignReason::Danger);
    input.enemy_near = false;
    input.stage = Stage::Desmaio;
    LW_CHECK(A::WarmHandsWanted(input, params) == A::ColdSignReason::None);
    input.stage = Stage::Morno;
    input.near_heat = false;
    LW_CHECK(A::WarmHandsWanted(input, params) == A::ColdSignReason::None);
    A::ColdSignQuiet quiet;
    for (int frames = 0; frames < 60; ++frames) {
        quiet.Frame(0.1f, true, false);
    }
    LW_CHECK(!rest.Due(quiet.Still(), params));
    quiet.Frame(0.1f, false, true);     // door or load restarts grace
    LW_CHECK(quiet.Calm() < params.sinal_frio_carencia_segundos);
}

LW_TEST(Rodada18_Retest_BothFifteenSecondTimeoutsLeaveHandsPlaying)
{
    A::ColdSignGesture arms;
    arms.Started();
    A::WarmHandsRest pause;
    const A::VisualParams params;
    LW_CHECK(pause.Due(7.76f, params)); // second start in the author log
    pause.Attempted();
    const A::WarmHandsFrame still;
    float elapsed = 0.0f;
    for (const float end : { 15.006f, 15.007f, 31.0f }) {
        while (elapsed < end) {
            const float dt = (std::min)(0.016f, end - elapsed);
            arms.Frame(dt, false, params.sinal_frio_gesto_segundos);
            elapsed += dt;
            LW_CHECK(A::WarmHandsFrameStop(still) == nullptr);
        }
    }
    LW_CHECK(!arms.Armed());
    LW_CHECK(!pause.Due(elapsed, params));
    const auto expect = [](const A::WarmHandsFrame& frame, std::string_view reason) {
        const char* actual = A::WarmHandsFrameStop(frame);
        LW_CHECK(actual && reason == actual);
    };
    expect({ .cell_changed = true }, "cell_change");
    expect({ .teleported = true }, "teleport");
    expect({ .menu_open = true }, "menu");
    expect({ .frame_gap = true }, "frame_gap");
    expect({ .moving = true }, "movement");
    expect({ .moving = true, .airborne = true }, "airborne");
    expect({ .combat = true }, "combat");
    expect({ .superseded = true }, "superseded");
    pause.Observe(true, false);
    LW_CHECK(!pause.Due(5.999f, params));
    LW_CHECK(pause.Due(6.0f, params));
}

LW_TEST(Rodada18_Retest_HandsCannotStartAtTheRecordedHotTemperature)
{
    using namespace Longwinter::Engine::Thermal;
    A::ColdSignInput input;
    input.near_heat = true;
    input.stage = ClassifyStage(35.146f);
    LW_CHECK(input.stage == Stage::Quente);
    A::VisualParams params;
    for (const bool preview : { false, true }) {
        params.sinal_calor_ligado = preview;
        for (const auto stage : { Stage::Quente, Stage::Superaquecido, Stage::Exaustao, Stage::Desmaio }) {
            input.stage = stage;
            LW_CHECK(A::WarmHandsWanted(input, params) == A::ColdSignReason::None);
        }
    }
    input.stage = Stage::Morno;
    LW_CHECK(A::WarmHandsWanted(input, params) == A::ColdSignReason::Fire);
}

LW_TEST(Rodada18_Retest_WarmHandsPromptYieldsToThePickedObject)
{
    LW_CHECK(A::WarmHandsPromptVisible(true, false, -0.43f));
    LW_CHECK(!A::WarmHandsPromptVisible(true, false, -0.42f));
    LW_CHECK(!A::WarmHandsPromptVisible(true, false, 0.5f));
    LW_CHECK(!A::WarmHandsPromptVisible(false, false, -0.9f));
    LW_CHECK(!A::WarmHandsPromptVisible(true, true, -0.9f));
    LW_CHECK(!A::WarmHandsPromptVisible(true, false, std::numeric_limits<float>::quiet_NaN()));
    LW_CHECK_EQ(A::WarmHandsPromptText("Mouse 4"), std::string("MOUSE 4 - STOP WARMING HANDS"));
    LW_CHECK_EQ(A::WarmHandsPromptText("A"), std::string("A - STOP WARMING HANDS"));
    LW_CHECK_EQ(A::WarmHandsPromptText(""), std::string("ACTIVATE - STOP WARMING HANDS"));
    for (const char ch : A::WarmHandsPromptText("E")) {
        LW_CHECK(A::HudGlyph(ch));
    }
}

LW_TEST(Rodada18_HeatGestureRequiresAStartupOptIn)
{
    A::VisualParams visual;
    LW_CHECK(!visual.sinal_calor_ligado);
    LW_CHECK(!visual.sinal_calor_movimento_ligado);
    A::HeatPreviewBoot off;
    off.Configure(visual.sinal_calor_ligado, true);
    off.Configure(true, true); // enabling from settings later needs a fresh boot
    LW_CHECK(!off.Enabled());
    A::HeatPreviewBoot unsupported;
    unsupported.Configure(true, false);
    LW_CHECK(!unsupported.Enabled());
    const auto ini = M::Ini::Parse("[Visual]\nbSinalCalor = 1\nbSinalCalorEmMovimento = 1\nfSinalFrioMaosParadoSeg = 8\n");
    M::MapperParams mapper;
    Longwinter::Engine::Thermal::ThermalParams thermal;
    A::ConsequenceParams consequences;
    M::DebugFlags debug;
    M::ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    A::HeatPreviewBoot on;
    on.Configure(visual.sinal_calor_ligado, true);
    LW_CHECK(on.Enabled());
    LW_CHECK(visual.sinal_calor_movimento_ligado);
    LW_CHECK(!A::WarmHandsRest{}.Due(6.0f, visual));
    LW_CHECK(A::WarmHandsRest{}.Due(8.0f, visual));
}

LW_TEST(Rodada18_HeatPoseRetirementWaitsForAnInFlightReader)
{
    struct Clip { int writes = 0; } clip;
    A::HeatPreviewPublication<Clip> poses;
    poses.Publish(clip);
    std::latch entered(1), release(1);
    std::thread worker([&] {
        poses.Read([&](Clip& live) noexcept {
            entered.count_down();
            release.wait();
            ++live.writes;
        });
    });
    entered.wait();
    poses.Withdraw();
    const auto readers_at_stop = poses.Readers();
    const bool active_after_stop = poses.Active();
    bool admitted_after_stop = false;
    poses.Read([&](Clip&) noexcept { admitted_after_stop = true; });
    release.count_down();
    worker.join();
    LW_CHECK_EQ(readers_at_stop, 1U);
    LW_CHECK(!active_after_stop);
    LW_CHECK(!admitted_after_stop);
    LW_CHECK_EQ(poses.Readers(), 0U);
    LW_CHECK_EQ(clip.writes, 1);
}

LW_TEST(Rodada17_ActivateConsumesOnlyTheCancellationPress)
{
    A::WarmHandsActivatePress input;
    const std::uint32_t keyboard = 0, gamepad = 2, activate = 18;
    LW_CHECK(input.Consume(keyboard, activate, true, true, true));
    LW_CHECK(input.Consume(keyboard, activate, false, true, false));
    LW_CHECK(!input.Consume(gamepad, activate, false, true, false));
    LW_CHECK(input.Consume(keyboard, activate, false, false, false));
    LW_CHECK(!input.Consume(keyboard, activate, true, true, false));
    LW_CHECK(!input.Consume(keyboard, activate, false, false, false));
    LW_CHECK(input.Consume(keyboard, activate, true, true, true));
    LW_CHECK(!input.Consume(keyboard, activate, true, true, false)); // previous release missed by menu
    LW_CHECK(!input.Consume(keyboard, activate, false, false, false));
}

// --- The pot uses the campfire center ---

LW_TEST(Rodada11_Pot_IsCenteredAndFacesBack)
{
    for (int quarter = 0; quarter < 4; ++quarter) {
        const M::Placement fire{ 100.0f, 200.0f, quarter * kPi * 0.5f };
        const auto pot = M::PotOverFire(fire);
        const float s = std::sin(pot.angle_z);
        const float c = std::cos(pot.angle_z);
        LW_CHECK_NEAR(pot.dx + 4.765f * c + 46.225f * s, fire.dx, 1e-3f);
        LW_CHECK_NEAR(pot.dy - 4.765f * s + 46.225f * c, fire.dy, 1e-3f);
        LW_CHECK_NEAR(std::cos(pot.angle_z - fire.angle_z), -1.0f, 1e-4f);
    }
}

LW_TEST(Rodada11_Pot_WithTheCampUsesTheFireCenter)
{
    const M::MapperParams params;
    M::MountPlan plan;
    plan.tent = M::MountTake{ TentOf(M::ShelterGrade::Basica), 0 };
    plan.campfire = true;
    plan.stations.push_back(M::MountTake{ StationOf(M::StationKind::Cooking, true), 0 });
    const auto laid = M::LayoutCamp(M::SiteAnchor{ 0.0f, 0.0f, 0.4f }, plan, params);
    const M::LaidPiece* fire = nullptr;
    const M::LaidPiece* pot = nullptr;
    for (const auto& piece : laid) {
        if (piece.role == M::LaidRole::Campfire) {
            fire = &piece;
        } else if (piece.role == M::LaidRole::Station) {
            pot = &piece;
        }
    }
    LW_CHECK(fire && pot);
    if (fire && pot) {
        const float s = std::sin(pot->angle_z);
        const float c = std::cos(pot->angle_z);
        LW_CHECK_NEAR(pot->x + 4.765f * c + 46.225f * s, fire->x, 1e-3f);
        LW_CHECK_NEAR(pot->y - 4.765f * s + 46.225f * c, fire->y, 1e-3f);
    }
}

LW_TEST(ConsertoR9A_Pot_TakenBackFromWhereItStands)
{
    M::MapperParams params;
    const auto* perm = StationOf(M::StationKind::Cooking, true);
    LW_CHECK(perm != nullptr);
    const std::vector<M::PlacedPiece> at_its_place = { { perm->placed_local, 2.8f * M::kUnitsPerMeter } };
    LW_CHECK(M::PlanPotBack(at_its_place, params).Empty());
    const std::vector<M::PlacedPiece> by_the_fire = { { perm->placed_local, 1.7f * M::kUnitsPerMeter } };
    LW_CHECK_EQ(M::PlanPotBack(by_the_fire, params).back_to_player.size(), std::size_t{ 1 });
    params.fogueira_panela_recuo_metros = 0.0f; // back to the pot on the fire center
    LW_CHECK(M::PlanPotBack(by_the_fire, params).Empty());
}

// --- D302: the table turned 180 ---

LW_TEST(ConsertoR9A_Table_TurnedHalfFromD272)
{
    const auto b = M::InsideStationSpot(M::ShelterGrade::Basica);
    const auto a = M::InsideStationSpot(M::ShelterGrade::Avancada);
    const auto e = M::InsideStationSpot(M::ShelterGrade::Especial);
    const auto own = M::InsideStationSpot(M::ShelterGrade::Especial, M::TentModel::Proprio);
    LW_CHECK(b && a && e && own);
    if (b && a && e && own) {
        LW_CHECK_NEAR(b->angle, kPi, 1e-5f);
        LW_CHECK_NEAR(a->angle, kPi, 1e-5f);
        LW_CHECK_NEAR(e->angle, 1.5f * kPi, 1e-5f);
        LW_CHECK_NEAR(own->angle, kPi, 1e-5f); // Fase 12 F (D350): the Codex layout
        LW_CHECK_NEAR(b->x, -100.0f, 1e-3f);
        LW_CHECK_NEAR(b->y, -10.0f, 1e-3f);
        LW_CHECK_NEAR(own->x, 0.0f, 1e-3f);
        LW_CHECK_NEAR(own->y, -75.7f, 1e-3f);
    }
    LW_CHECK(!M::InsideStationSpot(M::ShelterGrade::Basica, M::TentModel::Proprio));
}

// --- D303: the blueprint button ---

LW_TEST(ConsertoR9A_Prompt_CampfireAloneSaysCampfire)
{
    M::MountPlan fire;
    fire.campfire = true;
    LW_CHECK_EQ(std::string(M::MountPromptFor(fire).button), std::string("Build campfire"));
    LW_CHECK_EQ(std::string(M::MountPromptFor(fire).question), std::string("Build the campfire here?"));
    fire.stations.push_back(M::MountTake{ StationOf(M::StationKind::Cooking, true), 0 });
    LW_CHECK_EQ(std::string(M::MountPromptFor(fire).button), std::string("Build campfire"));

    M::MountPlan camp = fire;
    camp.tent = M::MountTake{ TentOf(M::ShelterGrade::Basica), 0 };
    LW_CHECK_EQ(std::string(M::MountPromptFor(camp).button), std::string("Make camp"));
    LW_CHECK_EQ(std::string(M::MountPromptFor(camp).question), std::string("Make camp here?"));

    M::MountPlan station;
    station.stations.push_back(M::MountTake{ StationOf(M::StationKind::Tanning, true), 0 });
    LW_CHECK_EQ(std::string(M::MountPromptFor(station).button), std::string("Set up"));
}

// --- D305: the ground under the door ---

LW_TEST(ConsertoR9A_Door_LaidAtTheFrontAlongTheEntrance)
{
    const M::MapperParams params;
    M::MountPlan plan;
    plan.tent = M::MountTake{ TentOf(M::ShelterGrade::Avancada), 0 };
    const float h = 0.9f;
    const auto laid = M::LayoutCamp(M::SiteAnchor{ 300.0f, -400.0f, h }, plan, params);
    LW_CHECK(!laid.empty() && laid.front().role == M::LaidRole::Tent);
    if (!laid.empty()) {
        const auto& tent = laid.front();
        LW_CHECK(tent.has_door);
        const M::Shelter shelter{ M::ShelterGrade::Avancada, M::ShelterMaterial::Encerada };
        const float front = M::TentFrontMeters(shelter, params) * M::kUnitsPerMeter;
        const float e = M::EntranceHeading(h, plan);
        LW_CHECK(front > 0.0f);
        LW_CHECK_NEAR(tent.door_x, tent.x + std::sin(e) * front, 1e-2f);
        LW_CHECK_NEAR(tent.door_y, tent.y + std::cos(e) * front, 1e-2f);
    }
}

LW_TEST(ConsertoR9A_Door_RefusedPastTheLimitEitherWay)
{
    const M::MapperParams params;
    LW_CHECK_NEAR(params.blueprint_porta_desnivel_metros, 0.3f, 1e-6f);
    const float u = M::kUnitsPerMeter;
    const auto up = M::ValidateSite(SiteOf(FlatTent(0.0f, 0.5f * u)), params);
    LW_CHECK(up.refusal == M::SiteRefusal::DoorSlope);
    LW_CHECK_NEAR(up.measured, 0.5f, 1e-4f);
    const auto down = M::ValidateSite(SiteOf(FlatTent(0.0f, -0.5f * u)), params);
    LW_CHECK(down.refusal == M::SiteRefusal::DoorSlope);
    LW_CHECK(M::ValidateSite(SiteOf(FlatTent(0.0f, 0.2f * u)), params).Valid());
    LW_CHECK(M::ValidateSite(SiteOf(FlatTent(0.0f, -0.2f * u)), params).Valid());
    LW_CHECK_EQ(std::string(M::ToString(M::SiteRefusal::DoorSlope)), std::string("door_slope"));
}

LW_TEST(ConsertoR9A_Door_UphillLiftsTheTentDownhillDoesNot)
{
    const M::MapperParams params;
    const float u = M::kUnitsPerMeter;
    LW_CHECK_NEAR(M::TentLiftUnits(FlatTent(10.0f, 10.0f + 0.2f * u), params), 0.2f * u, 1e-3f);
    LW_CHECK_NEAR(M::TentLiftUnits(FlatTent(10.0f, 10.0f - 0.2f * u), params), 0.0f, 1e-6f);
    LW_CHECK_NEAR(M::TentLiftUnits(FlatTent(10.0f, 10.0f + 0.5f * u), params), 0.0f, 1e-6f); // refused there
    M::PieceSurvey no_door = FlatTent(0.0f, 0.0f);
    no_door.door.has_ground = false;
    LW_CHECK_NEAR(M::DoorRiseMeters(no_door), 0.0f, 1e-6f);
    LW_CHECK(M::ValidateSite(SiteOf(no_door), params).Valid());
    no_door.has_door = false;
    no_door.door.has_ground = true;
    no_door.door.ground_z = 9.0f * u;
    LW_CHECK_NEAR(M::DoorRiseMeters(no_door), 0.0f, 1e-6f);
}

// --- D306: the hands warmed by a fire ---

LW_TEST(ConsertoR9A_WarmHands_OnlyByHeatAndOnlyWhenTheSignFires)
{
    A::ColdSignInput in;
    in.near_heat = true;
    LW_CHECK(A::ColdSignAtFire(in, A::ColdSignReason::Stage));
    LW_CHECK(A::ColdSignAtFire(in, A::ColdSignReason::Wet));
    LW_CHECK(!A::ColdSignAtFire(in, A::ColdSignReason::None));
    LW_CHECK(!A::ColdSignAtFire(in, A::ColdSignReason::Combat));
    LW_CHECK(!A::ColdSignAtFire(in, A::ColdSignReason::Danger));
    LW_CHECK(!A::ColdSignAtFire(in, A::ColdSignReason::Off));
    in.near_heat = false;
    LW_CHECK(!A::ColdSignAtFire(in, A::ColdSignReason::Stage));
}

LW_TEST(ConsertoR9A_WarmHands_SameGraceAsTheArms)
{
    // The hands change only the idle: wanted, settled and the step window
    // are the D227 ones, near heat or not.
    const A::VisualParams params;
    A::ColdSignInput cold;
    cold.stage = Longwinter::Engine::Thermal::Stage::ComFrio;
    A::ColdSignInput by_fire = cold;
    by_fire.near_heat = true;
    LW_CHECK(A::ColdSignWanted(cold, params) == A::ColdSignWanted(by_fire, params));
    LW_CHECK(A::ColdSignFires(A::ColdSignWanted(by_fire, params)));
    LW_CHECK(!A::ColdSignSettled(params.sinal_frio_parado_segundos, params.sinal_frio_carencia_segundos - 0.1f, params));
    LW_CHECK(A::ColdSignSettled(params.sinal_frio_parado_segundos, params.sinal_frio_carencia_segundos, params));
    LW_CHECK_EQ(params.sinal_frio_idle_fogo.plugin, std::string("Skyrim.esm"));
    LW_CHECK_EQ(params.sinal_frio_idle_fogo.local_id, std::uint32_t{ 0x0E8642 });
    LW_CHECK_EQ(params.sinal_frio_idle.local_id, std::uint32_t{ 0x019793 });
}

// --- D308: the powers ring ---

LW_TEST(ConsertoR9A_Wheel_PowersHaveFixedPlaces)
{
    LW_CHECK(M::WheelPowerOf(0) == M::WheelPower::PackUp);
    LW_CHECK(M::WheelPowerOf(1) == M::WheelPower::ReadElements);
    LW_CHECK(M::WheelPowerOf(2) == M::WheelPower::SurvivalSkill);
    LW_CHECK(M::WheelPowerOf(3) == M::WheelPower::CampingSkill);
    LW_CHECK(M::WheelPowerOf(4) == M::WheelPower::PackUp);
    // Top, right, bottom, left, with y down on screen; nothing off the ring.
    LW_CHECK_EQ(M::WheelPowerAt(0.0f, -100.0f, 90.0f, 110.0f), 0);
    LW_CHECK_EQ(M::WheelPowerAt(100.0f, 0.0f, 90.0f, 110.0f), 1);
    LW_CHECK_EQ(M::WheelPowerAt(0.0f, 100.0f, 90.0f, 110.0f), 2);
    LW_CHECK_EQ(M::WheelPowerAt(-100.0f, 0.0f, 90.0f, 110.0f), 3);
    LW_CHECK_EQ(M::WheelPowerAt(0.0f, -50.0f, 90.0f, 110.0f), -1);
    LW_CHECK_EQ(M::WheelPowerAt(0.0f, -150.0f, 90.0f, 110.0f), -1);
    LW_CHECK_EQ(std::string(M::WheelPowerLabel(M::WheelPower::ReadElements)), std::string("Read the elements"));
}

// --- The .ini keys ---

LW_TEST(ConsertoR9A_Ini_Keys)
{
    const auto ini = M::Ini::Parse("[Acampamento]\nfPanelaRecuoMetros = 2.0\nfPortaDesnivelMetros = 0.5\n"
                                   "[Visual]\nsSinalFrioIdleFogo = Skyrim.esm|0E8643\n");
    M::MapperParams mapper;
    Longwinter::Engine::Thermal::ThermalParams thermal;
    Longwinter::Apply::ConsequenceParams consequences;
    M::DebugFlags debug;
    A::VisualParams visual;
    const auto result = M::ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(result.rejected, 0);
    LW_CHECK_NEAR(mapper.fogueira_panela_recuo_metros, 2.0f, 1e-6f);
    LW_CHECK_NEAR(mapper.blueprint_porta_desnivel_metros, 0.5f, 1e-6f);
    LW_CHECK_EQ(visual.sinal_frio_idle_fogo.local_id, std::uint32_t{ 0x0E8643 });
}
