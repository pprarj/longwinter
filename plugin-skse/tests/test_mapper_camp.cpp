// test_mapper_camp.cpp
// Longwinter - Fase 3a: o acampamento e o abrigo, no banco.
//
// O abrigo e um PISO (D030) com um material (D031). Os esperados saem da
// aritmetica da instrucao da fase, e TODO rotulo de estagio sai de chamar
// ClassifyStage - nenhum digitado contra um numero escrito a mao (a regra de
// forma da instrucao, depois de o mesmo erro aparecer tres vezes).
//
// A celula e a de test_mapper_cell.cpp: o pior frio vanilla, T_lugar = 10 -
// 59.74*0.99 - 43 - 20 = -112.14 (D040; -138.14 na D023), vento bruto
// -0.698*75 = -52.35; o conjunto de inverno (Hide nas quatro zonas) isola 64
// (D040; 90 na D015) e veda 0.40.
//
// Os pisos efetivos, grau + material (MapperParams.h):
//   grau       piso   Encerada (-2)   Forrada (+2)   faixa do grau
//   Basica     -80       -82             -78          Hipotermia (-90, -70]
//   Avancada   -60       -62             -58          Congelando (-70, -50]
//   Especial   -37       -39             -35          ComFrio    (-50, -25]

#include "TestFramework.h"

#include "Engine/Thermal/DifficultyTable.h"
#include "Engine/Thermal/RacialTable.h"
#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/Body.h"
#include "Mapper/Camp.h"
#include "Mapper/CellClimate.h"
#include "Mapper/Clothing.h"
#include "Mapper/Dump.h"

#include <array>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

using namespace Longwinter::Mapper;
using namespace Longwinter::Engine::Thermal;

namespace
{
    constexpr std::array kGrades{ ShelterGrade::Basica, ShelterGrade::Avancada, ShelterGrade::Especial };
    constexpr std::array kMaterials{ ShelterMaterial::Encerada, ShelterMaterial::Forrada };
    constexpr std::array kLevels{ Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista };
    constexpr std::array kRaces{ PlayableRace::None, PlayableRace::Nord, PlayableRace::Imperial,
        PlayableRace::Breton, PlayableRace::Redguard, PlayableRace::Altmer, PlayableRace::Bosmer,
        PlayableRace::Dunmer, PlayableRace::Orc, PlayableRace::Khajiit, PlayableRace::Argonian };

    // A faixa que o autor pediu para cada grau, pelado e seco (D030).
    Stage IntendedStage(ShelterGrade grade)
    {
        switch (grade) {
        case ShelterGrade::Basica: return Stage::Hipotermia;
        case ShelterGrade::Avancada: return Stage::Congelando;
        case ShelterGrade::Especial: return Stage::ComFrio;
        case ShelterGrade::None: break;
        }
        return Stage::Morte;
    }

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
    ThermalOutput Settle(const CellClimate& place, const ClothingTotals& clothing, Difficulty difficulty,
        PlayableRace race = PlayableRace::None, float wetness = 0.0f)
    {
        ThermalParams thermal;
        ThermalInput input;
        input.ambient_temp = place.ambient_temp;
        input.wind_raw = place.wind_raw;
        input.clothing_insulation = clothing.insulation;
        input.clothing_sealing = clothing.sealing;
        input.clothing_volume = clothing.volume;
        input.wetness = wetness;
        input.race = race;
        input.difficulty = difficulty;
        input.delta_seconds = 3.0f * 100000.0f;
        return Tick(input, thermal);
    }

    // O lugar abrigado, com o piso dividido pela severidade DAQUELE nivel.
    CellClimate Sheltered(Shelter shelter, Difficulty difficulty)
    {
        MapperParams params;
        return ApplyShelter(DeriveCellClimate(WorstVanillaBlizzard(), params), shelter, difficulty, params);
    }

    // Um lugar mais frio que TODO piso em TODO nivel: o piso mais baixo e
    // -82 / 0.6 = -136.7. Serve ao caso que prova a divisao pela
    // severidade, e que precisa do piso segurando nos tres niveis - o pior
    // lugar vanilla deixou de garantir isso no Basico com a D040.
    CellClimate DeepCold()
    {
        CellClimate cold;
        cold.ambient_temp = -300.0f;
        cold.wind_raw = -52.35f;
        return cold;
    }

    // O dia de sol mais frio: regiao de neve (0.99), tempo agradavel, meio
    // dia. T_lugar = 10 - 59.74*0.99 + 3 = -46.14 - frio o bastante para o
    // piso da especial segurar no Intermediario e no Realista.
    CellSnapshot ColdSunnyNoon()
    {
        CellSnapshot sunny;
        sunny.has_region_weather = true;
        sunny.region_snow_share = 0.99f;
        sunny.weather_pleasant = true;
        sunny.game_hour = 12.0f;
        return sunny;
    }
}

// As 6 variantes contra o pior frio vanilla. Pelado e seco, o vento zerado
// dentro e o ambiente no piso / severidade, o alvo e o PISO EFETIVO - a
// tabela do cabecalho. MARGEM DECLARADA: 0.01 (so arredondamento de float).
// E cada grau e melhor que o anterior, e a Forrada mais quente que a
// Encerada do mesmo grau.
LW_TEST(Mapper_Shelter_SixVariants_WorstVanillaCold)
{
    MapperParams params;
    const ClothingTotals naked{};
    float previous_grade_best = -1000.0f;
    for (const auto grade : kGrades) {
        const float encerada = Settle(Sheltered({ grade, ShelterMaterial::Encerada }, Difficulty::Intermediario),
            naked, Difficulty::Intermediario).body_temp;
        const float forrada = Settle(Sheltered({ grade, ShelterMaterial::Forrada }, Difficulty::Intermediario),
            naked, Difficulty::Intermediario).body_temp;
        const float piso = GradeValuesOf(grade, params).piso;
        LW_CHECK_NEAR(encerada, piso - 2.0f, 0.01);
        LW_CHECK_NEAR(forrada, piso + 2.0f, 0.01);
        LW_CHECK(forrada > encerada);
        LW_CHECK(encerada > previous_grade_best);
        previous_grade_best = forrada;
    }
    LW_CHECK_NEAR(ShelterFloor({ ShelterGrade::Basica, ShelterMaterial::Encerada }, params), -82.0, 1e-5);
    LW_CHECK_NEAR(ShelterFloor({ ShelterGrade::Especial, ShelterMaterial::Forrada }, params), -35.0, 1e-5);

    // Sem abrigo, a mesma celula mata o pelado - e isso que o piso segura.
    const auto bare = DeriveCellClimate(WorstVanillaBlizzard(), params);
    LW_CHECK(Settle(bare, naked, Difficulty::Intermediario).stage == Stage::Morte);
}

// Pelado e SECO, para TODAS as racas: o estagio e o da faixa do grau, e com
// folga. Foi a borda somada ao bonus racial (-2 a +3) que produziu o erro
// original - com o piso em -70 um Nord ficava em Congelando. MARGEM
// DECLARADA: 5 pontos para cada borda, conferida pela propria tabela - o
// alvo +-5 continua no mesmo estagio.
LW_TEST(Mapper_Shelter_NakedDry_AllRaces_StayInGradeBand)
{
    const ClothingTotals naked{};
    for (const auto grade : kGrades) {
        for (const auto material : kMaterials) {
            const auto place = Sheltered({ grade, material }, Difficulty::Intermediario);
            for (const auto race : kRaces) {
                const auto out = Settle(place, naked, Difficulty::Intermediario, race);
                LW_CHECK_NEAR(out.body_temp, place.ambient_temp + GetRacialThermalBonus(race), 0.01);
                LW_CHECK(out.stage == IntendedStage(grade));
                LW_CHECK(ClassifyStage(out.body_temp - 5.0f) == IntendedStage(grade));
                LW_CHECK(ClassifyStage(out.body_temp + 5.0f) == IntendedStage(grade));
            }
        }
    }
}

// A GARANTIA E A MESMA NOS TRES NIVEIS - e este caso e o que prova que o
// piso foi dividido pela severidade. No Intermediario ela vale 1.0, e
// esquecer a divisao passaria despercebido la; por isso o controle abaixo
// entrega o piso CRU (severidade 1) ao Realista e ve a garantia quebrar:
// -82 * 1.4 = -114.8, Morte.
LW_TEST(Mapper_Shelter_SameGuarantee_AllThreeLevels)
{
    const ClothingTotals naked{};
    MapperParams shelter_params;
    const auto sheltered = [&](Shelter shelter, Difficulty level) {
        return ApplyShelter(DeepCold(), shelter, level, shelter_params);
    };
    for (const auto grade : kGrades) {
        for (const auto material : kMaterials) {
            const Shelter shelter{ grade, material };
            const auto reference = Settle(sheltered(shelter, Difficulty::Intermediario), naked, Difficulty::Intermediario);
            LW_CHECK_NEAR(reference.body_temp, ShelterFloor(shelter, shelter_params), 0.01);
            for (const auto level : kLevels) {
                const auto out = Settle(sheltered(shelter, level), naked, level);
                LW_CHECK_NEAR(out.body_temp, reference.body_temp, 0.01);
                LW_CHECK(out.stage == reference.stage);
            }
        }
    }

    MapperParams params;
    const auto raw = ApplyShelter(DeriveCellClimate(WorstVanillaBlizzard(), params),
        { ShelterGrade::Basica, ShelterMaterial::Encerada }, Difficulty::Intermediario, params);
    const auto broken = Settle(raw, naked, Difficulty::Realista);
    LW_CHECK_NEAR(broken.body_temp, -100.0, 0.01); // -114.8 no alvo, preso no piso do corpo
    LW_CHECK(broken.stage == Stage::Morte);
}

// PELADO E ENCHARCADO NA BASICA. O agravo de umidade entra depois do alvo:
// se t_alvo < 0, t_alvo * (1 + 0.35 * w). O piso deixa de segurar (alvo
// <= -90) em
//   w >= (90/|piso| - 1) / 0.35
//   piso -80 (o grau):     (90/80 - 1) / 0.35 = 0.357
//   piso -82 (Encerada):   (90/82 - 1) / 0.35 = 0.279
//   piso -78 (Forrada):    (90/78 - 1) / 0.35 = 0.440
// Encharcado (1.0) o alvo e -82 * 1.35 = -110.7, Morte. Dentro do abrigo a
// neve nao entra e a umidade DECAI - pelado seca a 0.004/s pela roupa (sem
// vedacao, sem freio) mais o do abrigo -, e o estagio converge para a faixa
// do grau. E o corpo, partindo de -75, NAO chega a Morte enquanto seca: a
// secagem vence a inercia com estes parametros. Isso e aritmetica; o ritmo
// em jogo e item de TESTPLAN (T024).
LW_TEST(Mapper_Shelter_NakedSoaked_Basica_DriesAndConverges)
{
    MapperParams mapper;
    ThermalParams thermal;
    const ClothingTotals naked{};

    const auto place = Sheltered({ ShelterGrade::Basica, ShelterMaterial::Encerada }, Difficulty::Intermediario);
    LW_CHECK(Settle(place, naked, Difficulty::Intermediario, PlayableRace::None, 1.0f).stage == Stage::Morte);
    LW_CHECK(Settle(place, naked, Difficulty::Intermediario, PlayableRace::None, 0.27f).stage == Stage::Hipotermia);
    LW_CHECK(Settle(place, naked, Difficulty::Intermediario, PlayableRace::None, 0.29f).stage == Stage::Morte);

    for (const auto material : kMaterials) {
        Harvest harvest;
        harvest.cell = WorstVanillaBlizzard();
        harvest.shelters = { { { ShelterGrade::Basica, material }, 0.5f * kUnitsPerMeter } };

        ActorThermalState state;
        state.body_temp = -75.0f;
        state.wetness = 1.0f;
        CellTemperatureState cells;

        float previous_wetness = state.wetness;
        bool reached_death = false;
        for (int tick = 0; tick < 200; ++tick) {
            const auto assembled = Assemble(harvest, state, cells, 3.0f, mapper, thermal);
            const auto out = Tick(assembled.input, thermal);
            LW_CHECK(assembled.input.wetness <= previous_wetness);
            previous_wetness = assembled.input.wetness;
            reached_death = reached_death || out.stage == Stage::Morte;
            state = Advance(assembled.input, out);
        }
        LW_CHECK(!reached_death);
        LW_CHECK_NEAR(state.wetness, 0.0, 1e-6);

        const auto final_assembled = Assemble(harvest, state, cells, 3.0f, mapper, thermal);
        const auto settled = ProjectSettled(final_assembled.input, Tick(final_assembled.input, thermal), thermal);
        LW_CHECK(settled.stage == Stage::Hipotermia);
    }
}

// O material na umidade (D031): dentro, nenhum dos dois deixa a NEVE
// entrar; a Encerada segura a CHUVA e a Forrada nao; e a Encerada seca mais
// rapido. Pelado (vedacao 0): 0.004 da roupa + 0.004 (Encerada) ou 0.002
// (Forrada) por segundo.
LW_TEST(Mapper_Shelter_Material_RainAndDrying)
{
    MapperParams params;
    const Shelter encerada{ ShelterGrade::Basica, ShelterMaterial::Encerada };
    const Shelter forrada{ ShelterGrade::Basica, ShelterMaterial::Forrada };

    const auto with = [&](const Shelter& shelter, bool rain, bool snow) {
        const auto wet = ShelterWetnessOf(shelter, params);
        WetnessEnvironment env;
        env.exposed_rain = rain;
        env.exposed_snow = snow;
        env.rain_block = wet.rain_block;
        env.snow_block = wet.snow_block;
        env.shelter_dry = wet.dry;
        return env;
    };

    // Neve: nenhum dos dois ganha - os dois secam.
    LW_CHECK(StepWetness(0.5f, 0.0f, with(encerada, false, true), 10.0f, params) < 0.5f);
    LW_CHECK(StepWetness(0.5f, 0.0f, with(forrada, false, true), 10.0f, params) < 0.5f);

    // Chuva: a Encerada seca, a Forrada molha como fora.
    LW_CHECK_NEAR(StepWetness(0.5f, 0.0f, with(encerada, true, false), 10.0f, params), 0.5 - 0.008 * 10, 1e-5);
    LW_CHECK_NEAR(StepWetness(0.5f, 0.0f, with(forrada, true, false), 10.0f, params), 0.5 + 0.020 * 10, 1e-5);

    // A Encerada seca mais rapido que a Forrada, e as duas mais que nada.
    const float e = StepWetness(0.5f, 0.0f, with(encerada, false, false), 10.0f, params);
    const float f = StepWetness(0.5f, 0.0f, with(forrada, false, false), 10.0f, params);
    const float bare = StepWetness(0.5f, 0.0f, WetnessEnvironment{}, 10.0f, params);
    LW_CHECK_NEAR(e, 0.5 - 0.008 * 10, 1e-5);
    LW_CHECK_NEAR(f, 0.5 - 0.006 * 10, 1e-5);
    LW_CHECK_NEAR(bare, 0.5 - 0.004 * 10, 1e-5);
    LW_CHECK(e < f && f < bare);

    // A secagem do abrigo nao sofre o freio da vedacao: vestido (0.40) seca
    // 0.004 * (1 - 0.6*0.4) = 0.00304 pela roupa, mais os 0.004 inteiros.
    LW_CHECK_NEAR(StepWetness(0.5f, 0.4f, with(encerada, false, false), 10.0f, params), 0.5 - 0.00704 * 10, 1e-5);
}

// O PISO E GARANTIA, NAO TETO - e a D040 fez isso aparecer no Basico. No
// pior lugar vanilla o lugar abrigado (sem vento) e -112.14; o piso da
// basica no Basico e -82 / 0.6 = -136.7, MAIS FRIO. Entao o `max` entrega
// o lugar: -112.14 * 0.6 = -67.3, Congelando - melhor que a Hipotermia que
// o grau garante. Antes da D040 o lugar era -138.14 e o piso segurava por
// 1.4 pontos: a garantia "igual nos tres niveis" no pior lugar era
// coincidencia de calibracao, e nao forma. Ninguem fica abaixo do piso.
LW_TEST(Mapper_Shelter_Basico_WorstPlaceAboveBasicaFloor_D040)
{
    MapperParams params;
    const ClothingTotals naked{};
    for (const auto material : kMaterials) {
        const Shelter shelter{ ShelterGrade::Basica, material };
        const auto place = Sheltered(shelter, Difficulty::Basico);
        LW_CHECK_NEAR(place.ambient_temp, -112.14, 0.01);
        const auto out = Settle(place, naked, Difficulty::Basico);
        LW_CHECK_NEAR(out.body_temp, -112.14 * 0.6, 0.01);
        LW_CHECK(out.body_temp > ShelterFloor(shelter, params));
        LW_CHECK(out.stage == ClassifyStage(-112.14f * 0.6f));
        LW_CHECK(static_cast<int>(out.stage) > static_cast<int>(IntendedStage(ShelterGrade::Basica)));
    }
}

// O T022 RESOLVIDO (D040): vestido com o conjunto de inverno, SEM sol, nenhum
// abrigo leva ao Superaquecido - em nenhum grau, material, nivel ou raca. Na
// especial o alvo e piso + 64 + raca: Forrada -35 + 64 = +29, Encerada
// -39 + 64 = +25, e o pior caso (Forrada, Nord) da 32. Antes da D040 eram
// +55 e +51, Superaquecido nos tres niveis.
LW_TEST(Mapper_Shelter_DressedNoSun_NeverOverheats_D040)
{
    MapperParams params;
    const auto winter = MapClothing(WinterSet(), params);
    LW_CHECK_NEAR(winter.insulation, 64.0, 0.5);
    for (const auto grade : kGrades) {
        for (const auto material : kMaterials) {
            const Shelter shelter{ grade, material };
            for (const auto level : kLevels) {
                for (const auto race : kRaces) {
                    const auto out = Settle(Sheltered(shelter, level), winter, level, race);
                    LW_CHECK(static_cast<int>(out.stage) < static_cast<int>(Stage::Superaquecido));
                }
            }
        }
    }
    const Shelter especial_forrada{ ShelterGrade::Especial, ShelterMaterial::Forrada };
    const auto out = Settle(Sheltered(especial_forrada, Difficulty::Intermediario), winter, Difficulty::Intermediario);
    LW_CHECK_NEAR(out.body_temp, ShelterFloor(especial_forrada, params) + 64.0f, 0.01);
    LW_CHECK(out.stage == ClassifyStage(-35.0f + 64.0f));
}

// A REGRA DO AUTOR (D041): dentro do abrigo so ha superaquecimento em dia de
// sol, no Realista, e na Forrada. D046: o sol e POR NIVEL - 0, 0, 20 na
// escala do lugar -, e chega ao alvo como sol * severidade. Na especial
// Forrada, com a pele de referencia: Realista -35 + 28 + 64 = 57, racas 55 a
// 60; Intermediario 29, racas 27 a 32; Basico 36.3 (o lugar vence o piso),
// racas 34.3 a 39.3. MARGEM DECLARADA DOS DOIS LADOS: o Realista fica 5
// acima da borda de `Superaquecido` (50) e 10 abaixo da `Exaustao` (70); o
// Intermediario 18 e o Basico 10.7 abaixo de 50. O caso varre as racas e
// confere as DUAS bordas.
LW_TEST(Mapper_Shelter_Sun_OnlyRealistaForradaOverheats_D041)
{
    MapperParams params;
    const auto winter = MapClothing(WinterSet(), params);
    const auto sunny = DeriveCellClimate(ColdSunnyNoon(), params);
    LW_CHECK(sunny.sunny_day);
    LW_CHECK_NEAR(sunny.ambient_temp, -46.14, 0.01);
    for (const auto grade : kGrades) {
        for (const auto material : kMaterials) {
            const Shelter shelter{ grade, material };
            for (const auto level : kLevels) {
                const auto place = ApplyShelter(sunny, shelter, level, params);
                const bool should = grade == ShelterGrade::Especial && material == ShelterMaterial::Forrada
                    && level == Difficulty::Realista;
                for (const auto race : kRaces) {
                    const auto out = Settle(place, winter, level, race);
                    const bool overheats = static_cast<int>(out.stage) >= static_cast<int>(Stage::Superaquecido);
                    LW_CHECK(overheats == should);
                    // A outra borda: o sol nunca leva a tenda a `Exaustao`.
                    LW_CHECK(out.stage != Stage::Exaustao);
                }
            }
        }
    }

    const Shelter especial_forrada{ ShelterGrade::Especial, ShelterMaterial::Forrada };
    const auto realista = ApplyShelter(sunny, especial_forrada, Difficulty::Realista, params);
    LW_CHECK_NEAR(realista.shelter_sun, 20.0, 1e-5);
    LW_CHECK_NEAR(Settle(realista, winter, Difficulty::Realista).body_temp, -35.0 + 20.0 * 1.4 + 64.0, 0.01);
    // As duas bordas com numero, nas racas dos extremos (-2 e +3).
    LW_CHECK_NEAR(Settle(realista, winter, Difficulty::Realista, PlayableRace::Redguard).body_temp, 55.0, 0.01);
    LW_CHECK_NEAR(Settle(realista, winter, Difficulty::Realista, PlayableRace::Nord).body_temp, 60.0, 0.01);

    // Basico e Intermediario nao tem sol nenhum (D046).
    LW_CHECK_EQ(ApplyShelter(sunny, especial_forrada, Difficulty::Intermediario, params).shelter_sun, 0.0f);
    LW_CHECK_EQ(ApplyShelter(sunny, especial_forrada, Difficulty::Basico, params).shelter_sun, 0.0f);
    LW_CHECK_NEAR(Settle(ApplyShelter(sunny, especial_forrada, Difficulty::Intermediario, params), winter,
                      Difficulty::Intermediario, PlayableRace::Nord).body_temp,
        32.0, 0.01);

    // A Encerada nao retem: o mesmo dia de sol nao lhe soma nada.
    const auto encerada = ApplyShelter(sunny, { ShelterGrade::Especial, ShelterMaterial::Encerada }, Difficulty::Realista, params);
    LW_CHECK_EQ(encerada.shelter_sun, 0.0f);

    // Controle negativo: a mesma celula de noite nao e dia de sol.
    auto night = ColdSunnyNoon();
    night.game_hour = 23.0f;
    const auto dark = DeriveCellClimate(night, params);
    LW_CHECK(!dark.sunny_day);
    LW_CHECK_EQ(ApplyShelter(dark, especial_forrada, Difficulty::Realista, params).shelter_sun, 0.0f);
    // E chuva vence o flag de agradavel, como na derivacao do lugar.
    auto rain = ColdSunnyNoon();
    rain.weather_rain = true;
    LW_CHECK(!DeriveCellClimate(rain, params).sunny_day);
}

// O sol sobe o PISO, e nao o lugar: onde o lugar ja e mais quente que o
// piso ensolarado, a tenda nao esquenta nada alem de tirar o vento. No
// Realista o piso ensolarado da Forrada especial e -35 / 1.4 + 20 = -5; numa
// regiao pouco nevada (0.25) ao meio dia o lugar fica acima disso, e passa
// inteiro. Somar o sol ao LUGAR daria o lugar + 20, e com a pele de
// referencia isso passa de 70 - a tenda criando `Exaustao` onde o lugar la
// fora nem superaquece. E a alternativa descartada da D041.
LW_TEST(Mapper_Shelter_Sun_RaisesFloorNotPlace_D041)
{
    MapperParams params;
    auto mild = ColdSunnyNoon();
    mild.region_snow_share = 0.25f;
    const auto place = DeriveCellClimate(mild, params);
    LW_CHECK(place.sunny_day);
    LW_CHECK(place.ambient_temp > -35.0f / 1.4f + 20.0f);
    const auto inside = ApplyShelter(place, { ShelterGrade::Especial, ShelterMaterial::Forrada }, Difficulty::Realista, params);
    LW_CHECK_NEAR(inside.ambient_temp, place.ambient_temp, 1e-5);
    const auto winter = MapClothing(WinterSet(), params);
    LW_CHECK(Settle(inside, winter, Difficulty::Realista).stage != Stage::Exaustao);
    auto summed = inside;
    summed.ambient_temp += 20.0f;
    LW_CHECK(Settle(summed, winter, Difficulty::Realista).stage == Stage::Exaustao);
}

// O abrigo e um dispositivo de FRIO: sobre um lugar quente o `max` deixa o
// ambiente passar inteiro - a tenda nao refresca, e isso e consequencia da
// forma, declarada na instrucao. O vento continua zerado dentro, entao no
// calor a tenda nem sequer e neutra: ela tira o vento que refrescava.
LW_TEST(Mapper_Shelter_WarmPlace_AmbientPassesWhole)
{
    MapperParams params;
    CellClimate warm;
    warm.ambient_temp = 20.0f;
    warm.wind_raw = -10.0f;
    for (const auto grade : kGrades) {
        for (const auto level : kLevels) {
            const auto out = ApplyShelter(warm, { grade, ShelterMaterial::Forrada }, level, params);
            LW_CHECK_EQ(out.ambient_temp, warm.ambient_temp);
            LW_CHECK_EQ(out.wind_raw, 0.0f);
        }
    }
}

// Nenhum abrigo e identidade - no lugar e na umidade.
LW_TEST(Mapper_Shelter_NoneIsIdentity)
{
    MapperParams params;
    const auto place = DeriveCellClimate(WorstVanillaBlizzard(), params);
    const auto out = ApplyShelter(place, Shelter{}, Difficulty::Realista, params);
    LW_CHECK_EQ(out.ambient_temp, place.ambient_temp);
    LW_CHECK_EQ(out.wind_raw, place.wind_raw);
    LW_CHECK(out.source == place.source);
    LW_CHECK_EQ(out.shelter_floor, 0.0f);

    const auto wet = ShelterWetnessOf(Shelter{}, params);
    LW_CHECK_EQ(wet.rain_block, 0.0f);
    LW_CHECK_EQ(wet.snow_block, 0.0f);
    LW_CHECK_EQ(wet.dry, 0.0f);
}

// Lixo nao produz NaN: sol nao finito ou negativo conta como zero, retem_sol
// fora de [0,1] e cortado; piso nao finito vira "sem piso" (o vento continua
// zerado - o ator esta dentro).
LW_TEST(Mapper_Shelter_Degenerate)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    MapperParams params;
    CellClimate place;
    place.ambient_temp = -100.0f;
    place.wind_raw = -50.0f;
    const Shelter basica{ ShelterGrade::Basica, ShelterMaterial::Encerada };

    LW_CHECK_NEAR(ApplyShelter(place, basica, Difficulty::Intermediario, params).ambient_temp, -82.0, 1e-4);

    CellClimate sunny = place;
    sunny.sunny_day = true;
    const Shelter especial{ ShelterGrade::Especial, ShelterMaterial::Forrada };
    MapperParams bad_sun;
    bad_sun.sol_realista = nan;
    LW_CHECK_EQ(ApplyShelter(sunny, especial, Difficulty::Realista, bad_sun).shelter_sun, 0.0f);
    bad_sun.sol_realista = -3.0f;
    LW_CHECK_EQ(ApplyShelter(sunny, especial, Difficulty::Realista, bad_sun).shelter_sun, 0.0f);
    bad_sun = MapperParams{};
    bad_sun.material_forrada.retem_sol = 7.0f;
    LW_CHECK_NEAR(ApplyShelter(sunny, especial, Difficulty::Realista, bad_sun).shelter_sun, 20.0, 1e-5);
    bad_sun.material_forrada.retem_sol = nan;
    LW_CHECK_EQ(ApplyShelter(sunny, especial, Difficulty::Realista, bad_sun).shelter_sun, 0.0f);

    params.abrigo_basica.piso = nan;
    const auto no_floor = ApplyShelter(place, basica, Difficulty::Intermediario, params);
    LW_CHECK_EQ(no_floor.ambient_temp, place.ambient_temp);
    LW_CHECK_EQ(no_floor.wind_raw, 0.0f);

    params.material_encerada.secar = nan;
    params.material_encerada.barra_chuva = 7.0f;
    const auto wet = ShelterWetnessOf(basica, params);
    LW_CHECK_EQ(wet.dry, 0.0f);
    LW_CHECK_EQ(wet.rain_block, 1.0f);
}

// Em qual abrigo o ator esta: o melhor grau DENTRO DO PROPRIO RAIO, nunca a
// soma; no empate de grau, o mais perto. A especial a 3 m (raio 3.5) conta;
// a avancada a 3 m (raio 2.0) nao.
LW_TEST(Mapper_Shelter_Resolve_BestWithinOwnRadius)
{
    MapperParams params;
    constexpr float m = kUnitsPerMeter;
    using G = ShelterGrade;
    using M = ShelterMaterial;

    LW_CHECK(ResolveShelter({}, params).grade == G::None);
    LW_CHECK(ResolveShelter({ { { G::Basica, M::Encerada }, 1.0f * m }, { { G::Avancada, M::Forrada }, 1.5f * m } }, params).grade
             == G::Avancada);
    LW_CHECK(ResolveShelter({ { { G::Avancada, M::Encerada }, 3.0f * m } }, params).grade == G::None);
    LW_CHECK(ResolveShelter({ { { G::Especial, M::Encerada }, 3.0f * m } }, params).grade == G::Especial);
    LW_CHECK(ResolveShelter({ { { G::Especial, M::Encerada }, 3.6f * m }, { { G::Basica, M::Encerada }, 0.5f * m } }, params).grade
             == G::Basica);

    const auto tie = ResolveShelter({ { { G::Basica, M::Encerada }, 1.5f * m }, { { G::Basica, M::Forrada }, 0.5f * m } }, params);
    LW_CHECK(tie.grade == G::Basica);
    LW_CHECK(tie.material == M::Forrada);

    const float nan = std::numeric_limits<float>::quiet_NaN();
    LW_CHECK(ResolveShelter({ { { G::Especial, M::Encerada }, nan } }, params).grade == G::None);
}

// O fardo, o melhor abrigo, e o que sobra no chao (Q15).
LW_TEST(Mapper_Camp_Bundle_BestShelter_Strike)
{
    using G = ShelterGrade;
    using M = ShelterMaterial;
    const CampPiece basica{ "LW_TendaBasicaEncerada", CampPieceKind::Tent, { G::Basica, M::Encerada }, false, 4.0f };
    const CampPiece avancada{ "LW_TendaAvancadaForrada", CampPieceKind::Tent, { G::Avancada, M::Forrada }, false, 10.0f };
    const CampPiece fogueira{ "LW_Fogueira", CampPieceKind::Campfire, { G::Especial, M::Forrada }, true, 0.0f };
    const CampPiece alquimia_perm{ "LW_AlquimiaPermanente", CampPieceKind::Station, {}, true, 8.0f };
    const CampPiece alquimia_desc{ "LW_AlquimiaDescartavel", CampPieceKind::Station, {}, false, 2.0f };
    const CampPiece lixo{ "LW_Lixo", CampPieceKind::Station, {}, true, -5.0f };

    // O fardo pesa a soma; peso negativo nao desconta.
    LW_CHECK_NEAR(BundleWeight({ basica, avancada, alquimia_perm, alquimia_desc }), 24.0, 1e-5);
    LW_CHECK_NEAR(BundleWeight({ basica, lixo }), 4.0, 1e-5);
    LW_CHECK_NEAR(BundleWeight({}), 0.0, 1e-6);

    // O melhor abrigo, nao a soma; e so tenda da abrigo - a fogueira
    // marcada com grau nao abriga ninguem.
    const std::vector<CampPiece> mounted{ basica, avancada, fogueira, alquimia_perm, alquimia_desc };
    const auto best = BestShelter(mounted);
    LW_CHECK(best.grade == G::Avancada);
    LW_CHECK(best.material == M::Forrada);
    LW_CHECK(BestShelter({ fogueira, alquimia_perm }).grade == G::None);

    // A regra e do tipo: tenda sempre volta, fogueira nunca - mesmo marcada
    // permanente -, estacao conforme a versao.
    LW_CHECK(IsReusable(basica));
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
// com o piso dividido pela severidade do nivel corrente, e chega ao
// ThermalInput so como ambiente e vento - o nucleo nao aprende o que e
// tenda (G4). A derivada do log continua a de antes do abrigo. No Realista
// (1.4) o ambiente entregue e -82 / 1.4 = -58.57.
LW_TEST(Mapper_Assemble_AppliesShelter_AfterCellState)
{
    MapperParams mapper;
    mapper.nivel = 2;
    ThermalParams thermal;
    constexpr float m = kUnitsPerMeter;

    Harvest harvest;
    harvest.cell = WorstVanillaBlizzard();
    harvest.shelters = { { { ShelterGrade::Basica, ShelterMaterial::Encerada }, 1.0f * m } };

    CellTemperatureState cells;
    const auto inside = Assemble(harvest, {}, cells, 3.0f, mapper, thermal);
    LW_CHECK(inside.shelter.grade == ShelterGrade::Basica);
    LW_CHECK(inside.shelter.material == ShelterMaterial::Encerada);
    LW_CHECK_NEAR(inside.cell.ambient_temp, -112.14, 0.01); // derivada, sem abrigo
    LW_CHECK_NEAR(inside.input.ambient_temp, -82.0 / 1.4, 0.01);
    LW_CHECK_EQ(inside.input.wind_raw, 0.0f);
    LW_CHECK_NEAR(inside.sheltered.shelter_floor, -82.0, 1e-5);
    LW_CHECK_NEAR(Tick(inside.input, thermal).body_temp, 0.0, 100.0); // nao e NaN

    harvest.shelters = { { { ShelterGrade::Basica, ShelterMaterial::Encerada }, 10.0f * m } };
    CellTemperatureState cells_out;
    const auto outside = Assemble(harvest, {}, cells_out, 3.0f, mapper, thermal);
    LW_CHECK(outside.shelter.grade == ShelterGrade::None);
    LW_CHECK_NEAR(outside.input.ambient_temp, -112.14, 0.01);
    LW_CHECK_NEAR(outside.input.wind_raw, -52.35, 0.01);

    const std::string line = FormatTickDump(harvest, inside, Tick(inside.input, thermal));
    LW_CHECK(line.find(" shelter=Basica ") != std::string::npos);
    LW_CHECK(line.find(" shelter_material=Encerada ") != std::string::npos);
    LW_CHECK(line.find(" shelter_floor=-82.00 ") != std::string::npos);

    const std::string line_out = FormatTickDump(harvest, outside, Tick(outside.input, thermal));
    LW_CHECK(line_out.find(" shelter=None shelter_material=None shelter_floor=0.00 ") != std::string::npos);
}
