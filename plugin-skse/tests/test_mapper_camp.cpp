// test_mapper_camp.cpp
// Longwinter - Fase 3a, Etapa A: o acampamento e o abrigo, no banco.
//
// Os esperados saem da ARITMETICA da instrucao da fase e das D023/D015, e
// nao do que o codigo imprime. A celula e a mesma de test_mapper_cell.cpp:
// o pior frio vanilla, T_lugar = 10 - 86*0.99 - 43 - 20 = -138.14 (D023),
// vento bruto -0.698*75 = -52.35; o conjunto de inverno (Hide nas quatro
// zonas) isola 90 e veda 0.40.

#include "TestFramework.h"

#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/Camp.h"
#include "Mapper/CellClimate.h"
#include "Mapper/Clothing.h"
#include "Mapper/Dump.h"

#include <cmath>
#include <limits>
#include <string>
#include <vector>

using namespace Longwinter::Mapper;
using namespace Longwinter::Engine::Thermal;

namespace
{
    CellSnapshot WorstVanillaBlizzard()
    {
        CellSnapshot blizzard;
        blizzard.has_region_weather = true;
        blizzard.region_snow_share = 0.99f; // D023
        blizzard.weather_snow = true;
        blizzard.weather_wind_speed = 0.698f;
        blizzard.game_hour = 2.0f;
        return blizzard;
    }

    std::vector<ClothingPiece> WinterSet()
    {
        std::vector<ClothingPiece> set;
        for (const std::uint32_t slots : { Slot::kBody, Slot::kHead | Slot::kHair, Slot::kHands, Slot::kFeet }) {
            ClothingPiece piece;
            piece.keyword_editor_ids = { "ArmorMaterialHide" };
            piece.armor_class = ArmorClass::Light;
            piece.slot_mask = slots;
            set.push_back(piece);
        }
        return set;
    }

    // O alvo alcancado, sem esperar a inercia.
    ThermalOutput Settle(const CellClimate& place, const ClothingTotals& clothing, Difficulty difficulty)
    {
        ThermalParams thermal;
        ThermalInput input;
        input.ambient_temp = place.ambient_temp;
        input.wind_raw = place.wind_raw;
        input.clothing_insulation = clothing.insulation;
        input.clothing_sealing = clothing.sealing;
        input.clothing_volume = clothing.volume;
        input.difficulty = difficulty;
        input.delta_seconds = 3.0f * 100000.0f;
        return Tick(input, thermal);
    }

    CellClimate Sheltered(ShelterGrade grade)
    {
        MapperParams params;
        return ApplyShelter(DeriveCellClimate(WorstVanillaBlizzard(), params), ShelterValuesOf(grade, params));
    }
}

// Os tres graus contra o pior frio vanilla, Intermediario, vestido e seco.
// A tabela da instrucao da fase (secao "Os estados de abrigo"), e a conta
// com os numeros de hoje:
//
//   grau        lugar      vento efetivo   T_alvo (instrucao)  (D023)
//   nenhum     -138.14       -31.41          -79.4            -79.55
//   Lona       -124.33       -15.71          -49.9            -50.03
//   Viagem     -113.27        -7.85          -31.1            -31.13
//   Inverno    -102.22        -3.14          -15.1            -15.36
//
// MARGEM DECLARADA: 0.5. A instrucao fez a conta com o -138.0 da D015; a
// D023 leva o lugar a -138.14, e a diferenca por grau fica abaixo de 0.3.
//
// Os ESTAGIOS saem do StageTable, e dois divergem do rotulo da instrucao
// (Docs\DECISIONS.md D029): -15.4 e Fresco, nao ComFrio; e a Lona fica
// na FRONTEIRA -50 - Congelando por 0.03 -, entao aqui ela so se afirma
// fora da Hipotermia e fora do conforto (TESTPLAN T017).
LW_TEST(Mapper_Shelter_ThreeGrades_WorstVanillaCold)
{
    MapperParams params;
    const auto winter = MapClothing(WinterSet(), params);

    const auto none = Settle(Sheltered(ShelterGrade::None), winter, Difficulty::Intermediario);
    const auto lona = Settle(Sheltered(ShelterGrade::Lona), winter, Difficulty::Intermediario);
    const auto viagem = Settle(Sheltered(ShelterGrade::Viagem), winter, Difficulty::Intermediario);
    const auto inverno = Settle(Sheltered(ShelterGrade::Inverno), winter, Difficulty::Intermediario);

    LW_CHECK_NEAR(none.body_temp, -79.4, 0.5);
    LW_CHECK_NEAR(lona.body_temp, -49.9, 0.5);
    LW_CHECK_NEAR(viagem.body_temp, -31.1, 0.5);
    LW_CHECK_NEAR(inverno.body_temp, -15.1, 0.5);

    LW_CHECK(none.stage == Stage::Hipotermia);
    LW_CHECK(lona.body_temp > -70.0f && lona.body_temp <= -25.0f);
    LW_CHECK(viagem.stage == Stage::ComFrio);
    LW_CHECK(inverno.stage == Stage::Fresco);

    // Cada grau e melhor que o anterior.
    LW_CHECK(lona.body_temp > none.body_temp);
    LW_CHECK(viagem.body_temp > lona.body_temp);
    LW_CHECK(inverno.body_temp > viagem.body_temp);
}

// Pelado na melhor tenda morre: sem vedacao o vento cortado chega inteiro,
// -102.22 + (-5.235) = -107.46, alem do -90. A tenda nao resgata quem nao
// se vestiu - no Intermediario e no Realista.
//
// NO BASICO ELA RESGATA, e a instrucao dizia que nao: -107.46 * 0.6 =
// -64.5, Congelando. Este caso afirma o comportamento de hoje, e e o item
// T018 do TESTPLAN - quem mudar a severidade ou o abrigo vai ver este caso
// quebrar, e deve ir la.
LW_TEST(Mapper_Shelter_NakedInBestTent)
{
    const ClothingTotals naked{};
    const auto place = Sheltered(ShelterGrade::Inverno);
    LW_CHECK_NEAR(place.ambient_temp + place.wind_raw, -107.46, 0.05);

    LW_CHECK(Settle(place, naked, Difficulty::Intermediario).stage == Stage::Morte);
    LW_CHECK(Settle(place, naked, Difficulty::Realista).stage == Stage::Morte);

    const auto basico = Settle(place, naked, Difficulty::Basico);
    LW_CHECK_NEAR(basico.body_temp, -64.48, 0.05); // T018: resgata no Basico
    LW_CHECK(basico.stage == Stage::Congelando);
}

// No Realista a melhor tenda nao basta: (-102.22 - 3.14) * 1.4 + 90 = -57.5.
LW_TEST(Mapper_Shelter_RealistaBestTent_Congelando)
{
    MapperParams params;
    const auto winter = MapClothing(WinterSet(), params);
    const auto out = Settle(Sheltered(ShelterGrade::Inverno), winter, Difficulty::Realista);
    LW_CHECK_NEAR(out.body_temp, -57.51, 0.05);
    LW_CHECK(out.stage == Stage::Congelando);
}

// O DEFEITO CONHECIDO, afirmado como e hoje: no Basico, a melhor tenda no
// pior frio da (-105.36) * 0.6 + 90 = +26.8 - Quente, com a penalidade de
// conjuracao - dentro da tenda, numa nevasca, no nivel que devia perdoar.
// E a mesma aritmetica do T010 (roupa somando por cima de um lugar
// brando), e se conserta pelo mesmo lado - TESTPLAN T016. NAO se poe teto
// so na tenda. Quando alguem consertar, este caso quebra DE PROPOSITO.
LW_TEST(Mapper_Shelter_BasicoBestTent_Overheats_KnownDefect_T016)
{
    MapperParams params;
    const auto winter = MapClothing(WinterSet(), params);
    const auto out = Settle(Sheltered(ShelterGrade::Inverno), winter, Difficulty::Basico);
    LW_CHECK(out.body_temp > 25.0f);
    LW_CHECK_NEAR(out.body_temp, 26.78, 0.05);
    LW_CHECK(out.stage == Stage::Quente);
}

// A contracao e em direcao a 0: sobre um lugar QUENTE o abrigo baixa - a
// sombra da lona. 20 * (1 - 0.18) = 16.4. E o vento cai do mesmo jeito.
LW_TEST(Mapper_Shelter_WarmPlace_GoesDown)
{
    MapperParams params;
    CellClimate warm;
    warm.ambient_temp = 20.0f;
    warm.wind_raw = -10.0f;
    const auto out = ApplyShelter(warm, ShelterValuesOf(ShelterGrade::Viagem, params));
    LW_CHECK_NEAR(out.ambient_temp, 16.4, 1e-4);
    LW_CHECK(out.ambient_temp < warm.ambient_temp);
    LW_CHECK_NEAR(out.wind_raw, -2.5, 1e-4);
}

// fracao 0 e corte 0 sao identidade - e None e isso.
LW_TEST(Mapper_Shelter_ZeroIsIdentity)
{
    MapperParams params;
    const auto place = DeriveCellClimate(WorstVanillaBlizzard(), params);
    const auto out = ApplyShelter(place, ShelterValues{});
    LW_CHECK_EQ(out.ambient_temp, place.ambient_temp);
    LW_CHECK_EQ(out.wind_raw, place.wind_raw);
    LW_CHECK(out.source == place.source);
    const auto none = ApplyShelter(place, ShelterValuesOf(ShelterGrade::None, params));
    LW_CHECK_EQ(none.ambient_temp, place.ambient_temp);
    LW_CHECK_EQ(none.wind_raw, place.wind_raw);
}

// Tenda nao e casa: a fracao satura em 0.95, e lixo vira identidade.
LW_TEST(Mapper_Shelter_Clamps_AndNaNIsIdentity)
{
    CellClimate place;
    place.ambient_temp = -100.0f;
    place.wind_raw = -50.0f;
    const auto huge = ApplyShelter(place, ShelterValues{ 5.0f, 2.0f, 1.0f });
    LW_CHECK_NEAR(huge.ambient_temp, -5.0, 1e-4);
    LW_CHECK_NEAR(huge.wind_raw, 0.0, 1e-6);
    LW_CHECK_NEAR(huge.shelter_fraction, 0.95, 1e-6);

    const float nan = std::numeric_limits<float>::quiet_NaN();
    const auto garbage = ApplyShelter(place, ShelterValues{ nan, -3.0f, nan });
    LW_CHECK_EQ(garbage.ambient_temp, place.ambient_temp);
    LW_CHECK_EQ(garbage.wind_raw, place.wind_raw);
}

// Em qual abrigo o ator esta: o melhor DENTRO DO PROPRIO RAIO, nunca a
// soma. A tenda de inverno a 3 m (raio 3.5) conta; a de viagem a 3 m (raio
// 2.0) nao.
LW_TEST(Mapper_Shelter_Resolve_BestWithinOwnRadius)
{
    MapperParams params;
    constexpr float m = kUnitsPerMeter;
    LW_CHECK(ResolveShelter({}, params) == ShelterGrade::None);
    LW_CHECK(ResolveShelter({ { ShelterGrade::Lona, 1.0f * m }, { ShelterGrade::Viagem, 1.5f * m } }, params)
             == ShelterGrade::Viagem);
    LW_CHECK(ResolveShelter({ { ShelterGrade::Viagem, 3.0f * m } }, params) == ShelterGrade::None);
    LW_CHECK(ResolveShelter({ { ShelterGrade::Inverno, 3.0f * m } }, params) == ShelterGrade::Inverno);
    LW_CHECK(ResolveShelter({ { ShelterGrade::Inverno, 3.6f * m }, { ShelterGrade::Lona, 0.5f * m } }, params)
             == ShelterGrade::Lona);
    const float nan = std::numeric_limits<float>::quiet_NaN();
    LW_CHECK(ResolveShelter({ { ShelterGrade::Inverno, nan } }, params) == ShelterGrade::None);
}

// O fardo, o melhor abrigo, e o que sobra no chao (Q15).
LW_TEST(Mapper_Camp_Bundle_BestShelter_Strike)
{
    const CampPiece lona{ "LW_Lona", CampPieceKind::Tent, ShelterGrade::Lona, false, 4.0f };
    const CampPiece viagem{ "LW_TendaViagem", CampPieceKind::Tent, ShelterGrade::Viagem, false, 10.0f };
    const CampPiece fogueira{ "LW_Fogueira", CampPieceKind::Campfire, ShelterGrade::Inverno, true, 0.0f };
    const CampPiece alquimia_perm{ "LW_AlquimiaPermanente", CampPieceKind::Station, ShelterGrade::None, true, 8.0f };
    const CampPiece alquimia_desc{ "LW_AlquimiaDescartavel", CampPieceKind::Station, ShelterGrade::None, false, 2.0f };
    const CampPiece lixo{ "LW_Lixo", CampPieceKind::Station, ShelterGrade::None, true, -5.0f };

    // O fardo pesa a soma; peso negativo nao desconta.
    LW_CHECK_NEAR(BundleWeight({ lona, viagem, alquimia_perm, alquimia_desc }), 24.0, 1e-5);
    LW_CHECK_NEAR(BundleWeight({ lona, lixo }), 4.0, 1e-5);
    LW_CHECK_NEAR(BundleWeight({}), 0.0, 1e-6);

    // O melhor abrigo, nao a soma; e so tenda da abrigo - a fogueira
    // marcada com grau nao abriga ninguem.
    const std::vector<CampPiece> mounted{ lona, viagem, fogueira, alquimia_perm, alquimia_desc };
    LW_CHECK(BestShelter(mounted) == ShelterGrade::Viagem);
    LW_CHECK(BestShelter({ fogueira, alquimia_perm }) == ShelterGrade::None);

    // A regra e do tipo: tenda sempre volta, fogueira nunca - mesmo marcada
    // permanente -, estacao conforme a versao.
    LW_CHECK(IsReusable(lona));
    LW_CHECK(!IsReusable(fogueira));
    LW_CHECK(IsReusable(alquimia_perm));
    LW_CHECK(!IsReusable(alquimia_desc));

    const auto struck = StrikeCamp(mounted);
    LW_CHECK_EQ(struck.back_to_bundle.size(), static_cast<std::size_t>(3));
    LW_CHECK_EQ(struck.left_behind.size(), static_cast<std::size_t>(2));
    LW_CHECK(struck.left_behind[0].id == "LW_Fogueira");
    LW_CHECK(struck.left_behind[1].id == "LW_AlquimiaDescartavel");
    LW_CHECK_NEAR(BundleWeight(struck.back_to_bundle), 22.0, 1e-5);
}

// A varredura do grupo (Q21): o jogador sempre; seguidor RECRUTADO dentro
// do raio (25 m); quem ficou na cidade, nao; quem nao e seguidor, nunca.
LW_TEST(Mapper_Camp_GroupSweep_RecruitedWithinRadius)
{
    MapperParams params;
    constexpr float m = kUnitsPerMeter;
    LW_CHECK(CountsForGroupSweep({ true, false, 0.0f }, params));
    LW_CHECK(CountsForGroupSweep({ false, true, 7.0f * m }, params));   // a dez passos
    LW_CHECK(CountsForGroupSweep({ false, true, 25.0f * m }, params));  // na borda
    LW_CHECK(!CountsForGroupSweep({ false, true, 26.0f * m }, params));
    LW_CHECK(!CountsForGroupSweep({ false, true, 5000.0f * m }, params)); // parado na cidade
    LW_CHECK(!CountsForGroupSweep({ false, false, 1.0f * m }, params));  // nao recrutado
    const float nan = std::numeric_limits<float>::quiet_NaN();
    LW_CHECK(!CountsForGroupSweep({ false, true, nan }, params));
}

// O encanamento: o abrigo entra pelo Assemble, depois do estado da celula,
// e chega ao ThermalInput so como ambiente e vento - o nucleo nao aprende o
// que e tenda (G4). A derivada do log continua a de antes do abrigo.
LW_TEST(Mapper_Assemble_AppliesShelter_AfterCellState)
{
    MapperParams mapper;
    ThermalParams thermal;
    constexpr float m = kUnitsPerMeter;

    Harvest harvest;
    harvest.cell = WorstVanillaBlizzard();
    harvest.shelters = { { ShelterGrade::Inverno, 1.0f * m } };

    CellTemperatureState cells;
    const auto inside = Assemble(harvest, {}, cells, 3.0f, mapper, thermal);
    LW_CHECK(inside.shelter == ShelterGrade::Inverno);
    LW_CHECK_NEAR(inside.cell.ambient_temp, -138.14, 0.01);          // derivada, sem abrigo
    LW_CHECK_NEAR(inside.input.ambient_temp, -138.14 * 0.74, 0.01);  // -102.22
    LW_CHECK_NEAR(inside.input.wind_raw, -52.35 * 0.10, 0.01);       // -5.235
    LW_CHECK_NEAR(inside.sheltered.shelter_fraction, 0.26, 1e-6);

    harvest.shelters = { { ShelterGrade::Inverno, 10.0f * m } };
    CellTemperatureState cells_out;
    const auto outside = Assemble(harvest, {}, cells_out, 3.0f, mapper, thermal);
    LW_CHECK(outside.shelter == ShelterGrade::None);
    LW_CHECK_NEAR(outside.input.ambient_temp, -138.14, 0.01);
    LW_CHECK_NEAR(outside.input.wind_raw, -52.35, 0.01);

    const std::string line = FormatTickDump(harvest, inside, Tick(inside.input, thermal));
    LW_CHECK(line.find(" shelter=Inverno ") != std::string::npos);
    LW_CHECK(line.find(" shelter_fraction=0.260 ") != std::string::npos);
    LW_CHECK(line.find(" shelter_wind_cut=0.900 ") != std::string::npos);
}
