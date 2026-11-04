// test_apply_faint.cpp
// Conserto do desmaio (D134, D156): o sorteio do desfecho, por desfecho e
// por borda. O sorteio entra como numeros, entao cada ramo se escolhe.

#include "TestFramework.h"

#include "Apply/Consequences.h"
#include "Apply/Faint.h"
#include "Engine/Thermal/StageTable.h"

#include <cmath>
#include <limits>

using namespace Longwinter::Apply;
using namespace Longwinter::Engine::Thermal;

namespace
{
    constexpr float kEps = 1e-4f;

    bool Near(float a, float b)
    {
        return std::fabs(a - b) < kEps;
    }

    FaintWorld ColdFar()
    {
        FaintWorld w;
        w.side = FaintSide::Frio;
        w.road_reader = true;
        return w;
    }

    FaintWorld HeatFar(bool interior)
    {
        FaintWorld w;
        w.side = FaintSide::Calor;
        w.interior = interior;
        return w;
    }

    FaintRolls Rolls(float rescue, float who = 0.5f, float robbery = 0.5f, float death = 0.5f)
    {
        FaintRolls r;
        r.rescue = rescue;
        r.who = who;
        r.robbery = robbery;
        r.death = death;
        return r;
    }

    const ConsequenceParams kP{};
}

// --- Frio: A, o caminho frequente ---

LW_TEST(Faint_Cold_NothingNear_WakesInPlace_HypothermiaFull)
{
    FaintWorld w = ColdFar();
    w.wetness = 0.7f;
    const FaintDecision d = DecideFaint(w, kP, Rolls(0.0f));
    LW_CHECK(d.outcome == FaintOutcome::NoLugar);
    LW_CHECK(Near(d.chance, 0.0f));
    LW_CHECK(!d.moves);
    // Hipotermia no talo: no estagio que antecede a Morte, sem estar nela.
    LW_CHECK(ClassifyStage(d.body_temp) == Stage::Hipotermia);
    LW_CHECK(d.body_temp < -85.0f);
    // Molhado continua molhado.
    LW_CHECK(Near(d.wetness, 0.7f));
    LW_CHECK(d.hours >= kP.resgate_horas_min && d.hours <= kP.resgate_horas_max);
}

LW_TEST(Faint_Cold_DeathOnlyWhereTheLevelAllows)
{
    FaintWorld w = ColdFar();
    for (float death : { 0.0f, 0.2f, 0.5f, 0.99f }) {
        w.death_enabled = false;
        LW_CHECK(DecideFaint(w, kP, Rolls(0.99f, 0.5f, 0.5f, death)).outcome == FaintOutcome::NoLugar);
    }
    w.death_enabled = true;
    const FaintDecision dead = DecideFaint(w, kP, Rolls(0.99f, 0.5f, 0.5f, 0.0f));
    LW_CHECK(dead.outcome == FaintOutcome::Morte);
    LW_CHECK(Near(dead.hours, 0.0f));
    LW_CHECK(!dead.moves);
    // Acima da chance da morte: A, mesmo no nivel letal.
    LW_CHECK(DecideFaint(w, kP, Rolls(0.99f, 0.5f, 0.5f, kP.resgate_morte_chance + 0.01f)).outcome == FaintOutcome::NoLugar);
}

// --- Frio: resgate social, os dois eixos somam ---

LW_TEST(Faint_Cold_SettlementAtZero_FullSettlementChance)
{
    FaintWorld w = ColdFar();
    w.settlement_m = 0.0f;
    w.settlement_destination = true;
    const FaintDecision d = DecideFaint(w, kP, Rolls(0.0f));
    LW_CHECK(Near(d.part_settlement, kP.resgate_aldeia_chance));
    LW_CHECK(d.outcome == FaintOutcome::Aldeia);
    LW_CHECK(d.moves);
    LW_CHECK(Near(d.wetness, 0.0f));
    LW_CHECK(ClassifyStage(d.body_temp) == Stage::Congelando);
}

LW_TEST(Faint_Cold_SettlementAndRoad_Add)
{
    FaintWorld w = ColdFar();
    w.settlement_m = kP.resgate_aldeia_alcance_m * 0.5f;
    w.settlement_destination = true;
    w.road_m = 0.0f;
    float s = 0, r = 0, f = 0;
    const float c = ColdRescueChance(w, kP, s, r, f);
    LW_CHECK(Near(s, kP.resgate_aldeia_chance * 0.5f));
    LW_CHECK(Near(r, kP.resgate_estrada_chance));
    LW_CHECK(Near(f, 0.0f));
    LW_CHECK(Near(c, s + r));
}

LW_TEST(Faint_Cold_Reach_EdgeIsZero_LinearInside)
{
    FaintWorld w = ColdFar();
    w.settlement_destination = true;
    float s = 0, r = 0, f = 0;
    w.settlement_m = kP.resgate_aldeia_alcance_m;
    ColdRescueChance(w, kP, s, r, f);
    LW_CHECK(Near(s, 0.0f));
    w.settlement_m = kP.resgate_aldeia_alcance_m + 1.0f;
    ColdRescueChance(w, kP, s, r, f);
    LW_CHECK(Near(s, 0.0f));
    w.settlement_m = kP.resgate_aldeia_alcance_m * 0.25f;
    ColdRescueChance(w, kP, s, r, f);
    LW_CHECK(Near(s, kP.resgate_aldeia_chance * 0.75f));
}

LW_TEST(Faint_Cold_RoadWithoutReader_NoRoadAxis_NoRobbery)
{
    FaintWorld w = ColdFar();
    w.road_reader = false;
    w.road_m = 0.0f;
    w.settlement_destination = true;
    const FaintDecision d = DecideFaint(w, kP, Rolls(0.99f, 0.5f, 0.0f));
    LW_CHECK(Near(d.part_road, 0.0f));
    LW_CHECK(!d.on_road);
    LW_CHECK(d.outcome == FaintOutcome::NoLugar);
}

LW_TEST(Faint_Cold_RoadWithoutDestination_DoesNotRescue_StillRobs)
{
    FaintWorld w = ColdFar();
    w.road_m = 0.0f;
    w.settlement_destination = false;
    const FaintDecision d = DecideFaint(w, kP, Rolls(0.0f, 0.5f, 0.0f));
    LW_CHECK(Near(d.part_road, 0.0f));
    LW_CHECK(d.on_road);
    LW_CHECK(d.outcome == FaintOutcome::Roubado);
}

LW_TEST(Faint_Cold_FailOnRoad_Robbed_GoldInRange_InPlace)
{
    FaintWorld w = ColdFar();
    w.road_m = 10.0f;
    w.settlement_destination = true;
    w.wetness = 0.4f;
    FaintRolls r = Rolls(0.99f, 0.5f, 0.0f);
    r.gold = 0.0f;
    const FaintDecision d = DecideFaint(w, kP, r);
    LW_CHECK(d.outcome == FaintOutcome::Roubado);
    LW_CHECK(!d.moves);
    LW_CHECK(Near(d.gold_fraction, kP.resgate_roubo_ouro_min));
    LW_CHECK(Near(d.wetness, 0.4f));
    LW_CHECK(ClassifyStage(d.body_temp) == Stage::Hipotermia);
    r.gold = 0.99999f;
    LW_CHECK(std::fabs(DecideFaint(w, kP, r).gold_fraction - kP.resgate_roubo_ouro_max) < 1e-3f);
}

LW_TEST(Faint_Cold_RobbedIsNeverDeath)
{
    // Na estrada passa gente: quem rouba nao mata. Morte so fora da estrada.
    FaintWorld w = ColdFar();
    w.road_m = 0.0f;
    w.death_enabled = true;
    LW_CHECK(DecideFaint(w, kP, Rolls(0.99f, 0.5f, 0.0f, 0.0f)).outcome == FaintOutcome::Roubado);
}

LW_TEST(Faint_Cold_RobberyChanceZero_FallsToAOrDeath)
{
    ConsequenceParams p;
    p.resgate_roubo_chance = 0.0f;
    FaintWorld w = ColdFar();
    w.road_m = 0.0f;
    LW_CHECK(DecideFaint(w, p, Rolls(0.99f, 0.5f, 0.0f)).outcome == FaintOutcome::NoLugar);
    w.death_enabled = true;
    LW_CHECK(DecideFaint(w, p, Rolls(0.99f, 0.5f, 0.0f, 0.0f)).outcome == FaintOutcome::Morte);
}

// --- Frio: o seguidor ---

LW_TEST(Faint_Cold_FollowerStanding_Adds_DownDoesNot)
{
    FaintWorld w = ColdFar();
    w.follower_standing = true;
    float s = 0, r = 0, f = 0;
    LW_CHECK(Near(ColdRescueChance(w, kP, s, r, f), kP.resgate_seguidor_chance));
    w.follower_standing = false;
    w.follower_down = true;
    LW_CHECK(Near(ColdRescueChance(w, kP, s, r, f), 0.0f));
}

LW_TEST(Faint_Cold_OnlyFollower_LightsTheFire_StaysNear)
{
    FaintWorld w = ColdFar();
    w.follower_standing = true;
    w.wetness = 1.0f;
    const FaintDecision d = DecideFaint(w, kP, Rolls(0.0f));
    LW_CHECK(d.outcome == FaintOutcome::Seguidor);
    LW_CHECK(!d.moves); // o seguidor e destino: o fogo e onde ele esta
    LW_CHECK(Near(d.wetness, 0.0f));
}

LW_TEST(Faint_Cold_WhoRescued_ByWeight)
{
    FaintWorld w = ColdFar();
    w.follower_standing = true;
    w.settlement_m = 0.0f;
    w.settlement_destination = true;
    // social = 0,6, seguidor = 0,3: abaixo de 0,6/0,9 e o povoado.
    LW_CHECK(DecideFaint(w, kP, Rolls(0.0f, 0.0f)).outcome == FaintOutcome::Aldeia);
    LW_CHECK(DecideFaint(w, kP, Rolls(0.0f, 0.99f)).outcome == FaintOutcome::Seguidor);
    const FaintDecision d = DecideFaint(w, kP, Rolls(0.0f, 0.0f));
    LW_CHECK(d.follower_goes); // levado ao povoado, o seguidor vai junto
}

LW_TEST(Faint_Cold_Ceiling)
{
    ConsequenceParams p;
    p.resgate_chance_teto = 0.5f;
    p.resgate_roubo_chance = 0.0f; // na estrada a falha roubaria; aqui so o teto
    FaintWorld w = ColdFar();
    w.settlement_m = 0.0f;
    w.settlement_destination = true;
    w.road_m = 0.0f;
    w.follower_standing = true;
    float s = 0, r = 0, f = 0;
    LW_CHECK(Near(ColdRescueChance(w, p, s, r, f), 0.5f));
    LW_CHECK(DecideFaint(w, p, Rolls(0.51f, 0.5f, 0.99f)).outcome == FaintOutcome::NoLugar);
}

// --- Calor: o lugar acolhe ---

LW_TEST(Faint_Heat_Interior_ExitInReach)
{
    FaintWorld w = HeatFar(true);
    w.exit_m = kP.resgate_calor_saida_alcance_m * 0.5f;
    w.water_m = 1.0f; // agua no interior nao conta: na mina e a saida
    const FaintDecision d = DecideFaint(w, kP, Rolls(0.0f));
    LW_CHECK(d.outcome == FaintOutcome::Saida);
    LW_CHECK(d.moves);
    LW_CHECK(ClassifyStage(d.body_temp) == Stage::Superaquecido);
}

LW_TEST(Faint_Heat_Interior_ExitBeyondReach_FollowerCarriesFarther)
{
    FaintWorld w = HeatFar(true);
    w.exit_m = kP.resgate_calor_saida_alcance_m * 1.5f;
    LW_CHECK(DecideFaint(w, kP, Rolls(0.0f)).outcome == FaintOutcome::NoLugar);
    w.follower_standing = true;
    const FaintDecision d = DecideFaint(w, kP, Rolls(0.0f));
    LW_CHECK(d.outcome == FaintOutcome::Saida);
    LW_CHECK(d.follower_goes);
}

LW_TEST(Faint_Heat_Exterior_NearestOfWaterAndShade)
{
    FaintWorld w = HeatFar(false);
    w.water_m = 20.0f;
    w.shade_m = 10.0f;
    LW_CHECK(DecideFaint(w, kP, Rolls(0.0f)).outcome == FaintOutcome::Sombra);
    w.shade_m = 30.0f;
    const FaintDecision d = DecideFaint(w, kP, Rolls(0.0f));
    LW_CHECK(d.outcome == FaintOutcome::Agua);
    LW_CHECK(d.wetness >= kP.resgate_umidade_agua);
    w.water_m = -1.0f;
    w.exit_m = 1.0f; // saida no exterior nao conta
    LW_CHECK(DecideFaint(w, kP, Rolls(0.0f)).outcome == FaintOutcome::Sombra);
}

LW_TEST(Faint_Heat_NoPlace_NoChance_AOrDeath)
{
    FaintWorld w = HeatFar(false);
    w.follower_standing = true;
    const FaintDecision d = DecideFaint(w, kP, Rolls(0.0f, 0.5f, 0.0f, 0.99f));
    LW_CHECK(Near(d.chance, 0.0f));
    LW_CHECK(d.outcome == FaintOutcome::NoLugar);
    LW_CHECK(ClassifyStage(d.body_temp) == Stage::Exaustao);
    w.death_enabled = true;
    LW_CHECK(DecideFaint(w, kP, Rolls(0.0f, 0.5f, 0.0f, 0.0f)).outcome == FaintOutcome::Morte);
}

LW_TEST(Faint_Heat_ChanceIsBasePlusFollower_NeverRobbed)
{
    FaintWorld w = HeatFar(false);
    w.shade_m = 1.0f;
    LW_CHECK(Near(DecideFaint(w, kP, Rolls(0.99f)).chance, kP.resgate_calor_chance));
    w.follower_standing = true;
    const FaintDecision d = DecideFaint(w, kP, Rolls(0.99f, 0.5f, 0.0f));
    LW_CHECK(Near(d.chance, std::min(kP.resgate_calor_chance + kP.resgate_seguidor_chance, kP.resgate_chance_teto)));
    LW_CHECK(d.outcome == FaintOutcome::NoLugar);
}

// --- Horas, bordas, harness ---

LW_TEST(Faint_Hours_RangeAndSwappedBounds)
{
    ConsequenceParams p;
    p.resgate_horas_min = 8.0f;
    p.resgate_horas_max = 2.0f;
    FaintRolls r = Rolls(0.99f);
    r.hours = 0.0f;
    LW_CHECK(Near(DecideFaint(ColdFar(), p, r).hours, 2.0f));
    r.hours = 0.99999f;
    LW_CHECK(std::fabs(DecideFaint(ColdFar(), p, r).hours - 8.0f) < 1e-3f);
}

LW_TEST(Faint_Garbage_ReadsAsNothing)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    FaintWorld w = ColdFar();
    w.settlement_m = nan;
    w.road_m = nan;
    w.wetness = nan;
    FaintRolls r = Rolls(nan, nan, nan, nan);
    r.hours = nan;
    r.gold = nan;
    const FaintDecision d = DecideFaint(w, kP, r);
    LW_CHECK(Near(d.chance, 0.0f));
    LW_CHECK(d.outcome == FaintOutcome::NoLugar);
    LW_CHECK(std::isfinite(d.hours) && std::isfinite(d.body_temp) && std::isfinite(d.wetness));
}

LW_TEST(Faint_Names_RoundTrip)
{
    for (int i = 0; i < kFaintOutcomeCount; ++i) {
        const auto o = static_cast<FaintOutcome>(i);
        FaintOutcome back = FaintOutcome::Morte;
        LW_CHECK(ParseFaintOutcome(ToString(o), back));
        LW_CHECK(back == o);
    }
    FaintOutcome x = FaintOutcome::NoLugar;
    LW_CHECK(ParseFaintOutcome(" Aldeia ", x) && x == FaintOutcome::Aldeia);
    LW_CHECK(!ParseFaintOutcome("sorteio", x));
    LW_CHECK(!ParseFaintOutcome("", x));
}

LW_TEST(Faint_Force_EveryOutcome_SameFinish)
{
    FaintWorld w = ColdFar();
    w.follower_standing = true;
    for (int i = 0; i < kFaintOutcomeCount; ++i) {
        const auto o = static_cast<FaintOutcome>(i);
        const FaintDecision d = ForceFaint(o, w, kP, Rolls(0.5f));
        LW_CHECK(d.outcome == o);
        const bool in_place = o == FaintOutcome::NoLugar || o == FaintOutcome::Roubado || o == FaintOutcome::Morte
                           || o == FaintOutcome::Seguidor;
        LW_CHECK(d.moves == !in_place);
        LW_CHECK((o == FaintOutcome::Morte) == (d.hours == 0.0f));
        LW_CHECK((o == FaintOutcome::Roubado) == (d.gold_fraction > 0.0f));
    }
}

LW_TEST(Faint_RoadModel_DerivedFromThePath)
{
    LW_CHECK(IsRoadModel("Landscape\\Roads\\RoadStraight01.nif"));
    LW_CHECK(IsRoadModel("landscape/roads/RoadChunkS01.nif"));
    LW_CHECK(IsRoadModel("meshes\\Landscape\\Roads\\RoadCurve90R01.nif"));
    LW_CHECK(!IsRoadModel("Dungeons\\Dwemer\\Roads\\DweRoadStraight01.nif"));
    LW_CHECK(!IsRoadModel("Clutter\\Signage\\RoadSigns\\RoadSignDawnstar01L.nif"));
    LW_CHECK(!IsRoadModel(""));
}

// --- A ligacao com o gatilho: no nivel letal o sorteio vem antes da morte ---

LW_TEST(Faint_Lethal_RollsBeforeDeath_SwitchRestoresKill)
{
    ConsequenceParams p;
    ConsequenceInput in;
    in.difficulty = Difficulty::Realista;
    in.rescue_before_death = true;
    ThermalOutput out;
    out.stage = Stage::Morte;
    out.body_temp = -95.0f;
    ConsequenceState state;
    Consequences c = Evaluate(out, in, p, state);
    LW_CHECK(!c.kill);
    LW_CHECK(c.faint);
    LW_CHECK(c.faint_lethal);
    // O intervalo vale tambem aqui: o tique seguinte nao sorteia de novo.
    c = Evaluate(out, in, p, state);
    LW_CHECK(!c.faint && !c.kill);

    // Sem a chave (o padrao da entrada: NPC, seguidor, bAntesDaMorte=0), o
    // estagio letal mata na hora, como antes.
    in.rescue_before_death = false;
    ConsequenceState fresh;
    c = Evaluate(out, in, p, fresh);
    LW_CHECK(c.kill);
    LW_CHECK(!c.faint);
    LW_CHECK(!c.faint_lethal);
}

LW_TEST(Faint_NonLethal_FaintIsNotLethal)
{
    ConsequenceParams p;
    ConsequenceInput in;
    in.difficulty = Difficulty::Intermediario;
    ThermalOutput out;
    out.stage = Stage::Morte;
    out.body_temp = -95.0f;
    ConsequenceState state;
    const Consequences c = Evaluate(out, in, p, state);
    LW_CHECK(c.faint);
    LW_CHECK(!c.faint_lethal);
    LW_CHECK(!c.kill);
}
