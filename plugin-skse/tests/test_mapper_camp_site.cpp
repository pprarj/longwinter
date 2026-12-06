// test_mapper_camp_site.cpp
// Longwinter - Fase 10G, Etapa A (D154): the camp anchored at a point and an
// angle, and the site check the blueprint runs before anything is built.
//
// Two promises are held here. The anchor at the origin is the mount of before
// 10G, piece for piece - the runtime passes the player's position and must
// land where it always did. And every refusal has its own case, with the
// value AT its limit passing and the value just past it failing.

#include "TestFramework.h"

#include "Apply/Consequences.h"
#include "Apply/Visual.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/CampPlan.h"
#include "Mapper/Ini.h"

#include <cmath>
#include <numbers>

using namespace Longwinter::Mapper;
using namespace Longwinter::Engine::Thermal;

namespace
{
    constexpr std::uint32_t kKitBasicaEncerada = 0x830;
    constexpr std::uint32_t kKitAlchemyPerm = 0x840;
    constexpr std::uint32_t kKitCookingDisp = 0x843;

    MountPlan FullPlan()
    {
        MountPlan plan;
        plan.tent = MountTake{ FindCampKit(kKitBasicaEncerada), 0 };
        plan.campfire = true;
        plan.stations.push_back(MountTake{ FindCampKit(kKitAlchemyPerm), 0 });
        plan.stations.push_back(MountTake{ FindCampKit(kKitCookingDisp), 0 });
        return plan;
    }

    // A flat, dry, clear survey for `pieces` pieces of radius 1 m, ground at z.
    SiteSurvey FlatSurvey(std::size_t pieces, float z = 100.0f)
    {
        SiteSurvey survey;
        survey.distance_to_player_m = 5.0f;
        for (std::size_t i = 0; i < pieces; ++i) {
            PieceSurvey piece;
            piece.footprint_m = 1.0f;
            for (auto& s : piece.samples) {
                s.has_ground = true;
                s.ground_z = z;
            }
            survey.pieces.push_back(piece);
        }
        return survey;
    }

    // The corner height that makes a slope of `degrees` over radius 1 m.
    float RiseFor(float degrees)
    {
        return std::tan(degrees / 57.2957795f) * kUnitsPerMeter;
    }
}

// The anchor at the origin is today's Place*, piece for piece; a moved
// anchor moves every piece by the same amount and turns nothing.
LW_TEST(Mapper_LayoutCamp_OriginIsTodaysMount)
{
    const MapperParams params;
    const MountPlan plan = FullPlan();
    const Shelter tent{ ShelterGrade::Basica, ShelterMaterial::Encerada };
    const float h = 0.7f;

    const auto laid = LayoutCamp(SiteAnchor{ 0.0f, 0.0f, h }, plan, params);
    LW_CHECK_EQ(laid.size(), static_cast<std::size_t>(4));
    LW_CHECK(laid[0].role == LaidRole::Tent);
    LW_CHECK(laid[1].role == LaidRole::Campfire);
    LW_CHECK(laid[2].role == LaidRole::Station && laid[2].index == 0);
    LW_CHECK(laid[3].role == LaidRole::Station && laid[3].index == 1);

    // D196: the cooking station (index 1) sits on the campfire, not on a side slot.
    // Fase 12 D (D272): the alchemy table (index 0) inside; conserto rodada
    // 9 A (D302): at (-100, -10) in the tent frame, turned 180. D301: the pot
    // beside the fire, facing it.
    const Placement inside{ -100.0f * std::cos(h) - 10.0f * std::sin(h), 100.0f * std::sin(h) - 10.0f * std::cos(h),
        h + 3.14159265f };
    const Placement expected[] = { PlaceTent(h), PlaceCampfire(h, tent, params), inside,
        PotOverFire(PlaceCampfire(h, tent, params)) };
    for (std::size_t i = 0; i < 4; ++i) {
        LW_CHECK_NEAR(laid[i].x, expected[i].dx, 1e-4);
        LW_CHECK_NEAR(laid[i].y, expected[i].dy, 1e-4);
        LW_CHECK_NEAR(laid[i].angle_z, expected[i].angle_z, 1e-6);
    }

    const auto moved = LayoutCamp(SiteAnchor{ 1000.0f, -500.0f, h }, plan, params);
    for (std::size_t i = 0; i < 4; ++i) {
        LW_CHECK_NEAR(moved[i].x, laid[i].x + 1000.0f, 1e-3);
        LW_CHECK_NEAR(moved[i].y, laid[i].y - 500.0f, 1e-3);
        LW_CHECK_NEAR(moved[i].angle_z, laid[i].angle_z, 1e-6);
    }

    // The footprint: the tent's is the grade's shelter radius.
    LW_CHECK_NEAR(laid[0].footprint_m, params.abrigo_basica.raio_metros, 1e-6);
    LW_CHECK_NEAR(laid[1].footprint_m, 107.0f / kUnitsPerMeter, 1e-6);
    LW_CHECK_NEAR(laid[2].footprint_m, params.blueprint_pegada_estacao_metros, 1e-6);
}

// No tent: no tent piece, and the campfire at the no-tent distance.
LW_TEST(Mapper_LayoutCamp_NoTent)
{
    const MapperParams params;
    MountPlan plan;
    plan.campfire = true;
    const auto laid = LayoutCamp(SiteAnchor{ 10.0f, 20.0f, 0.0f }, plan, params);
    LW_CHECK_EQ(laid.size(), static_cast<std::size_t>(1));
    LW_CHECK(laid[0].role == LaidRole::Campfire);
    LW_CHECK_NEAR(laid[0].x, 10.0, 1e-3);
    LW_CHECK_NEAR(laid[0].y, 20.0f + params.acampamento_sem_tenda_metros * kUnitsPerMeter, 1e-3);
}

// The blueprint stands ahead of the player along the player's heading, past
// the tent radius; the turn rotates the camp, not where it stands.
LW_TEST(Mapper_BlueprintAnchor_AheadOfThePlayer)
{
    const MapperParams params;
    const MountPlan plan = FullPlan();
    const float ahead = (params.abrigo_basica.raio_metros + params.blueprint_distancia_metros) * kUnitsPerMeter;

    // Conserto rodada 10 A (D330): the entrance turned back to the player,
    // and the anchor at least past the tent (more when the fire stands
    // between the tent and the player).
    const float face = std::numbers::pi_v<float> - plan.tent->entry->entrance_degrees * std::numbers::pi_v<float> / 180.0f;
    auto anchor = BlueprintAnchor(100.0f, 200.0f, 0.0f, 0.0f, plan, params);
    LW_CHECK_NEAR(anchor.x, 100.0, 1e-3);
    LW_CHECK(anchor.y >= 200.0f + ahead - 1e-3f);
    LW_CHECK_NEAR(anchor.heading, face, 1e-5);

    const float east = std::numbers::pi_v<float> / 2.0f;
    anchor = BlueprintAnchor(100.0f, 200.0f, east, 0.5f, plan, params);
    LW_CHECK(anchor.x >= 100.0f + ahead - 1e-2f);
    LW_CHECK_NEAR(anchor.y, 200.0, 1e-2);
    LW_CHECK_NEAR(anchor.heading, east + face + 0.5f, 1e-5);

    MountPlan bare;
    bare.campfire = true;
    anchor = BlueprintAnchor(0.0f, 0.0f, 0.0f, 0.0f, bare, params);
    LW_CHECK_NEAR(anchor.y, (params.acampamento_sem_tenda_metros + params.blueprint_distancia_metros) * kUnitsPerMeter, 1e-3);
}

// Center first, four points on the circle at the diagonals of the angle.
LW_TEST(Mapper_FootprintSamples_CenterAndDiagonals)
{
    LaidPiece piece;
    piece.x = 50.0f;
    piece.y = -30.0f;
    piece.footprint_m = 2.0f;
    const auto points = FootprintSamples(piece);
    LW_CHECK_NEAR(points[0].x, 50.0, 1e-6);
    LW_CHECK_NEAR(points[0].y, -30.0, 1e-6);
    const float r = 2.0f * kUnitsPerMeter;
    for (std::size_t i = 1; i < kFootprintSamples; ++i) {
        LW_CHECK_NEAR(std::hypot(points[i].x - 50.0f, points[i].y + 30.0f), r, 1e-2);
    }
    // Angle 0: the first is north-east.
    LW_CHECK(points[1].x > 50.0f && points[1].y > -30.0f);
    LW_CHECK_NEAR(points[1].x - 50.0f, points[1].y + 30.0f, 1e-2);
}

LW_TEST(Mapper_ValidateSite_FlatGroundPasses)
{
    const MapperParams params;
    const auto verdict = ValidateSite(FlatSurvey(4), params);
    LW_CHECK(verdict.Valid());
    LW_CHECK_EQ(verdict.piece, -1);
}

LW_TEST(Mapper_ValidateSite_InteriorThenCombat)
{
    const MapperParams params;
    auto survey = FlatSurvey(1);
    survey.interior = true;
    survey.in_combat = true;
    LW_CHECK(ValidateSite(survey, params).refusal == SiteRefusal::Interior);
    survey.interior = false;
    LW_CHECK(ValidateSite(survey, params).refusal == SiteRefusal::Combat);
}

LW_TEST(Mapper_ValidateSite_TooFar_LimitPasses)
{
    const MapperParams params;
    auto survey = FlatSurvey(1);
    survey.distance_to_player_m = params.blueprint_distancia_maxima_metros;
    LW_CHECK(ValidateSite(survey, params).Valid());
    survey.distance_to_player_m = params.blueprint_distancia_maxima_metros + 0.01f;
    const auto verdict = ValidateSite(survey, params);
    LW_CHECK(verdict.refusal == SiteRefusal::TooFar);
    LW_CHECK_NEAR(verdict.measured, params.blueprint_distancia_maxima_metros + 0.01f, 1e-4);
}

LW_TEST(Mapper_ValidateSite_NoGround_NamesThePiece)
{
    const MapperParams params;
    auto survey = FlatSurvey(3);
    survey.pieces[1].samples[3].has_ground = false;
    const auto verdict = ValidateSite(survey, params);
    LW_CHECK(verdict.refusal == SiteRefusal::NoGround);
    LW_CHECK_EQ(verdict.piece, 1);
}

LW_TEST(Mapper_ValidateSite_Water_SurfaceLevelPasses)
{
    const MapperParams params;
    auto survey = FlatSurvey(2, 100.0f);
    survey.has_water = true;
    survey.water_z = 100.0f; // ground exactly at the surface: dry enough
    LW_CHECK(ValidateSite(survey, params).Valid());
    // The whole piece half a meter under the surface (level, so slope stays out).
    for (auto& s : survey.pieces[1].samples) {
        s.ground_z = 100.0f - kUnitsPerMeter * 0.5f;
    }
    const auto verdict = ValidateSite(survey, params);
    LW_CHECK(verdict.refusal == SiteRefusal::Water);
    LW_CHECK_EQ(verdict.piece, 1);
    LW_CHECK_NEAR(verdict.measured, 0.5, 1e-4);
    // A cell with no water ignores the height.
    survey.has_water = false;
    LW_CHECK(ValidateSite(survey, params).Valid());
}

LW_TEST(Mapper_ValidateSite_Obstacle_LimitPasses)
{
    const MapperParams params;
    auto survey = FlatSurvey(1);
    survey.pieces[0].samples[4].obstacle_above_m = params.blueprint_obstaculo_metros;
    LW_CHECK(ValidateSite(survey, params).Valid());
    survey.pieces[0].samples[4].obstacle_above_m = params.blueprint_obstaculo_metros + 0.01f;
    const auto verdict = ValidateSite(survey, params);
    LW_CHECK(verdict.refusal == SiteRefusal::Obstacle);
    LW_CHECK_NEAR(verdict.measured, params.blueprint_obstaculo_metros + 0.01f, 1e-5);
}

LW_TEST(Mapper_ValidateSite_Slope_BorderBothSides)
{
    const MapperParams params;
    const float limit = params.blueprint_inclinacao_maxima_graus;
    auto survey = FlatSurvey(1);
    survey.pieces[0].samples[2].ground_z = 100.0f + RiseFor(limit - 0.05f);
    LW_CHECK(ValidateSite(survey, params).Valid());
    LW_CHECK_NEAR(SlopeDegrees(survey.pieces[0]), limit - 0.05f, 1e-3);
    // Downhill counts the same as uphill.
    survey.pieces[0].samples[2].ground_z = 100.0f - RiseFor(limit + 0.05f);
    const auto verdict = ValidateSite(survey, params);
    LW_CHECK(verdict.refusal == SiteRefusal::Slope);
    LW_CHECK_NEAR(verdict.measured, limit + 0.05f, 1e-3);
}

// Within a piece the order is ground, water, obstacle, slope - the log names
// the first thing the player has to fix.
LW_TEST(Mapper_ValidateSite_OrderWithinAPiece)
{
    const MapperParams params;
    auto survey = FlatSurvey(1);
    survey.has_water = true;
    survey.water_z = 200.0f; // every point under water
    survey.pieces[0].samples[1].obstacle_above_m = 2.0f;
    survey.pieces[0].samples[2].ground_z = 100.0f + RiseFor(45.0f);
    LW_CHECK(ValidateSite(survey, params).refusal == SiteRefusal::Water);
    survey.has_water = false;
    LW_CHECK(ValidateSite(survey, params).refusal == SiteRefusal::Obstacle);
    survey.pieces[0].samples[1].obstacle_above_m = 0.0f;
    LW_CHECK(ValidateSite(survey, params).refusal == SiteRefusal::Slope);
}

// The new [Acampamento] keys read from the .ini; a key code out of 0..255 is
// rejected and keeps the default.
LW_TEST(Mapper_Ini_BlueprintKeys)
{
    MapperParams mapper;
    ThermalParams thermal;
    DebugFlags debug;
    Longwinter::Apply::ConsequenceParams consequences;
    Longwinter::Apply::VisualParams visual;
    const auto ini = Ini::Parse(
        "[Acampamento]\nbBlueprint = 0\nfInclinacaoMaximaGraus = 15\nfObstaculoMetros = 0.25\n"
        "iTeclaConfirmar = 19\niTeclaCancelar = 4096\n");
    const auto result = ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK(!mapper.blueprint_ligado);
    LW_CHECK_NEAR(mapper.blueprint_inclinacao_maxima_graus, 15.0, 1e-6);
    LW_CHECK_NEAR(mapper.blueprint_obstaculo_metros, 0.25, 1e-6);
    LW_CHECK_EQ(mapper.blueprint_tecla_confirmar, 19);
    LW_CHECK_EQ(mapper.blueprint_tecla_cancelar, MapperParams{}.blueprint_tecla_cancelar);
    LW_CHECK_EQ(result.rejected, 1);
    LW_CHECK_EQ(result.applied, 4);
}
