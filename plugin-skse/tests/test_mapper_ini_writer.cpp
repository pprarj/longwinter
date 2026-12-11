// test_mapper_ini_writer.cpp
// The settings bridge's line rewriter (D148, Fase 10F Etapa D1): one value
// changes, every comment and the order of the file stay, and what is written
// is what Mapper/Ini reads next - the "reapply" half. The real file is a copy
// of an installed Longwinter.ini (tests/data/Longwinter-installed.ini). The
// file I/O, the Papyrus registration and the tick picking it up only the game
// proves (TESTPLAN T099).

#include "TestFramework.h"

#include "Mapper/Ini.h"
#include "Mapper/IniWriter.h"
#include "Mapper/SettingsCatalog.h"

#include <cstddef>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace Longwinter::Mapper;
using Longwinter::Engine::Thermal::ThermalParams;

LW_TEST(IniWriter_ResetEveryCatalogEntryAndPreserveTheRest)
{
    std::string edited = "\xEF\xBB\xBF[Uncatalogued]\r\nKeep=42 ; preserve\r\n";
    for (const auto& entry : SettingsCatalog()) {
        edited += "[" + std::string(entry.section) + "]\r\n" + std::string(entry.key) + "= override ; preserve\r\n";
    }
    const auto reset = WithSettingDefaults(edited);
    LW_CHECK(reset.has_value());
    const auto ini = Ini::Parse(reset.value());
    LW_CHECK_EQ(ini.Get("Uncatalogued", "Keep").value(), "42");
    for (const auto& entry : SettingsCatalog()) {
        const auto value = ini.Get(entry.section, entry.key);
        if (entry.def.empty()) {
            LW_CHECK(!value);
        } else {
            LW_CHECK_EQ(value.value(), entry.def);
        }
    }
    std::size_t comments = 0;
    for (std::size_t i = 0; (i = reset->find("; preserve\r\n", i)) != std::string::npos; ++i) {
        ++comments;
    }
    LW_CHECK_EQ(comments, SettingsCatalog().size() + 1);
    LW_CHECK_EQ(WithSettingDefaults(*reset).value(), *reset);
}

LW_TEST(IniWriter_ResetKeepsEquivalentSpellingsAndCommentedDefaults)
{
    const std::string defaults =
        "[Thermometer]\r\nfBarX = 0.5\r\n[Geral]\r\niDificuldade = 1.0\r\n"
        "[NPCs]\r\nbLigado = OFF\r\n[Comida]\r\n;sBebidasAlcoolicas = optional\r\n";
    LW_CHECK_EQ(WithSettingDefaults(defaults).value(), defaults);
    LW_CHECK(WithSettingDefaults("").value().empty());
}

namespace
{
    std::string ReadAll(const char* path)
    {
        std::ifstream file(path, std::ios::binary);
        std::stringstream buffer;
        buffer << file.rdbuf();
        return buffer.str();
    }

    std::vector<std::string> LinesOf(const std::string& text)
    {
        std::vector<std::string> lines;
        std::string line;
        for (const char c : text) {
            line += c;
            if (c == '\n') {
                lines.push_back(line);
                line.clear();
            }
        }
        if (!line.empty()) {
            lines.push_back(line);
        }
        return lines;
    }

    // How many lines differ, for two texts with the same line count.
    int ChangedLines(const std::string& a, const std::string& b)
    {
        const auto la = LinesOf(a);
        const auto lb = LinesOf(b);
        if (la.size() != lb.size()) {
            return -1;
        }
        int changed = 0;
        for (std::size_t i = 0; i < la.size(); ++i) {
            changed += la[i] != lb[i] ? 1 : 0;
        }
        return changed;
    }

    struct Applied
    {
        MapperParams mapper;
        ThermalParams thermal;
        Longwinter::Apply::ConsequenceParams consequences;
        DebugFlags debug;
        Longwinter::Apply::VisualParams visual;
        IniApplyResult result;
    };

    Applied ApplyText(const std::string& text)
    {
        Applied a;
        a.result = ApplyIni(Ini::Parse(text), a.mapper, a.thermal, a.consequences, a.debug, a.visual);
        return a;
    }
}

LW_TEST(Mapper_IniWriter_ReplacesOnlyTheValue)
{
    std::string text = "; head\n[Celula]\n; the wind\n  fVentoMax   =  75   ; km/h, keep\nfNoite = 3\n";
    LW_CHECK(SetIniValue(text, "Celula", "fVentoMax", "40") == IniWrite::Replaced);
    LW_CHECK_EQ(text, std::string("; head\n[Celula]\n; the wind\n  fVentoMax   =  40   ; km/h, keep\nfNoite = 3\n"));
    // Same value: same text.
    const std::string before = text;
    LW_CHECK(SetIniValue(text, "Celula", "fVentoMax", "40") == IniWrite::Replaced);
    LW_CHECK_EQ(text, before);
}

LW_TEST(Mapper_IniWriter_NamesAreCaseInsensitive_LikeTheReader)
{
    std::string text = "[celula]\nFVENTOMAX = 75\n";
    LW_CHECK(SetIniValue(text, "Celula", "fVentoMax", "40") == IniWrite::Replaced);
    LW_CHECK_EQ(text, std::string("[celula]\nFVENTOMAX = 40\n"));
}

LW_TEST(Mapper_IniWriter_UncommentsTheDocumentedLine_NotProse)
{
    // The prose line starts with the key name too; only the documented form
    // (one value token after "=") is a candidate, and ";key" wins "; key".
    std::string text =
        "[Thermometer]\n"
        "; bThermometerAlways = 1 also shows the line by itself\n"
        "; bThermometerAlways = 0\n"
        ";bThermometerAlways = 0\n"
        "[CSF]\n";
    LW_CHECK(SetIniValue(text, "Thermometer", "bThermometerAlways", "1") == IniWrite::Uncommented);
    LW_CHECK_EQ(text, std::string("[Thermometer]\n"
                                  "; bThermometerAlways = 1 also shows the line by itself\n"
                                  "; bThermometerAlways = 0\n"
                                  "bThermometerAlways = 1\n"
                                  "[CSF]\n"));
    // A second write finds the now-active line.
    LW_CHECK(SetIniValue(text, "Thermometer", "bThermometerAlways", "0") == IniWrite::Replaced);
    LW_CHECK(Ini::Parse(text).GetBool("Thermometer", "bThermometerAlways") == false);
}

LW_TEST(Mapper_IniWriter_SpacedCommentForm_WhenItIsTheOnlyOne)
{
    std::string text = "[Thermometer]\n; bThermometerEnabled = 0\n";
    LW_CHECK(SetIniValue(text, "Thermometer", "bThermometerEnabled", "1") == IniWrite::Uncommented);
    LW_CHECK_EQ(text, std::string("[Thermometer]\nbThermometerEnabled = 1\n"));
}

LW_TEST(Mapper_IniWriter_CommentInAnotherSection_IsNotTaken)
{
    std::string text = "[Visual]\n;bBarra = 1\n[Agua]\nfAguaBase = -12\n";
    LW_CHECK(SetIniValue(text, "Agua", "bBarra", "0") == IniWrite::Inserted);
    LW_CHECK_EQ(text, std::string("[Visual]\n;bBarra = 1\n[Agua]\nfAguaBase = -12\nbBarra = 0\n"));
}

LW_TEST(Mapper_IniWriter_InsertsAfterTheSectionsLastKey)
{
    std::string text = "[A]\nx = 1\n\n; about B\n[B]\ny = 2\n";
    LW_CHECK(SetIniValue(text, "A", "z", "3") == IniWrite::Inserted);
    // After the last key, not after the comment that introduces [B].
    LW_CHECK_EQ(text, std::string("[A]\nx = 1\nz = 3\n\n; about B\n[B]\ny = 2\n"));
    LW_CHECK(Ini::Parse(text).Get("A", "z") == std::string("3"));
    LW_CHECK(Ini::Parse(text).Get("B", "y") == std::string("2"));
}

LW_TEST(Mapper_IniWriter_LastLineWithoutEnding)
{
    std::string text = "[A]\r\nx = 1";
    LW_CHECK(SetIniValue(text, "A", "y", "2") == IniWrite::Inserted);
    LW_CHECK_EQ(text, std::string("[A]\r\nx = 1\r\ny = 2"));
}

LW_TEST(Mapper_IniWriter_AppendsAMissingSection_WithTheFilesEnding)
{
    std::string crlf = "[A]\r\nx = 1\r\n";
    LW_CHECK(SetIniValue(crlf, "Thermometer", "iThermometerMode", "1") == IniWrite::AppendedSection);
    LW_CHECK_EQ(crlf, std::string("[A]\r\nx = 1\r\n[Thermometer]\r\niThermometerMode = 1\r\n"));

    std::string lf = "[A]\nx = 1";
    LW_CHECK(SetIniValue(lf, "B", "y", "2") == IniWrite::AppendedSection);
    LW_CHECK_EQ(lf, std::string("[A]\nx = 1\n[B]\ny = 2\n"));

    std::string empty;
    LW_CHECK(SetIniValue(empty, "B", "y", "2") == IniWrite::AppendedSection);
    LW_CHECK_EQ(empty, std::string("[B]\r\ny = 2\r\n"));
}

LW_TEST(Mapper_IniWriter_EveryDuplicate_IsRewritten)
{
    // The reader keeps the last one; rewriting all keeps "written = read".
    std::string text = "[A]\nx = 1\n[B]\n[A]\nx = 2\n";
    LW_CHECK(SetIniValue(text, "A", "x", "9") == IniWrite::Replaced);
    LW_CHECK_EQ(text, std::string("[A]\nx = 9\n[B]\n[A]\nx = 9\n"));
}

LW_TEST(Mapper_IniWriter_RejectsWhatCannotBeReadBack)
{
    const std::string original = "[A]\nx = 1\n";
    for (const char* bad : { "", "   ", "1 ; two", "a#b", "1\n2", "1\r" }) {
        std::string text = original;
        LW_CHECK(SetIniValue(text, "A", "x", bad) == IniWrite::Rejected);
        LW_CHECK_EQ(text, original);
    }
    for (const char* bad_name : { "", "a=b", "[A]", "x;y", "x#y" }) {
        std::string text = original;
        LW_CHECK(SetIniValue(text, bad_name, "x", "1") == IniWrite::Rejected);
        LW_CHECK(SetIniValue(text, "A", bad_name, "1") == IniWrite::Rejected);
        LW_CHECK_EQ(text, original);
    }
    // Values are trimmed, and a value may hold spaces and "=" (sMarca does).
    std::string text = original;
    LW_CHECK(SetIniValue(text, "A", "x", "  r1/passo 3  ") == IniWrite::Replaced);
    LW_CHECK(Ini::Parse(text).Get("A", "x") == std::string("r1/passo 3"));
}

LW_TEST(Mapper_IniWriter_FormatsReadBackAsTheSameValue)
{
    LW_CHECK_EQ(FormatIniFloat(5.0f), std::string("5"));
    LW_CHECK_EQ(FormatIniFloat(0.1f), std::string("0.1"));
    LW_CHECK_EQ(FormatIniFloat(-12.5f), std::string("-12.5"));
    LW_CHECK_EQ(FormatIniInt(-3), std::string("-3"));
    LW_CHECK_EQ(FormatIniBool(true), std::string("1"));
    LW_CHECK_EQ(FormatIniBool(false), std::string("0"));
    for (const float v : { 0.1f, 0.35f, 1.0f / 3.0f, 75.0f, -22.0f, 0.0125f }) {
        std::string text = "[Celula]\nfVentoMax = 1\n";
        SetIniValue(text, "Celula", "fVentoMax", FormatIniFloat(v));
        LW_CHECK(Ini::Parse(text).GetFloat("Celula", "fVentoMax") == v);
    }
}

// The real file: every documented key, written one after the other with its
// own documented value, changes exactly one line each time, keeps the line
// count, and the whole file then applies with nothing rejected.
LW_TEST(Mapper_IniWriter_RealIni_EveryDocumentedKey)
{
    const std::string original = ReadAll(LW_INI_REAL);
    LW_CHECK(original.size() > 1000);
    LW_CHECK(original.find("\r\n") != std::string::npos);

    struct Key { std::string section, key, value; };
    std::vector<Key> keys;
    std::string section;
    for (const auto& raw : LinesOf(original)) {
        std::string line = raw;
        while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) {
            line.pop_back();
        }
        if (line.size() > 2 && line.front() == '[' && line.back() == ']') {
            section = line.substr(1, line.size() - 2);
            continue;
        }
        // ";fKey = v" and "; bKey = v" - a documented key with one value token.
        std::string rest = line.size() > 1 && line[0] == ';' ? line.substr(1) : std::string{};
        while (!rest.empty() && rest.front() == ' ') {
            rest.erase(0, 1);
        }
        const auto eq = rest.find('=');
        if (rest.size() < 2 || eq == std::string::npos || std::string("fibs").find(rest[0]) == std::string::npos
            || !(rest[1] >= 'A' && rest[1] <= 'Z')) {
            continue;
        }
        std::string key = rest.substr(0, eq);
        while (!key.empty() && key.back() == ' ') {
            key.pop_back();
        }
        std::string value = rest.substr(eq + 1);
        while (!value.empty() && value.front() == ' ') {
            value.erase(0, 1);
        }
        if (value.empty() || value.find(' ') != std::string::npos || key.find(' ') != std::string::npos) {
            continue;
        }
        keys.push_back({ section, key, value });
    }
    LW_CHECK(keys.size() > 40);

    std::string text = original;
    for (const auto& k : keys) {
        const std::string before = text;
        const IniWrite kind = SetIniValue(text, k.section, k.key, k.value);
        LW_CHECK(kind == IniWrite::Uncommented || kind == IniWrite::Replaced);
        LW_CHECK(ChangedLines(before, text) <= 1);
        LW_CHECK(Ini::Parse(text).Get(k.section, k.key) == k.value);
    }
    LW_CHECK_EQ(LinesOf(text).size(), LinesOf(original).size());
    const Applied applied = ApplyText(text);
    LW_CHECK_EQ(applied.result.rejected, 0);
    LW_CHECK_EQ(Ini::Parse(text).MalformedLines(), 0);
}

// The reapply half: what the bridge writes is what the config applies on
// its next read, through the same ApplyIni the DLL runs.
LW_TEST(Mapper_IniWriter_RealIni_WrittenIsApplied)
{
    std::string text = ReadAll(LW_INI_REAL);
    const Applied before = ApplyText(text);
    LW_CHECK(before.visual.termometro.ligado); // D251: on by default

    LW_CHECK(SetIniValue(text, "Celula", "fVentoMax", FormatIniFloat(40.0f)) == IniWrite::Uncommented);
    LW_CHECK(SetIniValue(text, "Thermometer", "bThermometerEnabled", FormatIniBool(false)) == IniWrite::Uncommented);
    LW_CHECK(SetIniValue(text, "Thermometer", "fThermometerUpdateSec", FormatIniFloat(12.0f)) == IniWrite::Uncommented);
    LW_CHECK(SetIniValue(text, "NPCs", "iSeguidorRefresco", FormatIniInt(2)) == IniWrite::Uncommented);
    LW_CHECK(SetIniValue(text, "Debug", "iCustoACadaTiques", FormatIniInt(5)) == IniWrite::Replaced);

    const Applied after = ApplyText(text);
    LW_CHECK_EQ(after.result.rejected, 0);
    LW_CHECK_NEAR(after.mapper.vento_max, 40.0, 1e-6);
    LW_CHECK(!after.visual.termometro.ligado);
    LW_CHECK_NEAR(after.visual.termometro.intervalo, 12.0f, 1e-6f);
    LW_CHECK_EQ(after.consequences.seguidor_refresco, 2);
    LW_CHECK_EQ(after.debug.cost_every_ticks, 5);
    // Four comments became keys; nothing else moved.
    LW_CHECK_EQ(after.result.applied, before.result.applied + 4);
}
