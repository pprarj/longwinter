// test_conserto_1104.cpp
// The 2026-11-04 round fix (D162-D167): the faint's text and timings, the
// climate walks, the stage borders of the thermal bar, the Death stage's own
// slowness, the health floor, and the smelter's tier.

#include "TestFramework.h"

#include "Apply/ActorAxes.h"
#include "Apply/Consequences.h"
#include "Apply/Faint.h"
#include "Engine/Thermal/StageTable.h"
#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/Body.h"
#include "Mapper/CellClimate.h"
#include "Mapper/HeatSeed.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>

using namespace Longwinter::Engine::Thermal;
using namespace Longwinter::Mapper;

namespace
{
    // An ordinary traveller: body clothes and shoes, no armour.
    std::vector<ClothingPiece> CommonClothes()
    {
        std::vector<ClothingPiece> set;
        ClothingPiece body;
        body.keyword_editor_ids = { "ClothingBody", "VendorItemClothing" };
        body.armor_class = ArmorClass::Clothing;
        body.slot_mask = Slot::kBody;
        set.push_back(body);
        ClothingPiece feet;
        feet.keyword_editor_ids = { "ClothingFeet", "VendorItemClothing" };
        feet.armor_class = ArmorClass::Clothing;
        feet.slot_mask = Slot::kFeet;
        set.push_back(feet);
        return set;
    }

    // Mild: a region with no snow in its weather list, south of the coast.
    // Cold: the Dawnstar coast (share 0.60, worldY 40000).
    Harvest Place(bool cold)
    {
        Harvest h;
        h.cell.cell_id = cold ? 0xC0u : 0xA0u;
        h.cell.has_region_weather = true;
        h.cell.region_snow_share = cold ? 0.60f : 0.0f;
        h.cell.world_y = cold ? 40000.0f : 0.0f;
        h.cell.game_hour = 12.0f;
        h.clothing = CommonClothes();
        h.race_editor_id = "NordRace";
        return h;
    }

    Harvest Clear(bool cold)
    {
        Harvest h = Place(cold);
        h.cell.weather_pleasant = true;
        h.cell.weather_wind_speed = 0.1f;
        return h;
    }

    Harvest Rain(bool cold)
    {
        Harvest h = Place(cold);
        h.cell.weather_rain = true;
        h.cell.weather_wind_speed = 0.3f;
        return h;
    }

    Harvest Snow(bool cold)
    {
        Harvest h = Place(cold);
        h.cell.weather_snow = true;
        h.cell.weather_wind_speed = 0.4f;
        return h;
    }

    struct ClimateWalk
    {
        float t_com_frio = -1.0f; // real seconds to the first tick at ComFrio or colder
        float t_congelando = -1.0f;
        float t_hipotermia = -1.0f;
        float body_min = 1000.0f;
        float body_end = 0.0f;
        float wet_end = 0.0f;
        float ambient_end = 0.0f;
    };

    // `swim_seconds` in the water first (the same place, swimming), then
    // out for `minutes` real minutes, 3 s ticks.
    ClimateWalk WalkClimate(Harvest harvest, float minutes, float swim_seconds, const MapperParams& mapper)
    {
        // D310: these walks measure the mild region with the clothing still
        // warm in the water - the rule before D310, pinned so they keep
        // measuring what they measured.
        ThermalParams thermal;
        thermal.roupa_na_agua = 1.0f;
        // D336: and on the straight half-loss (soaked now loses it all, in the
        // water too, and the swim before the clock would come out colder).
        thermal.perda_por_molhado = 0.5f;
        thermal.perda_molhado_curva = 1.0f;
        ActorThermalState state;
        CellTemperatureState cells;
        ClimateWalk w;
        const float dt = 3.0f;
        const int swim_ticks = static_cast<int>(swim_seconds / dt);
        const int ticks = swim_ticks + static_cast<int>(minutes * 60.0f / dt);
        for (int i = 0; i < ticks; ++i) {
            harvest.activity.swimming = i < swim_ticks;
            const Assembled a = Assemble(harvest, state, cells, dt, mapper, thermal);
            const ThermalOutput out = Tick(a.input, thermal);
            state = Advance(a, out);
            if (i < swim_ticks) {
                continue; // the clock starts out of the water
            }
            const float t = static_cast<float>(i - swim_ticks + 1) * dt;
            const int stage = static_cast<int>(ClassifyStage(out.body_temp));
            if (w.t_com_frio < 0.0f && stage <= static_cast<int>(Stage::ComFrio)) {
                w.t_com_frio = t;
            }
            if (w.t_congelando < 0.0f && stage <= static_cast<int>(Stage::Congelando)) {
                w.t_congelando = t;
            }
            if (w.t_hipotermia < 0.0f && stage <= static_cast<int>(Stage::Hipotermia)) {
                w.t_hipotermia = t;
            }
            w.body_min = std::min(w.body_min, out.body_temp);
            w.body_end = out.body_temp;
            w.wet_end = state.wetness;
            w.ambient_end = a.input.ambient_temp;
        }
        return w;
    }

    std::string Minutes(float seconds)
    {
        if (seconds < 0.0f) {
            return "nunca";
        }
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%.1f min", seconds / 60.0f);
        return buffer;
    }

    void Print(const char* name, const ClimateWalk& w)
    {
        std::printf("  MEDIDO %-36s ComFrio=%-9s Congelando=%-9s Hipotermia=%-9s min=%.1f fim=%.1f umidade=%.2f ambiente=%.1f\n",
            name, Minutes(w.t_com_frio).c_str(), Minutes(w.t_congelando).c_str(), Minutes(w.t_hipotermia).c_str(), w.body_min,
            w.body_end, w.wet_end, w.ambient_end);
    }
}

// D166 (item 7): measured, and kept as the table of the MEDIDO. Intermediate
// level, ordinary clothes, walking, noon, 60 real minutes. Prints only.
LW_TEST(Conserto1104_Climate_MeasuredWalks)
{
    const MapperParams mapper;
    Print("(i) amena, ceu limpo, saindo da agua", WalkClimate(Clear(false), 60.0f, 60.0f, mapper));
    Print("(ii) amena, chuva constante", WalkClimate(Rain(false), 60.0f, 0.0f, mapper));
    Print("(iii) fria, chuva", WalkClimate(Rain(true), 60.0f, 0.0f, mapper));
    Print("(iv) fria, neve", WalkClimate(Snow(true), 60.0f, 0.0f, mapper));
    Harvest night_rain = Rain(false);
    night_rain.cell.game_hour = 23.0f;
    Print("(ii-noite) amena, chuva, 23h", WalkClimate(night_rain, 60.0f, 0.0f, mapper));
    Harvest night_clear = Clear(false);
    night_clear.cell.game_hour = 23.0f;
    Print("(i-noite) amena, limpo, agua, 23h", WalkClimate(night_clear, 60.0f, 60.0f, mapper));
    // D166, the discarded alternative: only the cap, the wetness at full weight.
    MapperParams cap_only = mapper;
    cap_only.umidade_amena_peso = 1.0f;
    Print("(ii-so-teto) amena, chuva, peso 1", WalkClimate(Rain(false), 60.0f, 0.0f, cap_only));
}

// D166 (item 8): the mild region after the fix. (i) clear, out of the water:
// never past Fresco, at noon and at night. (ii) steady rain: no Hipotermia
// before chuva_amena_minutos. (iii)/(iv): the cold region is exactly what it
// was - the same walk with the mild rule off (fraction 0 = 0.2.25).
LW_TEST(Conserto1104_MildClimate_Rules)
{
    const MapperParams mapper;
    MapperParams before = mapper;
    before.chuva_amena_fracao = 0.0f; // the mild rule off: 0.2.25

    const ClimateWalk day = WalkClimate(Clear(false), 60.0f, 60.0f, mapper);
    LW_CHECK(day.t_com_frio < 0.0f);
    LW_CHECK(day.body_min > kStageBorders[3]);
    Harvest night = Clear(false);
    night.cell.game_hour = 23.0f;
    const ClimateWalk dark = WalkClimate(night, 60.0f, 60.0f, mapper);
    LW_CHECK(dark.t_com_frio < 0.0f);
    LW_CHECK(dark.body_min > kStageBorders[3]);
    // the same night walk before the fix crossed into ComFrio
    LW_CHECK(WalkClimate(night, 60.0f, 60.0f, before).t_com_frio > 0.0f);

    const ClimateWalk rain = WalkClimate(Rain(false), 60.0f, 0.0f, mapper);
    LW_CHECK(rain.t_hipotermia < 0.0f || rain.t_hipotermia >= mapper.chuva_amena_minutos * 60.0f);
    // and the body still pays for a long rain: the cap reaches teto_chuva
    LW_CHECK_NEAR(rain.ambient_end, mapper.teto_chuva, 1e-3);
    // Turning off the mild-region rule still reaches freezing much earlier.
    // The absolute cooling pace can change independently of that rule.
    const auto rain_without_mild_region = WalkClimate(Rain(false), 60.0f, 0.0f, before);
    LW_CHECK(rain_without_mild_region.t_congelando > 0.0f);
    LW_CHECK(rain_without_mild_region.t_congelando < mapper.chuva_amena_minutos * 60.0f);
    LW_CHECK(rain.t_congelando >= 10.0f * 60.0f);

    for (const bool snow : { false, true }) {
        const Harvest h = snow ? Snow(true) : Rain(true);
        const ClimateWalk now = WalkClimate(h, 60.0f, 0.0f, mapper);
        const ClimateWalk old = WalkClimate(h, 60.0f, 0.0f, before);
        LW_CHECK_EQ(now.t_com_frio, old.t_com_frio);
        LW_CHECK_EQ(now.t_congelando, old.t_congelando);
        LW_CHECK_EQ(now.t_hipotermia, old.t_hipotermia);
        LW_CHECK_EQ(now.body_min, old.body_min);
        LW_CHECK_EQ(now.body_end, old.body_end);
        LW_CHECK_EQ(now.wet_end, old.wet_end);
        LW_CHECK_EQ(now.ambient_end, old.ambient_end);
    }
}

// D166: how mild a region is, and the degenerate fraction.
LW_TEST(Conserto1104_RegionMildness)
{
    MapperParams p;
    LW_CHECK_NEAR(RegionMildness(0.0f, p), 1.0f, 1e-6);
    LW_CHECK_NEAR(RegionMildness(0.15f, p), 0.5f, 1e-6);
    LW_CHECK_NEAR(RegionMildness(0.30f, p), 0.0f, 1e-6);
    LW_CHECK_NEAR(RegionMildness(0.60f, p), 0.0f, 1e-6);
    LW_CHECK_NEAR(RegionMildness(std::nanf(""), p), 1.0f, 1e-6);
    p.chuva_amena_fracao = 0.0f;
    LW_CHECK_NEAR(RegionMildness(0.0f, p), 0.0f, 1e-6);
    p.chuva_amena_fracao = std::nanf("");
    LW_CHECK_NEAR(RegionMildness(0.0f, p), 0.0f, 1e-6);
}

// D166: the rain clock climbs in the rain and falls as fast out of it; a
// minutes value of 0 is the old cap at once.
LW_TEST(Conserto1104_RainClock)
{
    const ThermalParams thermal;
    MapperParams mapper;
    ActorThermalState state;
    CellTemperatureState cells;
    const Harvest wet = Rain(false);
    for (int i = 0; i < 100; ++i) {
        const Assembled a = Assemble(wet, state, cells, 3.0f, mapper, thermal);
        state = Advance(a, Tick(a.input, thermal));
    }
    LW_CHECK_NEAR(state.rain_seconds, 300.0f, 1e-3);
    const Harvest dry = Clear(false);
    for (int i = 0; i < 40; ++i) {
        const Assembled a = Assemble(dry, state, cells, 3.0f, mapper, thermal);
        state = Advance(a, Tick(a.input, thermal));
    }
    LW_CHECK_NEAR(state.rain_seconds, 180.0f, 1e-3);
    mapper.chuva_amena_minutos = 0.0f;
    const Assembled a = Assemble(wet, ActorThermalState{}, cells, 3.0f, mapper, thermal);
    LW_CHECK_NEAR(a.rain_progress, 1.0f, 1e-6);
    LW_CHECK_NEAR(a.input.wet_weight, 1.0f, 1e-6);
}

// D166: the core with wet_weight 0 feels a wet body as a dry one; 1 (the
// default) is the core of before.
LW_TEST(Conserto1104_WetWeight_InTheCore)
{
    const ThermalParams params;
    ThermalInput in;
    in.ambient_temp = -30.0f;
    in.wind_raw = 10.0f;
    in.clothing_insulation = 20.0f;
    in.wetness = 0.8f;
    in.evaporation = 0.004f;
    in.prev_body_temp = -20.0f;
    in.delta_seconds = params.tique_segundos;
    const ThermalOutput one = Tick(in, params);
    in.wet_weight = 0.0f;
    const ThermalOutput none = Tick(in, params);
    in.wetness = 0.0f;
    in.evaporation = 0.0f;
    in.wet_weight = 1.0f;
    const ThermalOutput dry = Tick(in, params);
    LW_CHECK(one.body_temp < none.body_temp);
    LW_CHECK_NEAR(none.body_temp, dry.body_temp, 1e-5);
}

// D165: the borders are the stage transitions, all of them and only them,
// and the bar marks sit where the bar draws those temperatures.
LW_TEST(Conserto1104_StageBorders_AreTheTransitions)
{
    std::vector<float> found;
    Stage last = ClassifyStage(-100.0f);
    for (int i = -1000; i <= 1000; ++i) {
        const float t = static_cast<float>(i) * 0.1f;
        const Stage now = ClassifyStage(t);
        if (now != last) {
            found.push_back(t);
            last = now;
        }
    }
    // a cold border belongs to the colder stage: the change shows one step up
    const auto borders = StageBorders();
    std::vector<float> shown;
    for (const float b : borders) {
        shown.push_back(b < 0.0f ? b + 0.1f : b);
    }
    shown.insert(shown.begin() + 4, 0.0f); // Fresco | Morno at the zero line, already drawn
    LW_CHECK_EQ(found.size(), shown.size());
    for (std::size_t i = 0; i < std::min(found.size(), shown.size()); ++i) {
        LW_CHECK_NEAR(found[i], shown[i], 1e-3);
    }
    LW_CHECK_EQ(borders.size(), std::size_t{ 8 });
    LW_CHECK(ClassifyStage(-90.0f) == Stage::Morte);
    LW_CHECK(ClassifyStage(90.0f) == Stage::Desmaio);
    LW_CHECK_NEAR(ThermalBarFraction(-100.0f), 0.0f, 1e-6);
    LW_CHECK_NEAR(ThermalBarFraction(0.0f), 0.5f, 1e-6);
    LW_CHECK_NEAR(ThermalBarFraction(-90.0f), 0.05f, 1e-6);
    LW_CHECK_NEAR(ThermalBarFraction(90.0f), 0.95f, 1e-6);
    LW_CHECK_NEAR(ThermalBarFraction(500.0f), 1.0f, 1e-6);
    LW_CHECK_NEAR(ThermalBarFraction(std::nanf("")), 0.5f, 1e-6);
}

namespace
{
    ThermalOutput StageAt(Stage s, float body)
    {
        ThermalOutput o;
        o.stage = s;
        o.body_temp = body;
        return o;
    }

    float SpeedOf(const Longwinter::Apply::Consequences& c)
    {
        Longwinter::Apply::AxisReading r;
        r.base = 100.0f;
        r.current = 100.0f;
        const Longwinter::Apply::ConsequenceParams q;
        return -Longwinter::Apply::AxisTarget(Longwinter::Apply::Axis::Speed, c, r, q) / 100.0f;
    }
}

// D163, superseded by D204: at Morte and Desmaio the run is no faster than
// the walk. Run 370, walk 80.1 (MOVT, 2026-11-04 and 2026-11-17).
LW_TEST(Conserto1104_DeathStage_Slowness)
{
    namespace A = Longwinter::Apply;
    A::ConsequenceParams q;
    auto once = [&](Stage s, float body) {
        A::ConsequenceState st;
        A::ConsequenceInput in;
        in.difficulty = Difficulty::Intermediario;
        in.health_fraction = 1.0f;
        in.delta_seconds = 3.0f;
        return A::Evaluate(StageAt(s, body), in, q, st);
    };
    const A::Consequences morte = once(Stage::Morte, -95.0f);
    const A::Consequences desmaio = once(Stage::Desmaio, 95.0f);
    LW_CHECK_NEAR(morte.thermal_slowness, 0.79f, 1e-6);
    LW_CHECK_NEAR(desmaio.thermal_slowness, 0.79f, 1e-6);
    const float run = 370.0f * (1.0f - SpeedOf(morte));
    std::printf("  MEDIDO Morte: corrida %.1f u/s, andar normal 80.1 u/s, razao %.2f\n", run, run / 80.1f);
    LW_CHECK(run <= 80.1f);
    LW_CHECK(run >= 0.9f * 80.1f);
    q.lentidao_frio_maximo = std::nanf("");
    LW_CHECK(std::isfinite(once(Stage::Morte, -95.0f).thermal_slowness));
}

// D164: at the floor, while the cold bites, health regeneration stops; and a
// bench of the saw: a regen of 0.5 %/s between 3 s ticks no longer climbs
// and gets taken back - health rests on the floor.
LW_TEST(Conserto1104_HealthFloor_NoSaw)
{
    namespace A = Longwinter::Apply;
    const A::ConsequenceParams q;
    auto eval = [&](Stage s, float body, float health) {
        A::ConsequenceState st;
        A::ConsequenceInput in;
        in.difficulty = Difficulty::Intermediario;
        in.health_fraction = health;
        in.delta_seconds = 3.0f;
        return A::Evaluate(StageAt(s, body), in, q, st);
    };
    const float floor = q.dano_frio_piso_vida;
    LW_CHECK_NEAR(eval(Stage::Hipotermia, -80.0f, floor).health_regen_penalty, 1.0f, 1e-6);
    LW_CHECK_NEAR(eval(Stage::Hipotermia, -80.0f, floor + 0.015f).health_regen_penalty, 1.0f, 1e-6);
    // D233: the cut no longer waits for the floor.
    LW_CHECK_NEAR(eval(Stage::Hipotermia, -80.0f, 0.80f).health_regen_penalty, 1.0f, 1e-6);
    LW_CHECK_NEAR(eval(Stage::Fresco, -10.0f, floor).health_regen_penalty, 0.0f, 1e-6);
    LW_CHECK_NEAR(eval(Stage::Congelando, -60.0f, floor).health_regen_penalty, 1.0f, 1e-6);

    A::Consequences c;
    c.health_regen_penalty = 1.0f;
    A::AxisReading r;
    r.base = 100.0f;
    r.current = 100.0f;
    LW_CHECK_NEAR(A::AxisTarget(A::Axis::HealRate, c, r, q), -100.0f, 1e-4);
    LW_CHECK(std::string(A::ToString(A::Axis::HealRate)) == "heal_rate");

    // the saw, before and after: regen applies between ticks unless cut
    const float regen_per_second = 0.005f;
    for (const bool cut : { false, true }) {
        float health = floor;
        float high = health;
        float low = health;
        for (int i = 0; i < 40; ++i) {
            const A::Consequences now = eval(Stage::Hipotermia, -80.0f, health);
            health -= now.health_damage;
            low = std::min(low, health);
            const float regen = cut ? regen_per_second * (1.0f - now.health_regen_penalty) : regen_per_second;
            health += regen * 3.0f;
            high = std::max(high, health);
        }
        std::printf("  MEDIDO piso da vida, %s: oscilacao %.4f da vida maxima\n", cut ? "com o corte" : "sem o corte", high - low);
        if (cut) {
            LW_CHECK_NEAR(high - low, 0.0f, 1e-6);
        } else {
            LW_CHECK(high - low > 0.01f);
        }
    }
}

// D167: the smelter is Large, like the forge.
LW_TEST(Conserto1104_Smelter_IsLarge)
{
    bool found = false;
    for (const auto& e : HeatSeed()) {
        if (e.local_form_id == 0x09C6CEu) {
            found = true;
            LW_CHECK(e.tier == HeatTier::Large);
        }
    }
    LW_CHECK(found);
}

// D162: the waking text says what happened, the hours (rounded, singular and
// plural) and the gold; death says only that.
LW_TEST(Conserto1104_FaintWakeText)
{
    namespace A = Longwinter::Apply;
    A::FaintDecision d;
    d.side = A::FaintSide::Frio;
    d.outcome = A::FaintOutcome::Roubado;
    d.hours = 3.4f;
    LW_CHECK(A::FaintWakeText(d, 120) == "You collapsed by the road. You wake robbed of 120 gold. About 3 hours have passed.");
    d.outcome = A::FaintOutcome::Aldeia;
    d.hours = 1.2f;
    LW_CHECK(A::FaintWakeText(d, 0) == "You collapsed in the cold. Someone found you and carried you to shelter. About an hour has passed.");
    d.hours = 0.3f;
    LW_CHECK(A::FaintWakeText(d, 0).ends_with(" Less than an hour has passed."));
    d.hours = std::nanf("");
    LW_CHECK(A::FaintWakeText(d, 0).ends_with(" Less than an hour has passed."));
    d.hours = 5.6f;
    LW_CHECK(A::FaintWakeText(d, 0).ends_with(" About 6 hours have passed."));
    d.outcome = A::FaintOutcome::Morte;
    LW_CHECK(A::FaintWakeText(d, 0) == "You did not wake up.");
    // every outcome starts with the message of before
    for (const auto o : { A::FaintOutcome::Aldeia, A::FaintOutcome::Seguidor, A::FaintOutcome::Roubado, A::FaintOutcome::NoLugar,
             A::FaintOutcome::Sombra, A::FaintOutcome::Agua, A::FaintOutcome::Saida, A::FaintOutcome::Dentro }) {
        d.outcome = o;
        d.hours = 2.0f;
        LW_CHECK(A::FaintWakeText(d, 7).starts_with(A::FaintMessage(d, 7)));
    }
}

LW_TEST(Rodada14_RescueMentionsFireOnlyOncePlaced)
{
    namespace A = Longwinter::Apply;
    A::FaintDecision decision;
    decision.outcome = A::FaintOutcome::Seguidor;
    decision.hours = 5.84f;
    LW_CHECK(A::FaintWakeText(decision, 0, false) ==
        "You collapsed in the cold. Your companion kept you alive. About 6 hours have passed.");
    LW_CHECK(A::FaintWakeText(decision, 0, true) ==
        "You collapsed in the cold. Your companion kept you alive by a fire. About 6 hours have passed.");
}

// D162: the timings - defaults 3 / 6 / 3, degenerate values fall back or clamp.
LW_TEST(Conserto1104_FaintTimes)
{
    namespace A = Longwinter::Apply;
    A::ConsequenceParams q;
    A::FaintTimes t = A::FaintTimesOf(q);
    LW_CHECK_NEAR(t.fall, 3.0f, 1e-6);
    LW_CHECK_NEAR(t.black, 6.0f, 1e-6);
    LW_CHECK_NEAR(t.fade_in, 3.0f, 1e-6);
    q.resgate_queda_segundos = std::nanf("");
    q.resgate_tela_preta_segundos = std::numeric_limits<float>::infinity();
    q.resgate_volta_do_preto_segundos = -2.0f;
    t = A::FaintTimesOf(q);
    LW_CHECK_NEAR(t.fall, 3.0f, 1e-6);
    LW_CHECK_NEAR(t.black, 6.0f, 1e-6);
    LW_CHECK_NEAR(t.fade_in, 0.0f, 1e-6);
    q.resgate_queda_segundos = 99.0f;
    q.resgate_tela_preta_segundos = 0.1f;
    t = A::FaintTimesOf(q);
    LW_CHECK_NEAR(t.fall, 15.0f, 1e-6);
    LW_CHECK_NEAR(t.black, 1.0f, 1e-6);
}
