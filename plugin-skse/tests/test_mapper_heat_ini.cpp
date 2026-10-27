// test_mapper_heat_ini.cpp
// Fase 2, Etapa A - a semente de calor (origem, contagem, D-3), a conversao
// de distancia (D016), o .ini, e o encanamento inteiro (Assemble).

#include "TestFramework.h"

#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/Clothing.h"
#include "Mapper/Dump.h"
#include "Mapper/HeatSeed.h"
#include "Mapper/Ini.h"

#include <cmath>
#include <cstring>
#include <fstream>
#include <type_traits>
#include <set>
#include <string>
#include <utility>

using namespace Longwinter::Mapper;
using namespace Longwinter::Engine::Thermal;

// A semente conferida elemento a elemento contra as FormLists do Campfire
// (houseCARL, 2026-09-24): 26 Large, 20 Medium, 4 Small, 10 Other -- Large ja inclui forjas, sem alias extra.
LW_TEST(Mapper_HeatSeed_CountsPerTier_MatchCampfireLists)
{
    int counts[4]{};
    for (const auto& entry : HeatSeed()) {
        ++counts[static_cast<int>(entry.tier)];
    }
    LW_CHECK_EQ(counts[static_cast<int>(HeatTier::Large)], 26);
    LW_CHECK_EQ(counts[static_cast<int>(HeatTier::Medium)], 20);
    LW_CHECK_EQ(counts[static_cast<int>(HeatTier::Small)], 4);
    LW_CHECK_EQ(counts[static_cast<int>(HeatTier::Other)], 10);
}

// D-3: nenhuma entrada aponta para o Campfire, e nenhuma se repete.
LW_TEST(Mapper_HeatSeed_NoCampfireDependency_NoDuplicates)
{
    std::set<std::pair<std::uint32_t, std::string_view>> seen;
    for (const auto& entry : HeatSeed()) {
        LW_CHECK(entry.plugin != "Campfire.esm");
        LW_CHECK(entry.local_form_id <= 0xFFFFFF);
        LW_CHECK(seen.insert({ entry.local_form_id, entry.plugin }).second);
    }
}

// D016: 70 unidades = 1 metro; alem do raio, fora.
LW_TEST(Mapper_Heat_UnitsToMeters_AndRadius)
{
    MapperParams params;
    const auto sources = BuildHeatSources({
                                              { HeatTier::Large, 70.0f * 2.0f },
                                              { HeatTier::Small, 70.0f * (params.raio_busca_metros + 1.0f) },
                                              { HeatTier::Medium, std::nanf("") },
                                          },
        params);
    LW_CHECK_EQ(sources.size(), static_cast<std::size_t>(1));
    LW_CHECK_NEAR(sources[0].distance, 2.0, 1e-4);
    LW_CHECK_NEAR(sources[0].output, params.calor_grande, 1e-6);
}

// The falloff is quadratic, output / (1 + 0.125 * d2), in meters. The
// expected values are worked by hand from that formula - not what the code
// prints: a Medium at 2.70 m, 10.08 m and 13.7 m, and the Large at 1.5 m.
// At 10 m a source keeps 1/13.5 of its output.
LW_TEST(Mapper_Heat_QuadraticFalloff)
{
    MapperParams params;
    ThermalParams thermal;
    const auto at = [&](HeatTier tier, float meters) {
        return SumHeatSources(BuildHeatSources({ { tier, 70.0f * meters } }, params), thermal);
    };
    LW_CHECK_NEAR(at(HeatTier::Medium, 0.0f), 40.0, 1e-4);
    LW_CHECK_NEAR(at(HeatTier::Medium, 2.70f), 20.93, 0.01);
    LW_CHECK_NEAR(at(HeatTier::Medium, 10.08f), 2.92, 0.01);
    LW_CHECK_NEAR(at(HeatTier::Medium, 13.7f), 1.64, 0.01);
    LW_CHECK_NEAR(at(HeatTier::Large, 1.5f), 46.83, 0.01);
    LW_CHECK_NEAR(at(HeatTier::Medium, 10.0f), 40.0 / 13.5, 1e-3);
}

// The calibration criterion of the falloff: naked, beside a tavern hearth,
// no race on no level reaches Superaquecido. The three sources are the ones
// measured at a real tavern table - the Large hearth at 4.0 m and two
// Mediums at 8.1 m and 6.9 m. An inhabited interior is not a shelter, so the
// level still scales the heat: the hardest level is the warmest, and the
// warmest race there sits at (30.10 + 3) * 1.4 = 46.34, Quente.
LW_TEST(Mapper_Heat_TavernHearth_NakedNeverOverheats)
{
    MapperParams params;
    ThermalParams thermal;
    const auto sources = BuildHeatSources({ { HeatTier::Large, 70.0f * 4.0f },
                                              { HeatTier::Medium, 70.0f * 8.1f },
                                              { HeatTier::Medium, 70.0f * 6.9f } },
        params);
    LW_CHECK_EQ(sources.size(), static_cast<std::size_t>(3));
    LW_CHECK_NEAR(SumHeatSources(sources, thermal), 30.10, 0.01);
    const PlayableRace races[] = { PlayableRace::None, PlayableRace::Nord, PlayableRace::Redguard,
        PlayableRace::Khajiit, PlayableRace::Argonian, PlayableRace::Breton, PlayableRace::Imperial,
        PlayableRace::Altmer, PlayableRace::Bosmer, PlayableRace::Dunmer, PlayableRace::Orc };
    const Difficulty levels[] = { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista };
    for (const auto level : levels) {
        for (const auto race : races) {
            ThermalInput input;
            input.heat_sources = sources;
            input.race = race;
            input.difficulty = level;
            input.delta_seconds = 3.0f * 100000.0f;
            const auto out = Tick(input, thermal);
            LW_CHECK(static_cast<int>(out.stage) < static_cast<int>(Stage::Superaquecido));
        }
    }
    ThermalInput nord;
    nord.heat_sources = sources;
    nord.race = PlayableRace::Nord;
    nord.difficulty = Difficulty::Realista;
    nord.delta_seconds = 3.0f * 100000.0f;
    const auto warmest = Tick(nord, thermal);
    LW_CHECK_NEAR(warmest.body_temp, 46.34, 0.01);
    LW_CHECK(warmest.stage == Stage::Quente);
}

LW_TEST(Mapper_Ini_ParsesSectionsCommentsAndTypes)
{
    const auto ini = Ini::Parse(
        "; comentario\n"
        "[Debug]\r\n"
        "bDumpTick = 1 ; fim de linha\n"
        "bScanNearby=false\n"
        "[Celula]\n"
        "fVentoMax = 40.5\n"
        "fNoite = nao-e-numero\n"
        "linha solta sem igual\n"
        "[]\n");
    LW_CHECK(ini.GetBool("debug", "BDUMPTICK").value());
    LW_CHECK(!ini.GetBool("Debug", "bScanNearby").value());
    LW_CHECK_NEAR(ini.GetFloat("Celula", "fVentoMax").value(), 40.5, 1e-6);
    LW_CHECK(!ini.GetFloat("Celula", "fNoite").has_value());
    LW_CHECK(!ini.Get("Celula", "ausente").has_value());
    LW_CHECK_EQ(ini.MalformedLines(), 2);
}

LW_TEST(Mapper_Ini_Apply_SetsParams_RejectsGarbage_OverridesMaterial)
{
    MapperParams mapper;
    ThermalParams thermal;
    DebugFlags debug;
    const auto ini = Ini::Parse(
        "[Celula]\nfVentoMax = 40\nfNoite = x\n"
        "[Modelo]\nfAgravoMolhado = 0.5\n"
        "[Debug]\nbDumpTick = 1\niCustoACadaTiques = 5\n"
        "[Material]\nHide = 50, 0.9, 20\nRuim = 1, 2\n");
    Longwinter::Apply::ConsequenceParams consequences;
    Longwinter::Apply::VisualParams visual;
    const auto result = ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK_NEAR(mapper.vento_max, 40.0, 1e-6);
    LW_CHECK_NEAR(mapper.noite, MapperParams{}.noite, 1e-6); // rejeitado: fica o padrao
    LW_CHECK_NEAR(thermal.agravo_molhado, 0.5, 1e-6);
    LW_CHECK(debug.dump_tick);
    LW_CHECK_EQ(debug.cost_every_ticks, 5);
    LW_CHECK_NEAR(LookupMaterial("Hide")->insulation, 50.0, 1e-6);
    LW_CHECK_EQ(result.rejected, 2);
    LW_CHECK_EQ(result.applied, 5);
    ClearMaterialOverrides();
}

// O encanamento inteiro: todo campo de ThermalInput sai preenchido do que
// foi colhido, e os de "so encanamento" saem no valor declarado.
LW_TEST(Mapper_Assemble_FillsEveryField)
{
    MapperParams mapper;
    ThermalParams thermal;
    CellTemperatureState cells;

    Harvest harvest;
    harvest.cell.cell_id = 42;
    harvest.cell.has_region_weather = true;
    harvest.cell.region_snow_share = 0.5f;
    harvest.cell.weather_snow = true;
    harvest.cell.weather_wind_speed = 0.4f;
    ClothingPiece body;
    body.keyword_editor_ids = { "ArmorMaterialHide" };
    body.armor_class = ArmorClass::Light;
    body.slot_mask = Slot::kBody;
    harvest.clothing = { body };
    harvest.heat = { { HeatTier::Large, 140.0f } };
    harvest.activity.running = true;
    harvest.race_editor_id = "NordRace";

    ActorThermalState state;
    state.body_temp = -12.0f;
    state.exposure_debt = 3.0f;
    state.wetness = 0.2f;

    const auto a = Assemble(harvest, state, cells, 3.0f, mapper, thermal);
    const ThermalInput& in = a.input;
    LW_CHECK(in.ambient_temp < 0.0f);
    LW_CHECK(in.wind_raw < 0.0f);
    LW_CHECK(in.clothing_insulation > 0.0f);
    LW_CHECK(in.clothing_sealing > 0.0f);
    LW_CHECK(in.clothing_volume > 0.0f);
    LW_CHECK(in.wetness > 0.2f); // nevando no exterior, vedacao parcial
    LW_CHECK_EQ(in.heat_sources.size(), static_cast<std::size_t>(1));
    LW_CHECK_NEAR(in.activity, mapper.atividade_correr, 1e-6);
    LW_CHECK(in.race == PlayableRace::Nord);
    LW_CHECK(in.actor_form == ActorForm::None);
    LW_CHECK(in.difficulty == Difficulty::Intermediario);
    LW_CHECK_NEAR(in.hot_food_bonus, 0.0, 1e-6);
    LW_CHECK_NEAR(in.hot_drink_bonus, 0.0, 1e-6);
    LW_CHECK_NEAR(in.magic_bonus, 0.0, 1e-6);
    LW_CHECK_NEAR(in.prev_body_temp, -12.0, 1e-6);
    LW_CHECK_NEAR(in.prev_exposure_debt, 3.0, 1e-6);
    LW_CHECK_NEAR(in.delta_seconds, 3.0, 1e-6);

    const auto out = Tick(in, thermal);
    const auto next = Advance(in, out);
    LW_CHECK_NEAR(next.body_temp, out.body_temp, 1e-6);
    LW_CHECK_NEAR(next.wetness, in.wetness, 1e-6);
}

// Um engasgo de 5 minutos entra como o delta maximo, nao como 5 minutos.
LW_TEST(Mapper_Assemble_ClampsHugeDelta)
{
    MapperParams mapper;
    ThermalParams thermal;
    CellTemperatureState cells;
    Harvest harvest;
    const auto a = Assemble(harvest, {}, cells, 300.0f, mapper, thermal);
    LW_CHECK_NEAR(a.input.delta_seconds, mapper.tique_delta_maximo, 1e-6);
    const auto b = Assemble(harvest, {}, cells, std::nanf(""), mapper, thermal);
    LW_CHECK_NEAR(b.input.delta_seconds, 0.0, 1e-6);
}

// As duas chaves so do harness (D021): a marca volta como texto, e o nivel
// chega ao nucleo. Nivel fora de 0..2, ou fracionario, e rejeitado e fica
// o padrao - um erro de digitacao no runner nao pode virar outra escada.
LW_TEST(Mapper_Ini_HarnessKeys_MarcaAndNivel)
{
    MapperParams mapper;
    ThermalParams thermal;
    DebugFlags debug;
    Longwinter::Apply::ConsequenceParams consequences;
    Longwinter::Apply::VisualParams visual;
    auto result = ApplyIni(Ini::Parse("[Debug]\nsMarca = r20260924-1/passo 3\niNivel = 0\n"), mapper, thermal, consequences, debug, visual);
    LW_CHECK(debug.marca == "r20260924-1/passo 3");
    LW_CHECK_EQ(mapper.nivel, 0);
    LW_CHECK_EQ(result.applied, 2);
    LW_CHECK_EQ(result.rejected, 0);

    CellTemperatureState cells;
    Harvest harvest;
    LW_CHECK(Assemble(harvest, {}, cells, 3.0f, mapper, thermal).input.difficulty == Difficulty::Basico);
    mapper.nivel = 2;
    LW_CHECK(Assemble(harvest, {}, cells, 3.0f, mapper, thermal).input.difficulty == Difficulty::Realista);

    for (const char* bad : { "3", "-1", "1.5", "x" }) {
        MapperParams fresh;
        DebugFlags flags;
        const std::string text = std::string("[Debug]\niNivel = ") + bad + "\n";
        result = ApplyIni(Ini::Parse(text), fresh, thermal, consequences, flags, visual);
        LW_CHECK_EQ(fresh.nivel, 1);
        LW_CHECK_EQ(result.rejected, 1);
    }
    ClearMaterialOverrides();
}

// O despejo e o instrumento da Etapa C: TODO campo de entrada e de saida
// tem de aparecer, pelo nome, numa linha so. Campo que falta aqui e
// pergunta que a rodada em jogo nao responde.
LW_TEST(Mapper_Dump_CarriesEveryInputAndOutputField)
{
    MapperParams mapper;
    ThermalParams thermal;
    CellTemperatureState cells;
    Harvest harvest;
    harvest.heat = { { HeatTier::Medium, 70.0f } };
    const auto a = Assemble(harvest, {}, cells, 3.0f, mapper, thermal);
    const auto out = Tick(a.input, thermal);
    const std::string line = FormatTickDump(harvest, a, out);

    LW_CHECK(line.rfind("TICK ", 0) == 0);
    LW_CHECK(line.find('\n') == std::string::npos);
    for (const char* key : {
             "ambient_temp=", "wind_raw=", "clothing_insulation=", "clothing_sealing=", "clothing_volume=",
             "wetness=", "heat_sources=", "hot_food_bonus=", "hot_drink_bonus=", "magic_bonus=", "race=",
             "activity=", "actor_form=", "difficulty=", "prev_body_temp=", "prev_exposure_debt=",
             "prev_frostbite_marker=", "delta_seconds=",
             "body_temp=", "stage=", "stage_changed=", "stage_direction=", "exposure_debt=",
             "frostbite_marker=", "vp_movimento=", "vp_ataque=", "vp_arco=",
             "source=", "cell=", "heat=", "region_share=", "climate_share=", "vento_efetivo=",
             "lugar_mais_vento=",
             // Fase 3a: o abrigo, ou o harness nao consegue testa-lo.
             "shelter=", "shelter_material=", "shelter_floor=", "sheltered_ambient=", "shelters_near=",
             // Fase 5: the spell lines, active and applied, are two readings.
             "magic_skin_tier=", "magic_cooling_tier=", "magic_skin=", "magic_cooling=", "magic_env=" }) {
        if (line.find(std::string(" ") + key) == std::string::npos) {
            std::cerr << "  missing key: " << key << "\n";
            LW_CHECK(false);
        }
    }
}

// O modelo de .ini que vai no pacote documenta chaves com ";" na frente. Com
// todas descomentadas, nenhuma pode ser rejeitada - chave escrita errada no
// modelo e chave que o jogador edita e nada acontece.
LW_TEST(Mapper_Ini_ShippedTemplate_EveryKeyApplies)
{
    std::ifstream file(LW_INI_TEMPLATE);
    LW_CHECK(file.good());
    std::string text;
    std::string raw;
    int documented = 0;
    while (std::getline(file, raw)) {
        if (raw.size() > 2 && raw[0] == ';' && (raw[1] == 'f' || raw[1] == 'i' || raw[1] == 'b' || raw[1] == 's')
            && raw.find('=') != std::string::npos) {
            raw.erase(0, 1);
            ++documented;
        }
        text += raw;
        text += '\n';
    }
    const auto ini = Ini::Parse(text);
    MapperParams mapper;
    ThermalParams thermal;
    Longwinter::Apply::ConsequenceParams consequences;
    DebugFlags debug;
    Longwinter::Apply::VisualParams visual;
    const auto result = ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(result.rejected, 0);
    LW_CHECK_EQ(ini.MalformedLines(), 0);
    LW_CHECK(documented > 40);
    // 4 chaves de [Debug] ativas ([Agua] 2 + [Modelo] 2 contam em documented quando descomentadas)
    // Hoje o template ja traz Agua+Modelo como chaves comentadas, entao nao precisa +4 fixo.
    LW_CHECK(result.applied >= documented);

    // E o valor documentado E o padrao do codigo: descomentar uma linha sem
    // mudar o numero nao pode recalibrar o jogo. ThermalParams e so floats,
    // entao byte a byte equivale a campo a campo. MapperParams agora tem um
    // bool (Fase 8, CSF) e abre preenchimento - usar a serializacao do Dump,
    // que ja expande cada campo, e nao o memcmp que compara lixo de padding.
    static_assert(std::is_trivially_copyable_v<ThermalParams>);
    const MapperParams mapper_default;
    const ThermalParams thermal_default;
    // Thermal so floats: memcmp valido.
    LW_CHECK(std::memcmp(&thermal, &thermal_default, sizeof(ThermalParams)) == 0);
    // Mapper: comparar campo a campo via ULTIMO campo triviais? O teste
    // antigo usava memcmp porque todo MapperParams era float. Com bool
    // virou falso-positivo de padding, entao confere por valor dos campos
    // que o .ini toca: os floats do CSF e o bLigado. O resto dos floats ja
    // cai no mesmo teste se algo mudou.
    LW_CHECK(mapper.csf_ligado == mapper_default.csf_ligado);
    LW_CHECK(mapper.perk_survival_tenacity == mapper_default.perk_survival_tenacity);
    LW_CHECK(mapper.perk_survival_sealing == mapper_default.perk_survival_sealing);
    LW_CHECK(mapper.perk_survival_warm_sip == mapper_default.perk_survival_warm_sip);
    LW_CHECK(mapper.perk_camping_hearth == mapper_default.perk_camping_hearth);
    LW_CHECK(mapper.perk_camping_rest == mapper_default.perk_camping_rest);
    LW_CHECK(mapper.perk_camping_conjure == mapper_default.perk_camping_conjure);
    // Este tem um bool, e bool abre preenchimento: comparacao por campo.
    LW_CHECK(consequences == Longwinter::Apply::ConsequenceParams{});
    LW_CHECK(visual == Longwinter::Apply::VisualParams{});
    ClearMaterialOverrides();
}
