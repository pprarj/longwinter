// test_conserto_1104_noite.cpp
// The 2026-11-04 evening round fix (D168-D170): the menus find a page and a
// key whatever case Papyrus hands back, the icy sea reaches Death again, a
// soaked body on land still cools, and each stage says what it does in
// Active Effects.

#include "TestFramework.h"

#include "Apply/Consequences.h"
#include "Apply/StageEffect.h"
#include "Apply/Visual.h"
#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/Ini.h"
#include "Mapper/SettingsCatalog.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>

using namespace Longwinter::Engine::Thermal;
using namespace Longwinter::Mapper;
using Longwinter::Apply::ConsequenceInput;
using Longwinter::Apply::ConsequenceParams;
using Longwinter::Apply::ConsequenceState;
using Longwinter::Apply::VisualParams;

namespace
{
    std::string Cased(std::string_view text, bool upper)
    {
        std::string out(text);
        for (char& c : out) {
            c = static_cast<char>(upper ? std::toupper(static_cast<unsigned char>(c)) : std::tolower(static_cast<unsigned char>(c)));
        }
        return out;
    }

    // The swimming tick of the round 20261104-194629 (Longwinter.log, TICK,
    // bDumpTick=1): Sea of Ghosts, soaked, no heat, a Nord, Intermediario.
    ThermalInput SeaOfGhosts(float activity, float wet_weight)
    {
        ThermalInput in;
        in.ambient_temp = -73.59f;
        in.wind_raw = 0.0f;
        in.clothing_insulation = 15.30f;
        in.clothing_sealing = 0.170f;
        in.clothing_volume = 8.50f;
        in.wetness = 1.0f;
        in.evaporation = 0.0f;
        in.wet_weight = wet_weight;
        in.race = PlayableRace::Nord;
        in.activity = activity;
        in.difficulty = Difficulty::Intermediario;
        in.is_swimming = true;
        in.prev_body_temp = -0.081f;
        in.delta_seconds = 3.003f;
        return in;
    }

    // Where the body settles: the same probe as Mapper::ProjectSettled.
    float Settles(ThermalInput in, const ThermalParams& params)
    {
        in.delta_seconds = params.tique_segundos * 100000.0f;
        return Tick(in, params).body_temp;
    }

    // The round's wet weight: region share 0.137 -> mildness 0.543, no rain.
    constexpr float kRoundWetWeight = 1.0f - 0.543f;
}

// D168, item 1: the VM hands a page back in the case it met first.
LW_TEST(Conserto1104Noite_PageLookup_IgnoresCase)
{
    std::size_t pages = 0;
    for (const auto page : SettingsPages()) {
        const auto exact = PageEntryIndices(page);
        LW_CHECK(!exact.empty());
        LW_CHECK(PageEntryIndices(Cased(page, false)) == exact);
        LW_CHECK(PageEntryIndices(Cased(page, true)) == exact);
        ++pages;
    }
    LW_CHECK(pages > 0);
    // The two pages that came back empty (D168), as the VM spelled them
    // (renamed under "Advanced:" by D171).
    LW_CHECK(!PageEntryIndices("advanced: shelter").empty());
    LW_CHECK(!PageEntryIndices("ADVANCED: MESSAGES").empty());
    LW_CHECK(PageEntryIndices("no such page").empty());
}

// D168: a key from Papyrus is written under the catalog's own spelling.
LW_TEST(Conserto1104Noite_KeyLookup_IgnoresCase)
{
    const SettingEntry* entry = FindSetting("VISUAL", "bbarra");
    LW_CHECK(entry != nullptr);
    if (entry) {
        LW_CHECK(entry->section == "Visual");
        LW_CHECK(entry->key == "bBarra");
    }
    for (const auto& e : SettingsCatalog()) {
        LW_CHECK(FindSetting(Cased(e.section, true), Cased(e.key, false)) == &e);
    }
    LW_CHECK(FindSetting("Visual", "bNoSuchKey") == nullptr);
}

// D169, item 4: the round's numbers come back on the bench, and the cause.
LW_TEST(Conserto1104Noite_SeaOfGhosts_Measured)
{
    ThermalParams params;
    params.roupa_na_agua = 1.0f; // D310: the round was measured with the clothing warm in the water
    params.perda_por_molhado = 0.5f; // D336: and with the straight half-loss
    params.perda_molhado_curva = 1.0f;
    const float first = Settles(SeaOfGhosts(2.0f, kRoundWetWeight), params);   // swimming only
    const float later = Settles(SeaOfGhosts(5.0f, kRoundWetWeight), params);   // swimming + running flag
    const float before = Settles(SeaOfGhosts(5.0f, 1.0f), params);             // 0.2.25: no D166 weight
    const float before_first = Settles(SeaOfGhosts(2.0f, 1.0f), params);
    std::printf("  [B4] wet_weight=%.3f act=2 settles %.2f | act=5 settles %.2f | wet_weight=1 act=2 %.2f act=5 %.2f\n",
        kRoundWetWeight, first, later, before_first, before);
    LW_CHECK(std::fabs(first - (-93.06f)) < 0.15f);
    LW_CHECK(std::fabs(later - (-89.30f)) < 0.15f);
    LW_CHECK(later > kStageBorders[0]);  // the round: Death out of reach
    LW_CHECK(before < kStageBorders[0]); // 0.2.25: Death
}

// D169, item 5: in the water the mild weight is gone; on land it stays.
LW_TEST(Conserto1104Noite_Swimming_FullWetWeight)
{
    const MapperParams mapper;
    const ThermalParams thermal;
    Harvest h;
    h.cell.cell_id = 0x51u;
    h.cell.has_region_weather = true;
    h.cell.region_snow_share = 0.137f; // the Sea of Ghosts region of the round
    h.cell.world_y = 0.0f;
    h.cell.game_hour = 12.0f;
    h.race_editor_id = "NordRace";
    ActorThermalState state;
    state.wetness = 1.0f;

    CellTemperatureState cells_land;
    const Assembled land = Assemble(h, state, cells_land, 3.0f, mapper, thermal);
    LW_CHECK(land.cell.mildness > 0.5f);
    LW_CHECK(land.input.wet_weight < 0.6f); // D166, unchanged

    h.activity.swimming = true;
    CellTemperatureState cells_sea;
    const Assembled sea = Assemble(h, state, cells_sea, 3.0f, mapper, thermal);
    LW_CHECK(sea.input.is_swimming || sea.input.activity > 0.0f);
    LW_CHECK_EQ(sea.input.wet_weight, 1.0f);
}

// D169, item 5: sustained, the icy sea reaches Death and the D134 outcome.
LW_TEST(Conserto1104Noite_SeaOfGhosts_ReachesDeath)
{
    const ThermalParams params;
    ThermalInput in = SeaOfGhosts(5.0f, 1.0f);
    in.prev_body_temp = 0.0f;
    ThermalOutput out{};
    float seconds = 0.0f;
    while (seconds < 1800.0f) {
        out = Tick(in, params);
        in.prev_body_temp = out.body_temp;
        in.prev_exposure_debt = out.exposure_debt;
        in.prev_frostbite_marker = out.frostbite_marker;
        seconds += in.delta_seconds;
        if (out.stage == Stage::Morte) {
            break;
        }
    }
    std::printf("  [B5] Death after %.0f s of the round's sea (body %.2f)\n", seconds, out.body_temp);
    LW_CHECK(out.stage == Stage::Morte);

    const ConsequenceParams cp;
    // Outside Realista: a faint, never a death.
    {
        ConsequenceState st;
        ConsequenceInput ci;
        ci.difficulty = Difficulty::Intermediario;
        ci.rescue_before_death = true;
        const auto c = Longwinter::Apply::Evaluate(out, ci, cp, st);
        LW_CHECK(c.faint);
        LW_CHECK(!c.kill);
        LW_CHECK(!c.faint_lethal);
    }
    // Realista: lethal - the rescue's fall that can kill (D158), or death.
    {
        ConsequenceState st;
        ConsequenceInput ci;
        ci.difficulty = Difficulty::Realista;
        ci.rescue_before_death = true;
        const auto c = Longwinter::Apply::Evaluate(out, ci, cp, st);
        LW_CHECK(c.faint && c.faint_lethal);
        ConsequenceState st2;
        ci.rescue_before_death = false;
        LW_CHECK(Longwinter::Apply::Evaluate(out, ci, cp, st2).kill);
    }
}

// Item 6 and D156: soaked on cold land with no heat, the body does not warm
// - and cools when the place is colder than it.
LW_TEST(Conserto1104Noite_WetColdLand_CoolsButDoesNotWarm)
{
    const ThermalParams params;
    ThermalInput in;
    in.ambient_temp = -40.0f;
    in.clothing_insulation = 10.0f;
    in.clothing_sealing = 0.2f;
    in.wetness = 1.0f;
    in.wet_weight = 1.0f;
    in.race = PlayableRace::Nord;
    in.prev_body_temp = -10.0f;
    in.delta_seconds = 3.0f;
    LW_CHECK(WetColdHoldsWarming(in, params));
    const ThermalOutput colder = Tick(in, params);
    LW_CHECK(colder.body_temp < in.prev_body_temp);

    // The same place with a body colder than where it would settle: held.
    in.prev_body_temp = Settles(in, params) - 10.0f;
    const ThermalOutput held = Tick(in, params);
    LW_CHECK_EQ(held.body_temp, in.prev_body_temp);
    std::printf("  [B6] soaked land: -10.00 -> %.3f (cools); %.3f -> %.3f (held)\n", colder.body_temp,
        in.prev_body_temp, held.body_temp);
}

// D170, item 7: each stage with a consequence says what it does; Comfortable
// says nothing.
LW_TEST(Conserto1104Noite_StageEffectText)
{
    using Longwinter::Apply::StageEffectText;
    const ConsequenceParams cp;
    const float probes[] = { -95.0f, -80.0f, -60.0f, -40.0f, -20.0f, 0.0f, 20.0f, 50.0f, 70.0f, 95.0f };
    int with_text = 0;
    for (const float body : probes) {
        ThermalOutput out{};
        out.body_temp = body;
        out.stage = ClassifyStage(body);
        ConsequenceState st;
        ConsequenceInput ci;
        ci.difficulty = Difficulty::Intermediario;
        ci.rescue_before_death = true;
        const auto c = Longwinter::Apply::Evaluate(out, ci, cp, st);
        const std::string text = StageEffectText(out.stage, c, cp, ci.difficulty);
        std::printf("  [C7] body %6.1f stage %d: \"%s\"\n", body, static_cast<int>(out.stage), text.c_str());
        if (out.stage == Stage::Morno) {
            LW_CHECK(text.empty());
        }
        if (c.thermal_slowness > 0.0f) {
            LW_CHECK(text.find("slower") != std::string::npos);
        }
        if (out.stage == Stage::Morte) {
            LW_CHECK(text.find("Get warm now") != std::string::npos);
        }
        with_text += text.empty() ? 0 : 1;
    }
    LW_CHECK(with_text >= 6);

    // At the health floor the damage line becomes "no longer recovers".
    ThermalOutput out{};
    out.body_temp = -80.0f;
    out.stage = Stage::Hipotermia;
    ConsequenceState st;
    ConsequenceInput ci;
    ci.health_fraction = cp.dano_frio_piso_vida;
    const auto c = Longwinter::Apply::Evaluate(out, ci, cp, st);
    LW_CHECK(StageEffectText(out.stage, c, cp, ci.difficulty).find("no longer recovers") != std::string::npos);
}

// D170: the switch is on unless the .ini turns it off.
LW_TEST(Conserto1104Noite_StageEffectSwitch)
{
    MapperParams mapper;
    ThermalParams thermal;
    ConsequenceParams consequences;
    DebugFlags debug;
    VisualParams visual;
    LW_CHECK(visual.efeito_estagio_ligado);
    const auto off = ApplyIni(Ini::Parse("[Visual]\nbEfeitoEstagio = 0\n"), mapper, thermal, consequences, debug, visual);
    LW_CHECK(!visual.efeito_estagio_ligado);
    LW_CHECK_EQ(off.applied, 1);
    const SettingEntry* entry = FindSetting("Visual", "bEfeitoEstagio");
    LW_CHECK(entry != nullptr);
    if (entry) {
        LW_CHECK(entry->def == "1");
    }
}
