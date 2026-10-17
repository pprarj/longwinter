// test_fase10_etapaA.cpp
// Fase 10 Etapa A  --  D129 teto, D133 lentidao, D134 regime do frio.
#include "TestFramework.h"
#include "Apply/ActorAxes.h"
#include "Apply/Consequences.h"
#include "Engine/Thermal/DifficultyTable.h"
#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"
#include <limits>
#include <cmath>
using namespace Longwinter::Engine::Thermal;
using namespace Longwinter::Apply;
namespace {
ThermalOutput At(Stage s) {
    ThermalOutput o; o.stage = s;
    switch (s) {
    case Stage::Congelando: o.body_temp = -60.0f; break;
    case Stage::Hipotermia: o.body_temp = -80.0f; break;
    case Stage::Superaquecido: o.body_temp = 60.0f; break;
    case Stage::Exaustao: o.body_temp = 80.0f; break;
    default: o.body_temp = 0.0f; break;
    }
    return o;
}
Consequences Once(const ThermalOutput& o, Difficulty d, const ConsequenceParams& q) {
    ConsequenceState s; ConsequenceInput in; in.difficulty = d;
    return Evaluate(o, in, q, s);
}
float SpeedPenalty(const Consequences& c) {
    AxisReading r; r.base = 100.0f; r.current = 100.0f;
    ConsequenceParams q;
    float t = AxisTarget(Axis::Speed, c, r, q);
    return -t / 100.0f;
}
}
LW_TEST(Fase10_D129_ClothedTarget_NeverCancelsCold) {
    ThermalParams par; par.isolamento_teto = 0.88f;
    LW_CHECK_NEAR(ClothedTarget(-100.0f, 9999.0f, par), -12.0f, 0.001f);
    LW_CHECK_NEAR(ClothedTarget(-50.0f, 9999.0f, par), -6.0f, 0.001f);
    LW_CHECK_NEAR(ClothedTarget(-50.0f, 10.0f, par), -40.0f, 0.001f);
    LW_CHECK_NEAR(ClothedTarget(0.0f, 9999.0f, par), 0.0f, 0.001f);
    ThermalParams bad = par; bad.isolamento_teto = std::numeric_limits<float>::quiet_NaN();
    LW_CHECK_NEAR(ClothedTarget(-100.0f, 9999.0f, bad), -12.0f, 0.001f);
}
LW_TEST(Fase10_D134_LethalStage_IndependentRegimes) {
    for (Difficulty d : {Difficulty::Basico, Difficulty::Intermediario}) {
        auto m = GetDifficultyMultipliers(d);
        LW_CHECK(!IsLethalStage(Stage::Morte, m.calor, m.frio));
        LW_CHECK(m.frio == ColdRegime::Ignorado);
    }
    {
        auto m = GetDifficultyMultipliers(Difficulty::Realista);
        LW_CHECK(IsLethalStage(Stage::Morte, m.calor, m.frio));
        LW_CHECK(m.frio == ColdRegime::Letal);
    }
    {
        ConsequenceParams q;
        auto k0 = Once(At(Stage::Morte), Difficulty::Basico, q);
        LW_CHECK(!k0.kill);
        q.calor_letal_ligado = true;
        auto k1 = Once(At(Stage::Morte), Difficulty::Realista, q);
        LW_CHECK(k1.kill);
    }
}
LW_TEST(Fase10_D133_ThermalSlowness_ByStage_BothSides) {
    ConsequenceParams q;
    auto sl = [&](Stage s){ return Once(At(s), Difficulty::Intermediario, q).thermal_slowness; };
    LW_CHECK_NEAR(sl(Stage::Congelando), 0.15f, 1e-6f);
    LW_CHECK_NEAR(sl(Stage::Hipotermia), 0.30f, 1e-6f);
    LW_CHECK_NEAR(sl(Stage::Superaquecido), 0.15f, 1e-6f);
    LW_CHECK_NEAR(sl(Stage::Exaustao), 0.30f, 1e-6f);
    LW_CHECK_NEAR(sl(Stage::Morno), 0.0f, 1e-6f);
    LW_CHECK_NEAR(sl(Stage::Fresco), 0.0f, 1e-6f);
    LW_CHECK_NEAR(sl(Stage::Morte), 0.0f, 1e-6f);
    LW_CHECK_NEAR(sl(Stage::Desmaio), 0.0f, 1e-6f);
}
LW_TEST(Fase10_D133_SpeedAxis_MultiplicativeComposition) {
    Consequences c; c.volume.movimento = 0.16f; c.thermal_slowness = 0.30f;
    float pen = SpeedPenalty(c);
    LW_CHECK_NEAR(pen, 0.412f, 1e-5f);
    LW_CHECK(pen < 0.46f);
    LW_CHECK(pen < 1.0f);
    c.volume.movimento = 0.5f;
    pen = SpeedPenalty(c);
    LW_CHECK_NEAR(pen, 0.65f, 1e-5f);
    LW_CHECK(pen < 1.0f);
}
LW_TEST(Fase10_D133_DegenerateParamsStayFinite) {
    ConsequenceParams bad;
    bad.lentidao_congelando = std::numeric_limits<float>::quiet_NaN();
    bad.lentidao_hipotermia = std::numeric_limits<float>::infinity();
    bad.lentidao_superaquecido = -1.0f;
    bad.volume_teto = -5.0f;
    for (Stage s : {Stage::Congelando, Stage::Hipotermia, Stage::Superaquecido, Stage::Exaustao}) {
        auto c = Once(At(s), Difficulty::Realista, bad);
        LW_CHECK(std::isfinite(c.thermal_slowness));
        LW_CHECK(c.thermal_slowness >= 0.0f);
        LW_CHECK(c.thermal_slowness <= 1.0f);
    }
}
LW_TEST(Fase10_D133_AxisTarget_SpeedDegenerateStayFinite) {
    Consequences c;
    c.volume.movimento = std::numeric_limits<float>::quiet_NaN();
    c.thermal_slowness = std::numeric_limits<float>::infinity();
    AxisReading r; r.base = std::numeric_limits<float>::quiet_NaN();
    ConsequenceParams q;
    float t = AxisTarget(Axis::Speed, c, r, q);
    LW_CHECK(std::isfinite(t));
}
