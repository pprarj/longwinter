// test_mapper_camp_plan.cpp
// Longwinter - Fase 3a, Etapa B: montar e levantar, como plano puro.
//
// O catalogo e o gerado (CampCatalogData.inc), entao estes casos tambem
// provam que o gerador escreveu o que o desenho pede: 6 tendas, 8 estacoes,
// ids unicos. O material da tenda e escolhido PELO MODELO (D037): os casos de
// chuva e de neve abaixo nao conferem uma tabela, conferem que o encanamento
// inteiro, rodado com cada candidato, da o vencedor - e o controle troca um
// numero do material e ve a escolha mudar sozinha.

#include "TestFramework.h"

#include "Mapper/Assemble.h"
#include "Mapper/Camp.h"
#include "Mapper/CampPlan.h"
#include "Mapper/Clothing.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>
#include <vector>

using namespace Longwinter::Mapper;
using namespace Longwinter::Engine::Thermal;

LW_TEST(WardrobePlan_UsesApprovedPostAndLeavesSmallPhysicalTentsUnchanged)
{
    LaidPiece shell;
    shell.x = 100.0f;
    shell.y = 20.0f;
    shell.support_z = 150.0f;
    shell.scale = 0.5f;
    const Shelter lined{ ShelterGrade::Especial, ShelterMaterial::Forrada, TentModel::Proprio };
    const auto large = PlanWardrobe(shell, lined);
    LW_CHECK(large.has_value());
    if (large) {
        LW_CHECK(large->style == WardrobeStyle::Fur);
        LW_CHECK_NEAR(large->position[0], 287.4f, 1e-4);
        LW_CHECK_NEAR(large->position[1], 177.5f, 1e-4);
        LW_CHECK_NEAR(large->position[2], 232.0f, 1e-4);
        LW_CHECK_NEAR(large->heading, -std::numbers::pi_v<float> / 2.0f, 1e-5);
    }
    LW_CHECK(!PlanWardrobe(shell, { ShelterGrade::Basica, ShelterMaterial::Forrada, TentModel::Proprio }));
    LW_CHECK(!PlanWardrobe(shell, { ShelterGrade::Improvisada, ShelterMaterial::Simples, TentModel::Atual }));
}

LW_TEST(WardrobePlan_OldNordicAndLesserConjuredUseDifferentOffsets)
{
    LaidPiece shell;
    shell.scale = 0.5f;
    shell.angle_z = std::numbers::pi_v<float> / 2.0f;
    const auto nordic = PlanWardrobe(shell, { ShelterGrade::Avancada, ShelterMaterial::Encerada, TentModel::Atual });
    const auto spirit = PlanWardrobe(shell, { ShelterGrade::Avancada, ShelterMaterial::Encerada, TentModel::Conjurado });
    LW_CHECK(nordic.has_value() && spirit.has_value());
    if (nordic && spirit) {
        LW_CHECK(nordic->style == WardrobeStyle::Waxed);
        LW_CHECK_NEAR(nordic->position[0], 63.9f, 1e-4);
        LW_CHECK_NEAR(nordic->position[1], -51.0f, 1e-4);
        LW_CHECK_NEAR(nordic->position[2], 82.0f, 1e-4);
        LW_CHECK(spirit->style == WardrobeStyle::Spirit);
        LW_CHECK_NEAR(spirit->position[0], 45.0f, 1e-4);
        LW_CHECK_NEAR(spirit->position[1], -22.95f, 1e-4);
        LW_CHECK_NEAR(spirit->position[2], 41.0f, 1e-4);
    }
}

LW_TEST(WardrobePlan_WarmGearUsesTheSameClothingProfileAsTheThermalModel)
{
    MapperParams params;
    ClothingPiece clothing;
    clothing.armor_class = ArmorClass::Clothing;
    clothing.slot_mask = Slot::kBody;
    LW_CHECK(!CanHangClothing(clothing, params));
    clothing.personal = ClothingOverride{ ClothingMaterial::Wool };
    LW_CHECK(CanHangClothing(clothing, params));
    clothing.slot_mask = Slot::kCirclet;
    LW_CHECK(!CanHangClothing(clothing, params));
    clothing.personal = std::nullopt;
    clothing.slot_mask = Slot::kCloakSlot;
    clothing.outer_cloak = true;
    LW_CHECK(CanHangClothing(clothing, params));
}

namespace
{
    // Ids locais do catalogo gerado, na ordem do lw_plugin.py.
    constexpr std::uint32_t kKitBasicaEncerada = 0x830;
    constexpr std::uint32_t kKitBasicaForrada = 0x831;
    constexpr std::uint32_t kKitAvancadaEncerada = 0x832;
    constexpr std::uint32_t kKitAvancadaForrada = 0x833;
    constexpr std::uint32_t kKitEspecialForrada = 0x835;
    constexpr std::uint32_t kKitAlchemyPerm = 0x840;
    constexpr std::uint32_t kKitAlchemyDisp = 0x841;
    constexpr std::uint32_t kKitCookingDisp = 0x843;
    constexpr std::uint32_t kTentBasicaEncerada = 0x810;
    constexpr std::uint32_t kTentAvancadaEncerada = 0x812;
    constexpr std::uint32_t kStationAlchemyPerm = 0x820;
    constexpr std::uint32_t kStationAlchemyDisp = 0x821;

    // O frio de test_mapper_camp.cpp, com precipitacao escolhida: a celula
    // fica bem abaixo de todo piso, entao o piso decide.
    CellSnapshot ColdNight(bool rain)
    {
        CellSnapshot cell;
        cell.has_region_weather = true;
        cell.region_snow_share = 0.99f;
        cell.weather_snow = !rain;
        cell.weather_rain = rain;
        cell.weather_wind_speed = 0.698f;
        cell.game_hour = 2.0f;
        return cell;
    }

    Harvest NakedIn(const CellSnapshot& cell)
    {
        Harvest harvest;
        harvest.cell = cell;
        return harvest;
    }

    ShelterScorer ModelScorer(const Harvest& harvest, const MapperParams& mapper)
    {
        return [&harvest, &mapper](const Shelter& shelter, bool with_campfire) {
            const ThermalParams thermal;
            const CellTemperatureState cells;
            return ScoreShelterByModel(shelter, with_campfire, harvest, ActorThermalState{}, cells, mapper, thermal);
        };
    }

    MountRequest BothAvancadas()
    {
        MountRequest request;
        request.kits = { { kKitAvancadaEncerada, 0, 1 }, { kKitAvancadaForrada, 0, 1 } };
        return request;
    }
}

// O catalogo gerado: 3 graus x 2 materiais de tenda, 4 estacoes x 2 versoes,
// nenhum id repetido, todos na faixa ESL do plugin.
LW_TEST(Mapper_CampCatalog_GeneratedShape)
{
    const auto catalog = CampCatalog();
    // Fase 12 A (D238): + the campfire kit, the fifteenth line. Fase 12 C
    // (D246): + the single-use tent, the sixteenth. Fase 12 D (D270): + the
    // armorer's workbench, both ways - eighteen.
    LW_CHECK_EQ(catalog.size(), std::size_t{ 18 });
    int campfires = 0;
    std::set<std::uint32_t> ids;
    std::set<std::pair<int, int>> tents;
    std::set<std::pair<int, bool>> stations;
    for (const auto& entry : catalog) {
        LW_CHECK(ids.insert(entry.kit_local).second);
        LW_CHECK(ids.insert(entry.placed_local).second);
        LW_CHECK(entry.kit_local >= 0x800 && entry.kit_local <= 0xFFF);
        LW_CHECK(entry.placed_local >= 0x800 && entry.placed_local <= 0xFFF);
        LW_CHECK(entry.weight > 0.0f);
        if (entry.kind == CampPieceKind::Tent) {
            LW_CHECK(entry.permanent == (entry.grade != ShelterGrade::Improvisada));
            LW_CHECK(entry.grade != ShelterGrade::None);
            tents.insert({ static_cast<int>(entry.grade), static_cast<int>(entry.material) });
        } else if (entry.kind == CampPieceKind::Campfire) {
            LW_CHECK(!entry.permanent);
            LW_CHECK(entry.station == StationKind::None);
            ++campfires;
        } else {
            LW_CHECK(entry.kind == CampPieceKind::Station);
            LW_CHECK(entry.station != StationKind::None);
            stations.insert({ static_cast<int>(entry.station), entry.permanent });
        }
        LW_CHECK(FindCampKit(entry.kit_local) == &entry);
        LW_CHECK(FindCampPlaced(entry.placed_local) == &entry);
    }
    LW_CHECK_EQ(tents.size(), std::size_t{ 7 });
    LW_CHECK_EQ(stations.size(), std::size_t{ 10 }); // D270: 5 stations x 2
    LW_CHECK_EQ(campfires, 1);
    LW_CHECK(FindCampKit(0x999) == nullptr);
}

// Interior e "ja acampado" recusam ANTES de qualquer escolha: nada se tira de
// ninguem.
LW_TEST(Mapper_PlanMount_Refusals)
{
    const MapperParams params;
    MountRequest request = BothAvancadas();
    request.firewood = { { 0, 5 } };

    request.interior = true;
    auto plan = PlanMount(request, params);
    LW_CHECK(plan.refusal == MountRefusal::Interior);
    LW_CHECK(!plan.tent && plan.stations.empty() && !plan.campfire && plan.firewood_takes.empty());

    request.interior = false;
    request.camp_nearby = true;
    plan = PlanMount(request, params);
    LW_CHECK(plan.refusal == MountRefusal::AlreadyCamped);
    LW_CHECK(!plan.tent && plan.firewood_takes.empty());

    plan = PlanMount(MountRequest{}, params);
    LW_CHECK(plan.refusal == MountRefusal::NothingToMount);

    // Lenha de menos e nada mais: recusa, e a lenha fica com o dono.
    MountRequest wood_only;
    wood_only.firewood = { { 0, 1 } };
    plan = PlanMount(wood_only, params);
    LW_CHECK(plan.refusal == MountRefusal::NothingToMount);
    LW_CHECK(plan.firewood_takes.empty());
}

// O melhor GRAU do grupo inteiro, de quem estiver com ele: o seguidor carrega
// a especial, e ela vence a basica do jogador.
LW_TEST(Mapper_PlanMount_BestGradeAcrossGroup)
{
    const MapperParams params;
    MountRequest request;
    request.kits = { { kKitBasicaEncerada, 0, 1 }, { kKitEspecialForrada, 1, 1 } };
    const auto plan = PlanMount(request, params);
    LW_CHECK(plan.refusal == MountRefusal::None);
    LW_CHECK(plan.tent.has_value());
    LW_CHECK_EQ(plan.tent->entry->kit_local, kKitEspecialForrada);
    LW_CHECK_EQ(plan.tent->holder, 1);
    LW_CHECK(plan.material_scores.empty()); // so um material no grau vencedor
}

// Dois do mesmo kit: o jogador antes do seguidor.
LW_TEST(Mapper_PlanMount_PlayerBeforeFollower)
{
    const MapperParams params;
    MountRequest request;
    request.kits = { { kKitBasicaForrada, 2, 1 }, { kKitBasicaForrada, 0, 1 } };
    const auto plan = PlanMount(request, params);
    LW_CHECK_EQ(plan.tent->holder, 0);
}

// O material pelo scorer: o menor vence; empate fica com o primeiro do
// catalogo; sem scorer, o primeiro do catalogo.
LW_TEST(Mapper_PlanMount_MaterialByScorer)
{
    const MapperParams params;
    const auto request = BothAvancadas();

    auto plan = PlanMount(request, params, [](const Shelter& s, bool) {
        return s.material == ShelterMaterial::Forrada ? 10.0f : 20.0f;
    });
    LW_CHECK(plan.tent->entry->material == ShelterMaterial::Forrada);
    LW_CHECK_EQ(plan.material_scores.size(), std::size_t{ 2 });

    plan = PlanMount(request, params, [](const Shelter& s, bool) {
        return s.material == ShelterMaterial::Forrada ? 20.0f : 10.0f;
    });
    LW_CHECK(plan.tent->entry->material == ShelterMaterial::Encerada);

    plan = PlanMount(request, params, [](const Shelter& s, bool) {
        return s.material == ShelterMaterial::Forrada ? 10.005f : 10.0f;
    });
    LW_CHECK(plan.tent->entry->material == ShelterMaterial::Encerada);

    plan = PlanMount(request, params);
    LW_CHECK(plan.tent->entry->material == ShelterMaterial::Encerada);
    LW_CHECK(plan.material_scores.empty());
}

// PELO MODELO, e nao por tabela: na chuva fria a Forrada deixa a chuva entrar
// e o pelado encharca - a Encerada vence; na neve as duas barram (D034) e a
// Forrada, 4 pontos mais alta, vence.
LW_TEST(Mapper_PlanMount_MaterialByModel_RainAndSnow)
{
    const MapperParams params;
    const auto request = BothAvancadas();

    const auto rain = NakedIn(ColdNight(true));
    auto plan = PlanMount(request, params, ModelScorer(rain, params));
    LW_CHECK(plan.tent->entry->material == ShelterMaterial::Encerada);

    const auto snow = NakedIn(ColdNight(false));
    plan = PlanMount(request, params, ModelScorer(snow, params));
    LW_CHECK(plan.tent->entry->material == ShelterMaterial::Forrada);
    // Seco, a diferenca e o deslocamento do piso: 4 pontos.
    LW_CHECK_NEAR(plan.material_scores[0].score - plan.material_scores[1].score, 4.0, 0.05);
}

// O CONTROLE da derivacao: a mesma chuva, mas a Forrada passa a barrar a
// chuva pelo .ini. Nenhuma linha do planejador mudou, e a escolha muda - e o
// que uma tabela tempo->material nao faria.
LW_TEST(Mapper_PlanMount_MaterialByModel_FollowsMaterialParams)
{
    MapperParams params;
    params.material_forrada.barra_chuva = 1.0f;
    const auto rain = NakedIn(ColdNight(true));
    const auto plan = PlanMount(BothAvancadas(), params, ModelScorer(rain, params));
    LW_CHECK(plan.tent->entry->material == ShelterMaterial::Forrada);
}

// Quente, o piso nao morde (o max do D030): os dois candidatos dao o mesmo
// resultado e o empate fica com o primeiro do catalogo.
LW_TEST(Mapper_PlanMount_MaterialByModel_WarmIsATie)
{
    const MapperParams params;
    CellSnapshot warm;
    warm.has_region_weather = true;
    warm.region_snow_share = 0.0f;
    warm.game_hour = 13.0f;
    const auto harvest = NakedIn(warm);
    const auto plan = PlanMount(BothAvancadas(), params, ModelScorer(harvest, params));
    LW_CHECK_NEAR(plan.material_scores[0].score, plan.material_scores[1].score, 0.01);
    LW_CHECK(plan.tent->entry->material == ShelterMaterial::Encerada);
}

// Uma estacao de cada tipo; a descartavel antes da permanente (D188 - era a
// permanente antes, ate a rodada 11-14), com quem quer que esteja.
LW_TEST(Mapper_PlanMount_StationsSingleUseFirst)
{
    const MapperParams params;
    MountRequest request;
    // D240 (Fase 12 A): the field stations go up beside a pitched tent - the
    // tent kit is in the request since then.
    // Fase 12 F (D351): the medium tent, room for the two stations.
    request.kits = { { kKitAlchemyDisp, 0, 2 }, { kKitAlchemyPerm, 1, 1 }, { kKitCookingDisp, 0, 1 },
        { kKitAvancadaEncerada, 0, 1 } };
    request.firewood = { { 0, 6 } }; // D196: the pot only goes over a campfire (D223: 6)
    const auto plan = PlanMount(request, params);
    LW_CHECK(plan.tent.has_value());
    LW_CHECK_EQ(plan.stations.size(), std::size_t{ 2 });
    if (plan.stations.size() < 2) {
        return;
    }
    LW_CHECK_EQ(plan.stations[0].entry->kit_local, kKitAlchemyDisp);
    LW_CHECK_EQ(plan.stations[0].holder, 0);
    LW_CHECK_EQ(plan.stations[1].entry->kit_local, kKitCookingDisp);
    LW_CHECK(plan.refusal == MountRefusal::None);
}

// A lenha e do grupo: 1 com o jogador e 6 com o seguidor fazem a fogueira de
// 6 (D223), e sai do jogador primeiro.
LW_TEST(Mapper_PlanMount_FirewoodFromGroup)
{
    const MapperParams params;
    MountRequest request;
    request.firewood = { { 1, 6 }, { 0, 1 } };
    const auto plan = PlanMount(request, params);
    LW_CHECK(plan.campfire);
    LW_CHECK_EQ(plan.firewood_takes.size(), std::size_t{ 2 });
    LW_CHECK_EQ(plan.firewood_takes[0].holder, 0);
    LW_CHECK_EQ(plan.firewood_takes[0].count, 1);
    LW_CHECK_EQ(plan.firewood_takes[1].holder, 1);
    LW_CHECK_EQ(plan.firewood_takes[1].count, 5);

    MapperParams none;
    none.fogueira_lenha = 0.0f; // lenha zero desliga a fogueira, nao a da de graca
    LW_CHECK(!PlanMount(request, none).campfire);
}

// Onde as pecas vao: a tenda no jogador; a fogueira a frente, fora da tenda;
// as estacoes aos lados, fora da tenda, viradas para o centro.
LW_TEST(Mapper_Placement_Geometry)
{
    const MapperParams params;
    const Shelter basica{ ShelterGrade::Basica, ShelterMaterial::Encerada };
    const float units = kUnitsPerMeter;

    const auto tent = PlaceTent(1.0f);
    LW_CHECK_NEAR(tent.dx, 0.0, 1e-6);
    LW_CHECK_NEAR(tent.dy, 0.0, 1e-6);
    LW_CHECK_NEAR(tent.angle_z, 1.0, 1e-6);

    // Norte (0): a fogueira em +y, a raio + 1 m.
    auto fire = PlaceCampfire(0.0f, basica, params);
    LW_CHECK_NEAR(fire.dx, 0.0, 1e-3);
    // Fase 12 C (D250): at the front of the canvas, 2.5 m, + 1 m.
    LW_CHECK_NEAR(fire.dy, 3.5 * units, 1e-3);
    // Leste (pi/2): em +x.
    fire = PlaceCampfire(std::numbers::pi_v<float> / 2.0f, basica, params);
    LW_CHECK_NEAR(fire.dx, 3.5 * units, 1e-2);
    LW_CHECK_NEAR(fire.dy, 0.0, 1e-2);
    // Sem tenda, a 1.5 m.
    fire = PlaceCampfire(0.0f, Shelter{}, params);
    LW_CHECK_NEAR(fire.dy, 1.5 * units, 1e-3);

    const auto s0 = PlaceStation(0.0f, 0, basica, params);
    const auto s1 = PlaceStation(0.0f, 1, basica, params);
    const auto s2 = PlaceStation(0.0f, 2, basica, params);
    LW_CHECK_NEAR(s0.dx, 4.6 * units, 1e-3);
    LW_CHECK_NEAR(s1.dx, s0.dx, 1e-3);
    LW_CHECK_NEAR(s2.dx, s0.dx, 1e-3);
    LW_CHECK_NEAR(s0.dy - s1.dy, 2.1 * units, 1e-3);
    LW_CHECK_NEAR(s1.dy - s2.dy, 2.1 * units, 1e-3);
    LW_CHECK_NEAR(s0.angle_z, s1.angle_z, 1e-6);
    LW_CHECK_NEAR(s2.angle_z, s1.angle_z, 1e-6);

    // Nada nasce dentro da tenda de nenhum grau.
    for (const auto grade : { ShelterGrade::Basica, ShelterGrade::Avancada, ShelterGrade::Especial }) {
        const Shelter shelter{ grade, ShelterMaterial::Forrada };
        const float radius = GradeValuesOf(grade, params).raio_metros * units;
        LW_CHECK(std::hypot(PlaceCampfire(0.3f, shelter, params).dx, PlaceCampfire(0.3f, shelter, params).dy) > radius);
        for (int i = 0; i < 4; ++i) {
            const auto s = PlaceStation(0.3f, i, shelter, params);
            LW_CHECK(std::hypot(s.dx, s.dy) > radius);
            // E cabe no raio de levantar.
            LW_CHECK(std::hypot(s.dx, s.dy) <= params.acampamento_raio_metros * units);
        }
    }
}

// Levantar: tenda e estacao permanente voltam; a descartavel fica; o que e
// de fora do catalogo ou alem do raio nao e tocado.
LW_TEST(Mapper_PlanStrike_WhatComesBack)
{
    const MapperParams params;
    const std::vector<PlacedPiece> placed = {
        { kTentBasicaEncerada, 100.0f },
        { kStationAlchemyPerm, 300.0f },
        { kStationAlchemyDisp, 300.0f },
        { 0x999, 50.0f },
        { kTentAvancadaEncerada, 20.0f * kUnitsPerMeter },
    };
    const auto plan = PlanStrike(placed, params);
    LW_CHECK_EQ(plan.back_to_player.size(), std::size_t{ 2 });
    LW_CHECK_EQ(plan.back_to_player[0].index, std::size_t{ 0 });
    LW_CHECK_EQ(plan.back_to_player[1].index, std::size_t{ 1 });
    LW_CHECK_EQ(plan.removed.size(), std::size_t{ 1 });
    LW_CHECK_EQ(plan.removed[0].index, std::size_t{ 2 });

    LW_CHECK(CampTentNearby(placed, params));
    LW_CHECK(!CampTentNearby({ { kTentAvancadaEncerada, 20.0f * kUnitsPerMeter }, { kStationAlchemyPerm, 10.0f } }, params));
}

LW_TEST(BedPose_PhysicalMenuKeepsSleepAndConjuredChoices)
{
    using M = Longwinter::Mapper::CampMenu;
    using C = Longwinter::Mapper::TentChoice;
    namespace P = Longwinter::Mapper;
    const auto physical = P::CampMenuChoices(M::BedWithRest);
    LW_CHECK_EQ(physical.size(), 5u);
    LW_CHECK(P::CampMenuChoiceFromButton(M::BedWithRest, 0) == C::Sleep);
    LW_CHECK(P::CampMenuChoiceFromButton(M::BedWithRest, 1) == C::Sit);
    LW_CHECK(P::CampMenuChoiceFromButton(M::BedWithRest, 2) == C::LieDown);
    LW_CHECK(P::CampMenuChoiceFromButton(M::BedWithRest, 3) == C::Strike);
    LW_CHECK(P::CampMenuChoiceFromButton(M::BedWithRest, 4) == C::Leave);
    LW_CHECK(P::CampMenuChoiceFromButton(M::BedWithRest, -1) == C::Leave);
    LW_CHECK(P::CampMenuChoiceFromButton(M::BedWithRest, 255) == C::Leave);
    LW_CHECK_EQ(P::CampMenuChoices(M::Bed).size(), 3u);
    LW_CHECK(P::CampMenuChoiceFromButton(M::Bed, 0) == C::Sleep);
    LW_CHECK(P::CampMenuChoiceFromButton(M::Bed, 1) == C::Strike);
}

LW_TEST(BedPose_PlacementUsesRealMatCentreAndMeasuredHeights)
{
    namespace P = Longwinter::Mapper;
    P::LaidPiece mat;
    mat.x = -122880.0f;
    mat.y = 23400.0f;
    mat.support_z = 640.0f;
    mat.angle_z = 0.72f;
    mat.tilt = { 0.1f, -0.12f };
    for (const auto art : { P::BedArt::Vanilla, P::BedArt::Compact, P::BedArt::Normal }) {
        const auto at = P::BedRestPlacement(mat, art);
        const float offset = art == P::BedArt::Vanilla ? 9.73f : art == P::BedArt::Compact ? 15.49f : 18.22f;
        LW_CHECK_NEAR(at.x, mat.x, 0.01f);
        LW_CHECK_NEAR(at.y, mat.y, 0.01f);
        LW_CHECK_NEAR(*at.support_z, *mat.support_z + offset, 0.01f);
        LW_CHECK_NEAR(at.tilt.x, 0.0f, 0.01f);
        LW_CHECK_NEAR(at.tilt.y, 0.0f, 0.01f);
        LW_CHECK_NEAR(at.angle_z, -2.42159f, 0.0001f);
    }
}

LW_TEST(BedPose_HandoffWaitsForAckAndLetsFurnitureReleaseBeforeDelete)
{
    namespace P = Longwinter::Mapper;
    using F = P::BedRestPhase;
    using A = P::BedRestAction;
    LW_CHECK(P::StepBedRest(F::Loading, {}) == A::Wait);
    LW_CHECK(P::StepBedRest(F::Loading, { .elapsed = 2.0f }) == A::Retire);
    LW_CHECK(P::StepBedRest(F::Loading, { .marker_ready = true, .stop = true }) == A::Retire);
    LW_CHECK(P::StepBedRest(F::Loading, { .marker_ready = true }) == A::Enter);
    LW_CHECK(P::StepBedRest(F::Entering, { .occupied = true }) == A::Wait);
    LW_CHECK(P::StepBedRest(F::Entering, { .elapsed = 4.0f, .detached = true }) == A::Retire);
    LW_CHECK(P::StepBedRest(F::Entering, { .occupied = true, .seated = true }) == A::Rest);
    LW_CHECK(P::StepBedRest(F::Resting, { .occupied = true, .stop = true }) == A::Leave);
    LW_CHECK(P::StepBedRest(F::Leaving, { .elapsed = 4.0f, .occupied = true }) == A::Recover);
    LW_CHECK(P::StepBedRest(F::Leaving, { .elapsed = 4.0f }) == A::Wait);
    LW_CHECK(P::StepBedRest(F::Leaving, { .detached = true }) == A::Retire);
    LW_CHECK(P::StepBedRest(F::Reloading, { .occupied = true, .seated = true }) == A::Leave);
    LW_CHECK(P::StepBedRest(F::Reloading, { .elapsed = 1.0f, .detached = true }) == A::Wait);
    LW_CHECK(P::StepBedRest(F::Reloading, { .elapsed = 2.0f, .detached = true }) == A::Retire);
}

LW_TEST(BedrollGuard_TracksOnlyKnownFurnitureAcrossNativeTransitions)
{
    LW_CHECK_EQ(ObserveCampFurniture(0, 0, true), 0u);
    const auto bed = ObserveCampFurniture(0, 0xFF000801, true);
    LW_CHECK_EQ(bed, 0xFF000801u);
    LW_CHECK_EQ(ObserveCampFurniture(bed, 0, true), bed);
    LW_CHECK_EQ(ObserveCampFurniture(bed, 0, false), 0u);
    LW_CHECK_EQ(ObserveCampFurniture(bed, 0xFF000802, true), 0xFF000802u);
    LW_CHECK_EQ(ObserveCampFurniture(bed, bed, false), bed);
    LW_CHECK_EQ(ObserveCampFurniture(0, 0, true, bed), bed);
    LW_CHECK_EQ(ObserveCampFurniture(0, 0, false, bed), 0u);
    LW_CHECK_EQ(ObserveCampFurniture(0, 0xFF000802, true, bed), 0xFF000802u);
}

LW_TEST(BedrollGuard_ExactPhysicalPlanAndAwakePose)
{
    using Phase = BedRestPhase;
    LW_CHECK(!BedRestInUse(Phase::Loading, false, false, false, false));
    LW_CHECK(!BedRestInUse(Phase::Entering, false, false, false, false));
    LW_CHECK(BedRestInUse(Phase::Entering, true, false, false, false));
    LW_CHECK(BedRestInUse(Phase::Resting, true, true, false, false));
    LW_CHECK(BedRestInUse(Phase::Leaving, true, false, false, true));
    LW_CHECK(BedRestInUse(Phase::Reloading, false, false, false, true));
    LW_CHECK(!BedRestInUse(Phase::Leaving, true, false, false, false));
    LW_CHECK(!BedRestInUse(Phase::Resting, true, false, true, true));

    constexpr std::uint32_t bed = 11, tent = 12, other_bed = 51, other_tent = 52;
    constexpr std::uint32_t awake_marker = 13;
    const std::array owned{ bed, tent };
    const std::array own_tents{ tent };
    const std::array neighbor{ other_bed, other_tent };
    const std::array neighbor_tents{ other_tent };

    LW_CHECK(CampRemovalTouchesUse(bed, 0, owned, own_tents));
    LW_CHECK(!CampRemovalTouchesUse(bed, 0, neighbor, neighbor_tents));
    LW_CHECK(CampRemovalTouchesUse(awake_marker, tent, owned, own_tents));
    LW_CHECK(!CampRemovalTouchesUse(awake_marker, tent, neighbor, neighbor_tents));
    LW_CHECK(!CampRemovalTouchesUse(0, 0, owned, own_tents));

    int inventory = 0;
    bool tent_exists = true;
    const auto attempt = [&](std::uint32_t used, std::uint32_t pose_tent) {
        if (!CampRemovalTouchesUse(used, pose_tent, owned, own_tents)) {
            ++inventory;
            tent_exists = false;
        }
    };
    attempt(0, tent); // occupation can start after the confirmation was queued
    attempt(bed, 0);
    LW_CHECK_EQ(inventory, 0);
    LW_CHECK(tent_exists);
    attempt(0, 0);
    LW_CHECK_EQ(inventory, 1);
    LW_CHECK(!tent_exists);
}

LW_TEST(BedrollGuard_ConjuredExpiryWaitsForTheFirstSafeTick)
{
    constexpr std::uint32_t bed = 21, spare = 22, stale_unowned = 23;
    const std::array conjured_refs{ bed, spare, 0u };
    bool deferred = false;
    int expiry_lines = 0, removals = 0;
    const auto expire = [&](std::uint32_t used) {
        if (CampRemovalTouchesUse(used, 0, conjured_refs, {})) {
            expiry_lines += NoteDeferredCampExpiry(deferred) ? 1 : 0;
        } else {
            ++removals;
            deferred = false;
        }
    };

    expire(bed);
    expire(bed);
    expire(spare);
    LW_CHECK_EQ(expiry_lines, 1);
    LW_CHECK_EQ(removals, 0);
    LW_CHECK(deferred);
    expire(0);
    LW_CHECK_EQ(removals, 1);
    LW_CHECK(!deferred);
    LW_CHECK(!CampRemovalTouchesUse(stale_unowned, 0, conjured_refs, {}));
    LW_CHECK(CampRemovalTouchesUse(bed, 0, conjured_refs, {})); // applies to rollback/cleanup too
}
LW_TEST(Rodada1Camp_ExclusionOnlyBlocksNewOppositeCamp)
{
    using C = Longwinter::Mapper::CampCreation;
    using Longwinter::Mapper::CanCreateCamp;
    LW_CHECK(CanCreateCamp(C::PhysicalTent, false, false));
    LW_CHECK(!CanCreateCamp(C::PhysicalTent, false, true));
    LW_CHECK(CanCreateCamp(C::ConjuredShelter, false, false));
    LW_CHECK(!CanCreateCamp(C::ConjuredShelter, true, false));
    LW_CHECK(!CanCreateCamp(C::ConjuredShelter, true, true));
    LW_CHECK(!CanCreateCamp(C::PhysicalTent, true, true));
    LW_CHECK(CanCreateCamp(C::Other, true, true)); // standalone fire/station
}

LW_TEST(Rodada1Camp_PlayerMenusAndOwnedSleep)
{
    namespace P = Longwinter::Mapper;
    using M = P::CampMenu;
    using C = P::TentChoice;
    LW_CHECK(P::PlayerBedMenu(false, true, 100, 0, false, false) == M::BedWithRest);
    LW_CHECK(P::PlayerBedMenu(false, false, 100, 0, false, false) == M::Bed);
    LW_CHECK(P::PlayerBedMenu(true, true, 100, 0, false, false) == M::ConjuredBedWithRest);
    LW_CHECK(P::PlayerBedMenu(true, false, 100, 0, false, false) == M::ConjuredBed);
    for (const bool conjured : { false, true }) {
        LW_CHECK(P::PlayerBedMenu(conjured, true, 100, 100, true, true) == M::Sleeping);
        LW_CHECK(!P::PlayerBedMenu(conjured, true, 100, 101, true, true));
        LW_CHECK(!P::PlayerBedMenu(conjured, true, 100, 100, false, true));
        LW_CHECK(!P::PlayerBedMenu(conjured, true, 100, 0, false, true));
    }
    const auto exact = [](M menu, std::initializer_list<C> order) {
        return std::ranges::equal(P::CampMenuChoices(menu), order);
    };
    LW_CHECK(exact(M::Sitting, { C::LieDown, C::GetUp, C::Stay }));
    LW_CHECK(exact(M::LyingDown, { C::Sleep, C::Sit, C::GetUp, C::Stay }));
    LW_CHECK(exact(M::Sleeping, { C::GetUp, C::Stay }));
    LW_CHECK(exact(M::ConjuredBedWithRest, { C::Sleep, C::Sit, C::LieDown, C::Dismiss, C::Leave }));
    LW_CHECK(P::CampMenuChoiceFromButton(M::Sleeping, 255) == C::Leave);
}

LW_TEST(Rodada1Camp_PoseTransitionWaitsForReleaseAndProtectsConjuredOwner)
{
    namespace P = Longwinter::Mapper;
    using F = P::BedRestPhase;
    using C = P::TentChoice;
    LW_CHECK(!P::BedRestAfterRelease(F::Leaving, C::Sleep, false));
    LW_CHECK(!P::BedRestAfterRelease(F::Reloading, C::Sleep, true));
    LW_CHECK(!P::BedRestAfterRelease(F::Leaving, std::nullopt, true));
    LW_CHECK(!P::BedRestAfterRelease(F::Leaving, C::GetUp, true));
    for (const auto choice : { C::Sleep, C::Sit, C::LieDown }) {
        LW_CHECK(P::BedRestAfterRelease(F::Leaving, choice, true) == choice);
    }
    constexpr std::array<std::uint32_t, 1> exact_bed{100};
    constexpr std::array<std::uint32_t, 1> owner{120};
    LW_CHECK(P::CampRemovalTouchesUse(0, 120, exact_bed, owner));
    LW_CHECK(P::CampRemovalTouchesUse(100, 0, exact_bed, owner));
    LW_CHECK(!P::CampRemovalTouchesUse(101, 121, exact_bed, owner));
}

LW_TEST(Rodada1Camp_SpectralAwakeAnchorFollowsTheMeasuredFabric)
{
    namespace P = Longwinter::Mapper;
    P::LaidPiece mat;
    mat.x = 180.0f;
    mat.y = -20.0f;
    mat.support_z = 100.0f;
    const auto flat = P::BedRestPlacement(mat, P::BedArt::Spectral);
    LW_CHECK_NEAR(*flat.support_z, 113.12f, 1e-4f);
    mat.angle_z = 0.64f;
    mat.tilt = { 0.197745f, 0.0f }; // 11.33 degrees
    const auto slope = P::BedRestPlacement(mat, P::BedArt::Spectral);
    LW_CHECK_NEAR(*slope.support_z - *mat.support_z, 13.12f * std::cos(mat.tilt.x), 1e-4f);
    LW_CHECK_NEAR(std::hypot(slope.x - mat.x, slope.y - mat.y), 13.12f * std::sin(mat.tilt.x), 1e-4f);
    LW_CHECK_NEAR(slope.tilt.x, 0.0f, 1e-5f);
}

LW_TEST(Rodada2Camp_CameraReturnRequiresLiveOwnedPoseAndOriginalThirdPerson)
{
    namespace P = Longwinter::Mapper;
    using Phase = P::BedRestPhase;
    const P::BedRestObservation ready{ .marker_ready = true, .occupied = true, .seated = true };
    LW_CHECK(P::BedRestCanReturnCamera(Phase::Resting, ready, true, true, true));
    LW_CHECK(!P::BedRestCanReturnCamera(Phase::Resting, ready, false, true, true));
    LW_CHECK(!P::BedRestCanReturnCamera(Phase::Resting, ready, true, false, true));
    LW_CHECK(!P::BedRestCanReturnCamera(Phase::Resting, ready, true, true, false));
    for (const auto phase : { Phase::Loading, Phase::Entering, Phase::Leaving, Phase::Reloading }) {
        LW_CHECK(!P::BedRestCanReturnCamera(phase, ready, true, true, true));
    }
    for (const auto state : { &P::BedRestObservation::marker_ready, &P::BedRestObservation::occupied,
             &P::BedRestObservation::seated, &P::BedRestObservation::stop }) {
        auto blocked = ready;
        blocked.*state = !(blocked.*state);
        LW_CHECK(!P::BedRestCanReturnCamera(Phase::Resting, blocked, true, true, true));
    }
}

LW_TEST(Rodada3Camp_CameraIntentSurvivesFurnitureRecoveryWithSameRootAndTarget)
{
    namespace P = Longwinter::Mapper;
    LW_CHECK(P::BedRestKeepEntryCamera(true, true, false, false));
    LW_CHECK(P::BedRestKeepEntryCamera(true, false, true, true));
    LW_CHECK(!P::BedRestKeepEntryCamera(true, false, true, false));
    LW_CHECK(!P::BedRestKeepEntryCamera(false, false, true, true));
    LW_CHECK(!P::BedRestKeepEntryCamera(false, true, false, true));
    LW_CHECK(!P::BedRestKeepEntryCamera(true, false, false, true));
}

LW_TEST(Rodada3Camp_PlayerSleepAlignmentKeepsOldAndCalibratedLinks)
{
    namespace P = Longwinter::Mapper;
    P::LaidPiece mat;
    mat.support_z = 80.0f;
    for (const auto art : { P::BedArt::Spectral, P::BedArt::Compact }) {
        const auto stock = P::BedMarkerPose(mat, art);
        const auto tuned = P::BedMarkerPose(mat, art, true);
        const bool spectral = art == P::BedArt::Spectral;
        LW_CHECK_NEAR(tuned.y - stock.y, spectral ? -33.0f : -55.0f, 0.001f);
        LW_CHECK_NEAR(*tuned.support_z - *stock.support_z, spectral ? 11.0f : 17.0f, 0.001f);
        LW_CHECK(P::FitsBedMarker(mat, stock, art, true));
        LW_CHECK(P::FitsBedMarker(mat, tuned, art, true));
        LW_CHECK(!P::FitsBedMarker(mat, tuned, art));
        auto wrong_anchor = tuned;
        wrong_anchor.x += 25.0f;
        LW_CHECK(!P::FitsBedMarker(mat, wrong_anchor, art, true));
        auto tilted = mat;
        tilted.angle_z = 1.2f;
        tilted.tilt = { 0.07f, 0.1f };
        tilted.scale = 1.25f;
        const auto angled = P::BedMarkerPose(tilted, art, true);
        LW_CHECK(P::FitsBedMarker(tilted, angled, art, true));
        LW_CHECK(!P::FitsBedMarker(tilted, angled, art));
    }
    for (const auto art : { P::BedArt::Vanilla, P::BedArt::Normal }) {
        const auto stock = P::BedMarkerPose(mat, art);
        const auto tuned = P::BedMarkerPose(mat, art, true);
        LW_CHECK_NEAR(stock.y, tuned.y, 0.001f);
        LW_CHECK_NEAR(*stock.support_z, *tuned.support_z, 0.001f);
    }
}

LW_TEST(Rodada3Camp_ReclinedHeightAndLengthAreScopedToMeasuredMats)
{
    namespace P = Longwinter::Mapper;
    P::LaidPiece mat;
    mat.support_z = 80.0f;
    for (const auto art : { P::BedArt::Spectral, P::BedArt::Compact, P::BedArt::Normal, P::BedArt::Vanilla }) {
        const auto sit = P::BedRestPlacement(mat, art);
        const auto lie = P::BedRestPlacement(mat, art, P::TentChoice::LieDown);
        const float lift = art == P::BedArt::Spectral ? 5.0f : art == P::BedArt::Compact ? 8.0f : 0.0f;
        LW_CHECK_NEAR(*lie.support_z - *sit.support_z, lift, 0.001f);
        LW_CHECK_NEAR(lie.y - sit.y, art == P::BedArt::Compact || art == P::BedArt::Spectral ? -19.0f : 0.0f, 0.001f);
        LW_CHECK_NEAR(lie.angle_z, sit.angle_z, 0.001f);
    }
}

LW_TEST(Rodada3Camp_SpectralReseatingKeepsRecognizedPlayerSleepVariant)
{
    namespace P = Longwinter::Mapper;
    using Match = P::BedMarkerMatch;
    P::LaidPiece mat;
    mat.support_z = 80.0f;
    const auto legacy = P::BedMarkerPose(mat, P::BedArt::Spectral);
    const auto tuned = P::BedMarkerPose(mat, P::BedArt::Spectral, true);
    LW_CHECK(P::MatchSpectralBedMarker(mat, legacy, true) == Match::Layout);
    LW_CHECK(P::MatchSpectralBedMarker(mat, legacy, false) == Match::Layout);
    LW_CHECK(P::MatchSpectralBedMarker(mat, tuned, false) == Match::Unknown);
    auto from_save = tuned;
    from_save.y += 13.0f;
    LW_CHECK(P::MatchSpectralBedMarker(mat, from_save, true) == Match::PlayerSleep);
    auto refit = mat;
    refit.support_z = 110.0f;
    refit.tilt = { 0.05f, 0.08f };
    const auto recognized = P::MatchSpectralBedMarker(mat, from_save, true);
    const auto after = P::BedMarkerPose(refit, P::BedArt::Spectral, recognized == Match::PlayerSleep);
    LW_CHECK(P::MatchSpectralBedMarker(refit, after, true) == Match::PlayerSleep);
}

LW_TEST(Rodada4Camp_MaiorRecognizesBothReclineAnchorsAtApprovedHeight)
{
    namespace P = Longwinter::Mapper;
    P::LaidPiece mat;
    mat.support_z = 100.0f;
    const float pitch = 0.067f;
    mat.tilt = { pitch, 0.0f };
    const auto sit = P::BedRestPlacement(mat, P::BedArt::Spectral);
    auto previous_lie = sit;
    previous_lie.y += 5.0f * std::sin(pitch);
    *previous_lie.support_z += 5.0f * std::cos(pitch);
    const auto lie = P::BedRestPlacement(mat, P::BedArt::Spectral, P::TentChoice::LieDown);
    LW_CHECK_NEAR(lie.x, previous_lie.x, 0.001f);
    LW_CHECK_NEAR(lie.y - previous_lie.y, -19.0f * std::cos(pitch), 0.001f);
    LW_CHECK_NEAR(*lie.support_z - *previous_lie.support_z, 19.0f * std::sin(pitch), 0.001f);
    LW_CHECK(P::FitsBedRestPlacement(mat, sit, P::BedArt::Spectral));
    LW_CHECK(P::FitsBedRestPlacement(mat, previous_lie, P::BedArt::Spectral));
    LW_CHECK(P::FitsBedRestPlacement(mat, lie, P::BedArt::Spectral));
    previous_lie.angle_z += 0.2f;
    LW_CHECK(!P::FitsBedRestPlacement(mat, previous_lie, P::BedArt::Spectral));
}

LW_TEST(Rodada4Camp_SleepHandoffRequiresStableControlsAndOneNativeAttempt)
{
    namespace P = Longwinter::Mapper;
    using Action = P::BedSleepAction;
    const P::BedSleepObservation ready{ .target_valid = true, .controls_ready = true };
    for (const auto acknowledged : { false, true }) {
        P::BedSleepProgress sleep;
        LW_CHECK(P::StepBedSleepHandoff(sleep, ready, 0.05f) == Action::Wait);
        LW_CHECK(P::StepBedSleepHandoff(sleep, { .target_valid = true }, 0.05f) == Action::Wait);
        LW_CHECK_NEAR(sleep.stable, 0.0f, 0.001f);
        for (int frame = 0; frame < 3; ++frame) {
            LW_CHECK(P::StepBedSleepHandoff(sleep, ready, 0.05f) == Action::Wait);
        }
        LW_CHECK(P::StepBedSleepHandoff(sleep, ready, 0.05f) == Action::Activate);
        LW_CHECK(sleep.attempted);
        for (int frame = 0; frame < 25; ++frame) {
            LW_CHECK(P::StepBedSleepHandoff(sleep, ready, 0.2f) == Action::Wait);
        }
        if (acknowledged) {
            LW_CHECK(P::StepBedSleepHandoff(sleep, { .target_valid = true, .native_acknowledged = true }, 0.02f) == Action::Confirm);
        } else {
            for (int frame = 0; frame < 7; ++frame) {
                LW_CHECK(P::StepBedSleepHandoff(sleep, ready, 0.2f) == Action::Wait);
            }
            LW_CHECK(P::StepBedSleepHandoff(sleep, ready, 0.2f) == Action::Fallback);
        }
    }
}

LW_TEST(Rodada4Camp_SleepHandoffFallbackForUnavailableTargetOrControls)
{
    namespace P = Longwinter::Mapper;
    using Action = P::BedSleepAction;
    P::BedSleepProgress sleep;
    LW_CHECK(P::StepBedSleepHandoff(sleep, {}, 0.05f) == Action::Fallback);
    for (int frame = 0; frame < 5; ++frame) {
        LW_CHECK(P::StepBedSleepHandoff(sleep, { .target_valid = true }, 0.2f) == Action::Wait);
    }
    LW_CHECK(P::StepBedSleepHandoff(sleep, { .target_valid = true }, 0.2f) == Action::Fallback);
    LW_CHECK(!sleep.attempted);
}

LW_TEST(Rodada4Camp_SleepConfirmationAcceptsNativeBedOrSleepingMenuOnly)
{
    namespace P = Longwinter::Mapper;
    constexpr std::uint32_t bed = 0xFF001016;
    constexpr std::uint32_t other = 0xFF00103B;
    LW_CHECK(P::ConfirmsBedSleep(bed, bed, true, false));
    LW_CHECK(P::ConfirmsBedSleep(bed, 0, false, true));
    LW_CHECK(P::ConfirmsBedSleep(bed, bed, false, true));
    LW_CHECK(!P::ConfirmsBedSleep(bed, 0, true, false));
    LW_CHECK(!P::ConfirmsBedSleep(bed, bed, false, false));
    LW_CHECK(!P::ConfirmsBedSleep(bed, other, true, true));
    LW_CHECK(!P::ConfirmsBedSleep(0, 0, false, true));
}

LW_TEST(Rodada5Camp_RecoveredReleaseCanReachSleepWithoutRepeatingTheRequest)
{
    namespace P = Longwinter::Mapper;
    using Action = P::BedSleepAction;
    P::BedSleepObservation reading{ .target_valid = true, .recovered = true, .controls_ready = true };
    for (const auto delay : { 0.158f, 0.143f }) {
        P::BedSleepProgress sleep;
        // The first released tick in each physical case proves only distance from MoveTo.
        LW_CHECK(P::StepBedSleepHandoff(sleep, reading, delay) == Action::Wait);
        LW_CHECK(!sleep.attempted);
        reading.standing_after_recovery = true;
        for (int frame = 0; frame < 7; ++frame) {
            LW_CHECK(P::StepBedSleepHandoff(sleep, reading, 0.05f) == Action::Wait);
        }
        LW_CHECK(P::StepBedSleepHandoff(sleep, reading, 0.05f) == Action::Activate);
        LW_CHECK(P::StepBedSleepHandoff(sleep, reading, 0.05f) == Action::Wait);
        reading.native_acknowledged = true;
        LW_CHECK(P::StepBedSleepHandoff(sleep, reading, 0.05f) == Action::Confirm);
        reading.standing_after_recovery = false;
        reading.native_acknowledged = false;
    }
}

LW_TEST(Rodada5Camp_RecoveredCameraGetsOneRequestBeforeTheControlStabilityWindow)
{
    namespace P = Longwinter::Mapper;
    using Action = P::BedSleepAction;
    P::BedSleepProgress sleep;
    P::BedSleepObservation reading{ .target_valid = true, .recovered = true, .standing_after_recovery = true,
        .can_restore_camera = true };
    for (int frame = 0; frame < 4; ++frame) {
        LW_CHECK(P::StepBedSleepHandoff(sleep, reading, 0.05f) == Action::Wait);
    }
    LW_CHECK(P::StepBedSleepHandoff(sleep, reading, 0.05f) == Action::RestoreCamera);
    LW_CHECK(!sleep.attempted);
    LW_CHECK(P::StepBedSleepHandoff(sleep, reading, 0.05f) == Action::Wait);
    reading.controls_ready = true;
    LW_CHECK(P::StepBedSleepHandoff(sleep, reading, 0.05f) == Action::Wait);
    reading.standing_after_recovery = false;
    LW_CHECK(P::StepBedSleepHandoff(sleep, reading, 0.05f) == Action::Wait);
    LW_CHECK_NEAR(sleep.stable, 0.0f, 0.001f);
    reading.standing_after_recovery = true;
    for (int frame = 0; frame < 7; ++frame) {
        LW_CHECK(P::StepBedSleepHandoff(sleep, reading, 0.05f) == Action::Wait);
    }
    LW_CHECK(P::StepBedSleepHandoff(sleep, reading, 0.05f) == Action::Activate);
}

LW_TEST(Rodada5Camp_IncompleteRecoveryOrLostTargetFallsBackWithoutActivation)
{
    namespace P = Longwinter::Mapper;
    using Action = P::BedSleepAction;
    for (const bool standing : { false, true }) {
        P::BedSleepProgress sleep;
        P::BedSleepObservation reading{ .target_valid = true, .recovered = true,
            .standing_after_recovery = standing };
        for (int frame = 0; frame < 12; ++frame) {
            LW_CHECK(P::StepBedSleepHandoff(sleep, reading, 0.2f) == Action::Wait);
        }
        LW_CHECK(P::StepBedSleepHandoff(sleep, reading, 0.2f) == Action::Fallback);
        LW_CHECK(!sleep.attempted && !sleep.camera_requested);
        reading.target_valid = false;
        reading.controls_ready = true;
        reading.can_restore_camera = true;
        LW_CHECK(P::StepBedSleepHandoff(sleep, reading, 0.05f) == Action::Fallback);
    }
}
