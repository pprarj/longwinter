// test_rest.cpp
// Fase 3b - conforto e descanso. O conforto e a SOMA do montado (o abrigo e
// o MELHOR); a soma vira duracao, a duracao se acumula no acampamento ate o
// teto e corre fora dele; descansado, o nucleo aquece mais rapido do lado
// frio e acumula menos divida.

#include "TestFramework.h"

#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Camp.h"
#include "Mapper/CampPlan.h"
#include "Mapper/Rest.h"

#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

using namespace Longwinter::Engine::Thermal;
using namespace Longwinter::Mapper;

namespace
{
    CampPiece Tent(ShelterGrade grade, float comfort)
    {
        CampPiece piece;
        piece.kind = CampPieceKind::Tent;
        piece.shelter = { grade, ShelterMaterial::Encerada };
        piece.permanent = true;
        piece.comfort = comfort;
        return piece;
    }

    CampPiece Station(float comfort)
    {
        CampPiece piece;
        piece.kind = CampPieceKind::Station;
        piece.comfort = comfort;
        return piece;
    }

    // Ids locais do catalogo gerado: o que se monta.
    constexpr std::uint32_t kTentBasicaEncerada = 0x810;
    constexpr std::uint32_t kTentEspecialForrada = 0x815;
    constexpr std::uint32_t kAlchemyPerm = 0x820;
    constexpr std::uint32_t kCookingPerm = 0x822;
    constexpr std::uint32_t kTanningDisp = 0x825;
    constexpr std::uint32_t kGrindstonePerm = 0x826;

    // Tiques ate sair do frio (T_corpo >= -25, fora de ComFrio) a partir
    // da Hipotermia, num lugar morno. `rested` recalcula os parametros a
    // cada tique pelo T_corpo anterior, como o runtime faz.
    int TicksOutOfCold(bool rested)
    {
        const ThermalParams base;
        ThermalInput input;
        input.ambient_temp = 30.0f;
        input.prev_body_temp = -80.0f;
        input.delta_seconds = 3.0f;
        for (int tick = 1; tick <= 1000; ++tick) {
            const ThermalParams params = rested ? RestedParams(base, input.prev_body_temp) : base;
            const ThermalOutput out = Tick(input, params);
            if (out.body_temp >= -25.0f) {
                return tick;
            }
            input.prev_body_temp = out.body_temp;
            input.prev_exposure_debt = out.exposure_debt;
        }
        return -1;
    }
}

// --- O conforto e soma; o abrigo e o melhor ---

// O caso que amarra as duas regras: se alguem "simplificar" uma na outra,
// um dos dois lados deste teste quebra.
LW_TEST(Rest_ComfortSums_ShelterDoesNotDouble)
{
    const std::vector<CampPiece> mounted = { Tent(ShelterGrade::Basica, 4.0f), Station(3.0f), Station(2.0f), Station(1.0f) };
    LW_CHECK_NEAR(ComfortSum(mounted), 10.0f, 0.0001);

    const std::vector<CampPiece> two_tents = { Tent(ShelterGrade::Basica, 4.0f), Tent(ShelterGrade::Basica, 4.0f) };
    LW_CHECK_NEAR(ComfortSum(two_tents), 8.0f, 0.0001);             // conforto: soma
    LW_CHECK(BestShelter(two_tents).grade == ShelterGrade::Basica); // abrigo: nao vira Avancada

    const std::vector<CampPiece> mixed = { Tent(ShelterGrade::Basica, 4.0f), Tent(ShelterGrade::Especial, 8.0f) };
    LW_CHECK_NEAR(ComfortSum(mixed), 12.0f, 0.0001);
    LW_CHECK(BestShelter(mixed).grade == ShelterGrade::Especial);
}

LW_TEST(Rest_ComfortSum_IgnoresNegativeAndNaN)
{
    const std::vector<CampPiece> pieces = { Station(2.0f), Station(-5.0f), Station(std::numeric_limits<float>::quiet_NaN()) };
    LW_CHECK_NEAR(ComfortSum(pieces), 2.0f, 0.0001);
}

// O catalogo gerado carrega o conforto, e o par permanente/descartavel de
// uma estacao da o MESMO conforto.
LW_TEST(Rest_Catalog_CarriesComfort_PairShares)
{
    for (const auto& entry : CampCatalog()) {
        if (entry.kind == CampPieceKind::Campfire) {
            // Fase 12 A (D239): the fire kit carries none - a lit fire gives
            // conforto_fogueira in camp, and an unlit one nothing.
            LW_CHECK_NEAR(entry.comfort, 0.0f, 0.0001);
            continue;
        }
        LW_CHECK(entry.comfort > 0.0f);
        LW_CHECK_NEAR(ToCampPiece(entry).comfort, entry.comfort, 0.0001);
        if (entry.kind != CampPieceKind::Station) {
            continue;
        }
        for (const auto& other : CampCatalog()) {
            if (other.kind == CampPieceKind::Station && other.station == entry.station) {
                LW_CHECK_NEAR(other.comfort, entry.comfort, 0.0001);
            }
        }
    }
}

// --- O acampamento em volta do jogador ---

LW_TEST(Rest_ResolveCamp_FullCamp_IsOneGameHour)
{
    const MapperParams params;
    const std::vector<PlacedPiece> placed = {
        { kTentEspecialForrada, 0.0f },
        { kAlchemyPerm, 300.0f },
        { kCookingPerm, 300.0f },
        { kTanningDisp, 400.0f },
        { kGrindstonePerm, 400.0f },
    };
    const CampComfort camp = ResolveCampComfort(placed, true, params);
    LW_CHECK(camp.in_camp);
    LW_CHECK(camp.campfire);
    LW_CHECK_EQ(camp.pieces, 5);
    LW_CHECK_NEAR(camp.comfort, 20.0f, 0.0001); // 9 + 2 + 3 + 2 + 1 + fogueira 3

    // D293 (Fase 16): 20 pontos * 1440 s de jogo = 28800 s de jogo = 8 horas
    // (o Rested vanilla); na escala 20, 1440 s de efeito (era 180, uma hora).
    LW_CHECK_NEAR(RestCapSeconds(camp.comfort, params, 20.0f), 1440.0f, 0.001);
    // Em outra escala as 8 horas de jogo continuam 8 horas de jogo.
    LW_CHECK_NEAR(RestCapSeconds(camp.comfort, params, 10.0f) * 10.0f, 28800.0f, 0.1);
}

LW_TEST(Rest_ResolveCamp_TentAlone_WellBelowFull)
{
    const MapperParams params;
    const std::vector<PlacedPiece> placed = { { kTentBasicaEncerada, 0.0f } };
    const CampComfort camp = ResolveCampComfort(placed, false, params);
    LW_CHECK(camp.in_camp);
    LW_CHECK_NEAR(camp.comfort, 4.0f, 0.0001);
    LW_CHECK_NEAR(RestCapSeconds(camp.comfort, params, 20.0f), 288.0f, 0.001); // D293: 96 min de jogo (era 12)
}

// Sem tenda nao ha acampamento (nao-escopo 7): estacao e fogueira sozinhas
// nao dao conforto nenhum.
LW_TEST(Rest_ResolveCamp_NoTent_NoCamp)
{
    const MapperParams params;
    const std::vector<PlacedPiece> placed = { { kCookingPerm, 100.0f }, { kAlchemyPerm, 100.0f } };
    const CampComfort camp = ResolveCampComfort(placed, true, params);
    LW_CHECK(!camp.in_camp);
    LW_CHECK_NEAR(camp.comfort, 0.0f, 0.0001);
    LW_CHECK(!camp.campfire);
}

LW_TEST(Rest_ResolveCamp_OutsideRadius_DoesNotCount)
{
    const MapperParams params;
    const float beyond = (params.acampamento_raio_metros + 1.0f) * kUnitsPerMeter;

    const std::vector<PlacedPiece> far_tent = { { kTentBasicaEncerada, beyond } };
    LW_CHECK(!ResolveCampComfort(far_tent, false, params).in_camp);

    const std::vector<PlacedPiece> far_station = { { kTentBasicaEncerada, 0.0f }, { kCookingPerm, beyond } };
    const CampComfort camp = ResolveCampComfort(far_station, false, params);
    LW_CHECK(camp.in_camp);
    LW_CHECK_NEAR(camp.comfort, 4.0f, 0.0001);
}

// --- Conforto zero ---

LW_TEST(Rest_ZeroComfort_ZeroDuration_NoEffect)
{
    const MapperParams params;
    const float cap = RestCapSeconds(0.0f, params, 20.0f);
    LW_CHECK_NEAR(cap, 0.0f, 0.0001);

    float remaining = 0.0f;
    for (int i = 0; i < 100; ++i) {
        remaining = StepRest(remaining, true, cap, 3.0f, params);
    }
    LW_CHECK_NEAR(remaining, 0.0f, 0.0001);
    LW_CHECK(!IsRested(remaining));
    LW_CHECK_NEAR(RestOnSleep(remaining, true, cap), 0.0f, 0.0001);

    // Sem descanso, o tique usa os parametros de sempre, byte a byte.
    const ThermalParams base;
    const ThermalParams used = IsRested(remaining) ? RestedParams(base, -80.0f) : base;
    LW_CHECK(std::memcmp(&used, &base, sizeof(ThermalParams)) == 0);
}

// --- O acumulo, o teto e o decaimento ---

LW_TEST(Rest_Accumulates_UpToCap_ThenRunsOutOutside)
{
    const MapperParams params;
    const float cap = 36.0f;
    float remaining = 0.0f;
    int ticks_to_fill = 0;
    for (int i = 1; i <= 100; ++i) {
        remaining = StepRest(remaining, true, cap, 3.0f, params);
        LW_CHECK(remaining <= cap + 0.0001f);
        if (ticks_to_fill == 0 && remaining >= cap) {
            ticks_to_fill = i;
        }
    }
    LW_CHECK_NEAR(remaining, cap, 0.0001);
    LW_CHECK_EQ(ticks_to_fill, 12); // 36 s a 1 s/s, tiques de 3 s

    int ticks_to_empty = 0;
    for (int i = 1; i <= 100; ++i) {
        remaining = StepRest(remaining, false, cap, 3.0f, params);
        LW_CHECK(remaining >= 0.0f);
        if (ticks_to_empty == 0 && remaining <= 0.0f) {
            ticks_to_empty = i;
        }
    }
    LW_CHECK_NEAR(remaining, 0.0f, 0.0001);
    LW_CHECK_EQ(ticks_to_empty, 12);
    LW_CHECK(!IsRested(remaining));
}

// Dormiu num acampamento melhor e esta num pior: o descanso corre, mas nao
// desce abaixo do que o acampamento de agora daria.
LW_TEST(Rest_AboveCap_InCamp_RunsDownToCapNotBelow)
{
    const MapperParams params;
    float remaining = 180.0f;
    for (int i = 0; i < 200; ++i) {
        remaining = StepRest(remaining, true, 36.0f, 3.0f, params);
    }
    LW_CHECK_NEAR(remaining, 36.0f, 0.0001);
}

LW_TEST(Rest_Sleep_InCamp_GivesFull)
{
    LW_CHECK_NEAR(RestOnSleep(10.0f, true, 180.0f), 180.0f, 0.0001);
    LW_CHECK_NEAR(RestOnSleep(10.0f, false, 180.0f), 10.0f, 0.0001);
    LW_CHECK_NEAR(RestOnSleep(200.0f, true, 180.0f), 200.0f, 0.0001); // nunca tira
}

LW_TEST(Rest_Degenerate_InputsDoNotProduceNaN)
{
    const MapperParams params;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    LW_CHECK_NEAR(RestCapSeconds(20.0f, params, 0.0f), 1440.0f, 0.001); // escala 0 usa 20 (D293: 1440 s/ponto)
    LW_CHECK_NEAR(RestCapSeconds(20.0f, params, nan), 1440.0f, 0.001);
    LW_CHECK_NEAR(RestCapSeconds(nan, params, 20.0f), 0.0f, 0.0001);
    LW_CHECK_NEAR(StepRest(nan, true, 36.0f, 3.0f, params), 3.0f, 0.0001);
    LW_CHECK_NEAR(StepRest(10.0f, false, 36.0f, nan, params), 10.0f, 0.0001);
    LW_CHECK(!IsRested(nan));
}

// --- O que o descanso faz, no nucleo ---

// Com descanso, sair da Hipotermia (-80) ate fora de ComFrio (-25), num
// lugar a +30, leva menos tiques: 20 sem, 13 com (bonus 0.5, medido nesta
// suite em 2026-09-25).
LW_TEST(Rest_WarmingFromHypothermia_TakesFewerTicks)
{
    const int plain = TicksOutOfCold(false);
    const int rested = TicksOutOfCold(true);
    LW_CHECK(plain > 0);
    LW_CHECK(rested > 0);
    LW_CHECK(rested < plain);
    LW_CHECK_EQ(plain, 20);  // 60 s de jogo, tiques de 3 s
    LW_CHECK_EQ(rested, 13); // 39 s
}

// So do lado frio: do lado quente o descanso nao acelera o aquecimento, e
// o vestido em interior aquecido, que ja cruza para Superaquecido, nao piora.
LW_TEST(Rest_WarmingBonus_ColdSideOnly)
{
    const ThermalParams base;
    LW_CHECK_NEAR(RestedParams(base, -10.0f).taxa_aquecer, base.taxa_aquecer * 1.5f, 0.00001);
    LW_CHECK_NEAR(RestedParams(base, 0.0f).taxa_aquecer, base.taxa_aquecer, 0.00001);
    LW_CHECK_NEAR(RestedParams(base, 40.0f).taxa_aquecer, base.taxa_aquecer, 0.00001);
    // O esfriar nunca muda.
    LW_CHECK_NEAR(RestedParams(base, -10.0f).taxa_esfriar, base.taxa_esfriar, 0.00001);

    ThermalInput hot;
    hot.ambient_temp = 67.0f;
    hot.prev_body_temp = 30.0f;
    LW_CHECK_NEAR(Tick(hot, RestedParams(base, hot.prev_body_temp)).body_temp, Tick(hot, base).body_temp, 0.00001);
}

// Com descanso, a mesma exposicao acumula menos divida; o decaimento em
// conforto nao muda.
LW_TEST(Rest_DebtAccumulatesLess)
{
    const ThermalParams base;
    ThermalInput input;
    input.prev_body_temp = -80.0f;
    input.ambient_temp = -80.0f;
    input.prev_exposure_debt = 0.0f;
    input.delta_seconds = 10.0f;

    const float plain = Tick(input, base).exposure_debt;
    const float rested = Tick(input, RestedParams(base, input.prev_body_temp)).exposure_debt;
    LW_CHECK(plain > 0.0f);
    LW_CHECK(rested < plain);
    LW_CHECK_NEAR(rested, plain * 0.5f, 0.0001);

    ThermalInput comfort;
    comfort.prev_body_temp = 5.0f;
    comfort.ambient_temp = 5.0f;
    comfort.prev_exposure_debt = 5.0f;
    comfort.delta_seconds = 10.0f;
    LW_CHECK_NEAR(Tick(comfort, RestedParams(base, 5.0f)).exposure_debt, Tick(comfort, base).exposure_debt, 0.00001);
}

LW_TEST(Rest_RestedParams_DegenerateParams)
{
    ThermalParams odd;
    odd.descanso_bonus_aquecer = -1.0f;
    odd.descanso_reducao_divida = 3.0f;
    const ThermalParams rested = RestedParams(odd, -50.0f);
    LW_CHECK_NEAR(rested.taxa_aquecer, odd.taxa_aquecer, 0.00001);                 // bonus negativo conta 0
    LW_CHECK_NEAR(rested.divida_acumulo_por_grau_segundo, 0.0f, 0.00001); // reducao presa em 1
}
