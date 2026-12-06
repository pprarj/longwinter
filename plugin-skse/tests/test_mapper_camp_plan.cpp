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

#include <cmath>
#include <numbers>
#include <set>
#include <vector>

using namespace Longwinter::Mapper;
using namespace Longwinter::Engine::Thermal;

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
