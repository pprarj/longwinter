// test_fase10f_g.cpp
// Fase 10F etapa G (D171): the player's menu. The catalog marks the entries a
// player changes without knowing the model, their pages come first, each has
// a help line; the difficulty has a key of its own, the harness's level still
// wins over it, and the worst the cold can do has a ceiling.

#include "TestFramework.h"

#include "Apply/Consequences.h"
#include "Apply/Visual.h"
#include "Engine/Thermal/StageTable.h"
#include "Mapper/Ini.h"
#include "Mapper/MapperParams.h"
#include "Mapper/SettingsCatalog.h"

#include <cctype>
#include <set>
#include <string>

using namespace Longwinter::Mapper;
using Longwinter::Apply::ConsequenceInput;
using Longwinter::Apply::ConsequenceParams;
using Longwinter::Apply::ConsequenceState;
using Longwinter::Apply::Consequences;
using Longwinter::Apply::VisualParams;
using Longwinter::Engine::Thermal::Difficulty;
using Longwinter::Engine::Thermal::Stage;
using Longwinter::Engine::Thermal::ThermalOutput;
using Longwinter::Engine::Thermal::ThermalParams;

namespace
{
    struct Applied
    {
        MapperParams mapper;
        ConsequenceParams consequences;
        IniApplyResult result;
    };

    Applied Apply(const std::string& text)
    {
        Applied out;
        ThermalParams thermal;
        DebugFlags debug;
        VisualParams visual;
        out.result = ApplyIni(Ini::Parse(text), out.mapper, thermal, out.consequences, debug, visual);
        return out;
    }

    Consequences AtDeathStage(Difficulty level, const ConsequenceParams& params)
    {
        ThermalOutput output;
        output.stage = Stage::Morte;
        output.body_temp = -95.0f;
        ConsequenceInput input;
        input.difficulty = level;
        input.health_fraction = 1.0f;
        input.delta_seconds = 3.0f;
        ConsequenceState state;
        return Longwinter::Apply::Evaluate(output, input, params, state);
    }

    bool HasSpace(std::string_view text)
    {
        return text.find(' ') != std::string_view::npos;
    }
}

// The mark lives in the catalog; the player sees about thirty entries, every
// one with a help line, and the advanced ones carry none.
LW_TEST(Fase10FG_Catalog_PlayerTierIsMarkedAndSmall)
{
    int player = 0;
    for (const auto& entry : SettingsCatalog()) {
        if (entry.tier == SettingTier::Player) {
            ++player;
            if (entry.help.size() < 20) {
                std::cerr << "  no help line: [" << entry.section << "] " << entry.key << "\n";
                LW_CHECK(false);
            }
        } else {
            LW_CHECK(entry.help.empty());
        }
    }
    LW_CHECK(player >= 20);
    // D228 put the two widgets' places on the player page (four entries);
    // D243 the camp wheel's switch and key (two); D251/D254 the reading's
    // key and form and the three cause switches (five); D266 the ice sound
    // switch (one); D291 the ethereal mug switch (one); D320 the Guide Options
    // page: the five switches, one per first-time hint, the kit lesson and the
    // two waits (sixteen).
    // D341: the cold wound warning, its switch and its interval (two).
    // D344: the two bars' places (five).
    LW_CHECK(player <= 68);
}

// Every Player page before every Advanced page, and a page holds one tier.
LW_TEST(Fase10FG_Pages_PlayerPagesComeFirst)
{
    const auto pages = SettingsPages();
    LW_CHECK(!pages.empty());
    LW_CHECK(PageTier(pages.front()) == SettingTier::Player);
    bool advanced_seen = false;
    int player_pages = 0;
    for (const auto page : pages) {
        const auto tier = PageTier(page);
        if (tier == SettingTier::Advanced) {
            advanced_seen = true;
            LW_CHECK(page.starts_with("Advanced: "));
        } else {
            LW_CHECK(!advanced_seen);
            LW_CHECK(!page.starts_with("Advanced"));
            ++player_pages;
        }
        for (const auto index : PageEntryIndices(page)) {
            LW_CHECK(SettingsCatalog()[index].tier == tier);
        }
    }
    LW_CHECK(advanced_seen);
    LW_CHECK_EQ(player_pages, 4); // D320: Guide Options
    // Case does not change the tier (D168).
    LW_CHECK(PageTier("general options") == SettingTier::Player);
    LW_CHECK(PageTier("ADVANCED: MODEL") == SettingTier::Advanced);
    LW_CHECK(PageTier("no such page") == SettingTier::Advanced);
}

// The difficulty and the cold's ceiling sit on the first page.
LW_TEST(Fase10FG_General_HoldsDifficultyAndCeiling)
{
    const auto first = PageEntryIndices(SettingsPages().front());
    std::set<std::string> keys;
    for (const auto index : first) {
        const auto& entry = SettingsCatalog()[index];
        keys.insert(std::string(entry.section) + "." + std::string(entry.key));
    }
    LW_CHECK(keys.count("Geral.iDificuldade") == 1);
    LW_CHECK(keys.count("Consequencias.iDesfechoFrio") == 1);
    LW_CHECK(keys.count("Consequencias.bCalorLetal") == 1);
    const auto* difficulty = FindSetting("Geral", "iDificuldade");
    LW_CHECK(difficulty != nullptr);
    if (difficulty) {
        LW_CHECK(difficulty->kind == SettingKind::Choice);
        LW_CHECK_EQ(SettingChoices(*difficulty).size(), std::size_t{ 3 });
    }
}

// D171 item 6: a page name or a label is never one bare word, the shape the
// VM's string cache hands back in another case (D168).
LW_TEST(Fase10FG_Names_NeverOneBareWord)
{
    for (const auto page : SettingsPages()) {
        if (!HasSpace(page)) {
            std::cerr << "  one-word page: " << page << "\n";
            LW_CHECK(false);
        }
    }
    for (const auto& entry : SettingsCatalog()) {
        if (!HasSpace(entry.label)) {
            std::cerr << "  one-word label: [" << entry.section << "] " << entry.key << " = " << entry.label << "\n";
            LW_CHECK(false);
        }
        for (const auto name : SettingChoices(entry)) {
            LW_CHECK(HasSpace(name));
        }
    }
}

// A Choice holds 0..N-1 and its default is one of them; a Key is a
// DirectInput code.
LW_TEST(Fase10FG_Choices_RangeMatchesTheNames)
{
    int choices = 0;
    int keys = 0;
    for (const auto& entry : SettingsCatalog()) {
        if (entry.kind == SettingKind::Choice) {
            ++choices;
            const auto names = SettingChoices(entry);
            LW_CHECK(names.size() >= 2);
            LW_CHECK_EQ(entry.min, 0.0f);
            LW_CHECK_EQ(entry.max, static_cast<float>(names.size() - 1));
            for (const auto name : names) {
                LW_CHECK(!name.empty());
            }
        } else {
            LW_CHECK(SettingChoices(entry).empty());
        }
        if (entry.kind == SettingKind::Key) {
            ++keys;
            LW_CHECK_EQ(entry.max, 2047.0f);
        }
    }
    LW_CHECK_EQ(choices, 7); // D224: iBodyWidgetPlace is the fourth; D251: [Leitura] iForma the fifth; D278: iModeloTenda; D320: [Inicio] iForma
    LW_CHECK_EQ(keys, 6); // D243: iTeclaRoda is the fifth; D251: [Leitura] iTecla the sixth
}

// The selector changes the level the mapper hands the core.
LW_TEST(Fase10FG_Difficulty_SelectorSetsTheLevel)
{
    LW_CHECK_EQ(Apply("").mapper.nivel, 1);
    LW_CHECK_EQ(Apply("[Geral]\niDificuldade = 0\n").mapper.nivel, 0);
    LW_CHECK_EQ(Apply("[Geral]\niDificuldade = 1\n").mapper.nivel, 1);
    LW_CHECK_EQ(Apply("[Geral]\niDificuldade = 2\n").mapper.nivel, 2);
    // Outside 0..2 or not whole: rejected, the level stays.
    const auto bad = Apply("[Geral]\niDificuldade = 3\n");
    LW_CHECK_EQ(bad.mapper.nivel, 1);
    LW_CHECK_EQ(bad.result.rejected, 1);
    LW_CHECK_EQ(Apply("[Geral]\niDificuldade = 1.5\n").mapper.nivel, 1);
}

// The harness's [Debug] iNivel still works alone, and wins over the menu.
LW_TEST(Fase10FG_Difficulty_HarnessLevelWins)
{
    LW_CHECK_EQ(Apply("[Debug]\niNivel = 0\n").mapper.nivel, 0);
    LW_CHECK_EQ(Apply("[Debug]\niNivel = 2\n").mapper.nivel, 2);
    LW_CHECK_EQ(Apply("[Geral]\niDificuldade = 2\n[Debug]\niNivel = 0\n").mapper.nivel, 0);
    LW_CHECK_EQ(Apply("[Debug]\niNivel = 1\n[Geral]\niDificuldade = 0\n").mapper.nivel, 1);
    // A bad harness value is rejected and leaves the menu's level.
    LW_CHECK_EQ(Apply("[Geral]\niDificuldade = 2\n[Debug]\niNivel = 7\n").mapper.nivel, 2);
}

// The ceiling: 2 (the default) is today's behaviour on every level.
LW_TEST(Fase10FG_ColdCeiling_DefaultKeepsEveryLevel)
{
    const ConsequenceParams base;
    LW_CHECK_EQ(base.desfecho_frio_maximo, 2);
    LW_CHECK_EQ(Apply("").consequences.desfecho_frio_maximo, 2);
    for (const Difficulty level : { Difficulty::Basico, Difficulty::Intermediario }) {
        const auto out = AtDeathStage(level, base);
        LW_CHECK(!out.kill);
        LW_CHECK(out.faint);
    }
    const auto realistic = AtDeathStage(Difficulty::Realista, base);
    LW_CHECK(realistic.kill);
}

// 1: the Realistic death becomes a faint; the others are unchanged.
LW_TEST(Fase10FG_ColdCeiling_FaintAtMost)
{
    const auto params = Apply("[Consequencias]\niDesfechoFrio = 1\n").consequences;
    LW_CHECK_EQ(params.desfecho_frio_maximo, 1);
    for (const Difficulty level : { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista }) {
        const auto out = AtDeathStage(level, params);
        LW_CHECK(!out.kill);
        LW_CHECK(out.faint);
        LW_CHECK(!out.faint_lethal);
    }
}

// 0: no faint and no death, on any level; the damage stays.
LW_TEST(Fase10FG_ColdCeiling_Nothing)
{
    const auto params = Apply("[Consequencias]\niDesfechoFrio = 0\n").consequences;
    for (const Difficulty level : { Difficulty::Basico, Difficulty::Intermediario, Difficulty::Realista }) {
        const auto out = AtDeathStage(level, params);
        LW_CHECK(!out.kill);
        LW_CHECK(!out.faint);
        LW_CHECK(out.health_damage > 0.0f);
    }
    // The heat side is not touched by the cold's ceiling.
    LW_CHECK(Longwinter::Apply::EffectiveHeatRegime(Difficulty::Intermediario, params)
             == Longwinter::Engine::Thermal::HeatRegime::SoDesmaio);
    LW_CHECK_EQ(Apply("[Consequencias]\niDesfechoFrio = 3\n").result.rejected, 1);
}
