// test_fase16.cpp
// Longwinter - Fase 16: magias de umidade e vapor, e a fila das magias
// (D286-D293).
//
// Rainward slows the wetting (D286), Steam Dry takes the water off and the
// body pays (D287), fire damage dries with a lock and a floor and never in
// the water (D288), the cooling wind holds the body next to a fire (D289),
// the temporary Resist Frost warms in the deficit the skin left (D290), the
// drink animation and the mug are on by default (D291), what MAG and TIME
// show (D292), the Camp Comfort lasts a night (D293), and the .ini keys.

#include "TestFramework.h"

#include "Engine/Thermal/ThermalModel.h"
#include "Mapper/Assemble.h"
#include "Mapper/Body.h"
#include "Mapper/Ini.h"
#include "Mapper/Magic.h"
#include "Mapper/MagicCatalog.h"
#include "Mapper/Rest.h"

#include <cstring>
#include <string>
#include <vector>

namespace
{
    namespace A = Longwinter::Apply;
    namespace E = Longwinter::Engine::Thermal;
    namespace M = Longwinter::Mapper;

    M::Harvest Cold()
    {
        M::Harvest h;
        h.cell.cell_id = 7;
        h.cell.has_region_weather = true;
        h.cell.region_snow_share = 0.8f;
        h.cell.weather_snow = true;
        h.cell.weather_wind_speed = 0.5f;
        return h;
    }

    M::Harvest Rain()
    {
        M::Harvest h;
        h.cell.cell_id = 9;
        h.cell.weather_rain = true;
        return h;
    }

    M::Harvest Hot()
    {
        M::Harvest h;
        h.cell.cell_id = 8;
        h.cell.interior = true;
        h.heat = { { M::HeatTier::Large, 40.0f }, { M::HeatTier::Large, 60.0f } };
        return h;
    }

    M::Assembled Run(const M::Harvest& h, const M::ActorThermalState& s, const M::MapperParams& m, const E::ThermalParams& t)
    {
        M::CellTemperatureState cells;
        return M::Assemble(h, s, cells, 3.0f, m, t);
    }

    const M::MagicCatalogEntry* ByKey(const char* editor_id)
    {
        for (const auto& entry : M::MagicCatalog()) {
            if (std::strcmp(entry.editor_id, editor_id) == 0) {
                return &entry;
            }
        }
        return nullptr;
    }
}

// The two new spells: one line, ids after the Fase 15, the first 12 kept.
LW_TEST(Fase16_Catalog_TwoNewSpellsAndTheOldIdsKept)
{
    LW_CHECK_EQ(M::MagicCatalog().size(), static_cast<std::size_t>(14));
    const M::MagicCatalogEntry* ward = M::FindMagicByEffect(0x92B);
    const M::MagicCatalogEntry* dry = M::FindMagicByEffect(0x92E);
    LW_CHECK(ward && ward->line == M::MagicLine::Ward && ward->tier == M::MagicTier::Aprendiz);
    LW_CHECK(dry && dry->line == M::MagicLine::Dry && dry->tier == M::MagicTier::Novato);
    LW_CHECK(ward && ward->spell_local == 0x92C && ward->tome_local == 0x92D);
    LW_CHECK(dry && dry->spell_local == 0x92F && dry->tome_local == 0x930);
    const M::MagicCatalogEntry* first = ByKey("LW_SpellSkinNovice");
    const M::MagicCatalogEntry* last = ByKey("LW_SpellShelterMaior");
    LW_CHECK(first && first->effect_local == 0x855 && first->spell_local == 0x861 && first->tome_local == 0x86D);
    LW_CHECK(last && last->effect_local == 0x860 && last->spell_local == 0x86C && last->tome_local == 0x878);
    LW_CHECK_EQ(std::string(M::ToString(M::MagicLine::Ward)), std::string("Ward"));
    LW_CHECK_EQ(std::string(M::ToString(M::MagicLine::Dry)), std::string("Dry"));
}

// D286: Rainward is a lasting line; its share only while active.
LW_TEST(Fase16_Ward_ActiveAndShare)
{
    const M::MapperParams m;
    const M::MagicCatalogEntry* ward = M::FindMagicByEffect(0x92B);
    std::vector<const M::MagicCatalogEntry*> active{ ward };
    const M::ActiveMagic on = M::ActiveMagicOf(active);
    LW_CHECK(on.ward == M::MagicTier::Aprendiz);
    LW_CHECK(on.skin == M::MagicTier::None && on.cooling == M::MagicTier::None);
    LW_CHECK_NEAR(M::WardShare(on, m), 0.75, 1e-6);
    LW_CHECK_NEAR(M::WardShare(M::ActiveMagic{}, m), 0.0, 1e-6);
    M::MapperParams wild;
    wild.magia_protecao_agua = 3.0f;
    LW_CHECK_NEAR(M::WardShare(on, wild), 1.0, 1e-6);
}

// D286: in the rain and in the snow, a quarter of the wetting; a swim
// still soaks at once.
LW_TEST(Fase16_Ward_SlowsRainSnowAndStandingWater)
{
    const M::MapperParams m;
    M::WetnessEnvironment env;
    env.exposed_rain = true;
    const M::WetnessStep bare = M::StepWetnessDetailed(0.0f, 0.0f, env, 1.0f, m);
    env.ward = 0.75f;
    const M::WetnessStep warded = M::StepWetnessDetailed(0.0f, 0.0f, env, 1.0f, m);
    LW_CHECK(bare.wetting > 0.0f);
    LW_CHECK_NEAR(warded.wetting, bare.wetting * 0.25f, 1e-6);
    LW_CHECK_NEAR(warded.ward_stopped, bare.wetting * 0.75f, 1e-6);

    M::WetnessEnvironment snow;
    snow.exposed_snow = true;
    snow.air_temp = -2.0f;
    const M::WetnessStep snow_bare = M::StepWetnessDetailed(0.0f, 0.0f, snow, 1.0f, m);
    snow.ward = 0.75f;
    const M::WetnessStep snow_warded = M::StepWetnessDetailed(0.0f, 0.0f, snow, 1.0f, m);
    LW_CHECK(snow_bare.wetting > 0.0f);
    LW_CHECK_NEAR(snow_warded.wetting, snow_bare.wetting * 0.25f, 1e-6);

    M::WetnessEnvironment wade;
    wade.water_depth_m = 0.5f;
    const float wade_bare = M::StepWetnessDetailed(0.0f, 0.0f, wade, 10.0f, m).wetness;
    wade.ward = 0.75f;
    const float wade_warded = M::StepWetnessDetailed(0.0f, 0.0f, wade, 10.0f, m).wetness;
    LW_CHECK(wade_bare > 0.0f);
    LW_CHECK(wade_warded < wade_bare);

    M::WetnessEnvironment swim;
    swim.swimming = true;
    swim.ward = 0.75f;
    LW_CHECK_NEAR(M::StepWetnessDetailed(0.0f, 0.0f, swim, 1.0f, m).wetness, 1.0, 1e-6);
}

// D286: the Assemble wires the ward: the same rain wets less with it.
LW_TEST(Fase16_Ward_ThroughTheAssemble)
{
    const M::MapperParams m;
    const E::ThermalParams t;
    M::Harvest h = Rain();
    const M::Assembled bare = Run(h, {}, m, t);
    h.magic.ward = M::MagicTier::Aprendiz;
    const M::Assembled warded = Run(h, {}, m, t);
    LW_CHECK(bare.input.wetness > 0.0f);
    LW_CHECK(warded.input.wetness < bare.input.wetness);
}

// D287: Steam Dry takes all the water and the body pays per full soak;
// refused in the water and with nothing to dry.
LW_TEST(Fase16_SteamDry_RemovesAndCosts)
{
    const M::MapperParams m;
    const M::SteamDryResult soaked = M::SteamDry(5.0f, 0.6f, false, m);
    LW_CHECK(soaked.refused == nullptr);
    LW_CHECK_NEAR(soaked.wetness, 0.0, 1e-6);
    LW_CHECK_NEAR(soaked.removed, 0.6, 1e-6);
    LW_CHECK_NEAR(soaked.cost, 0.6 * 15.0, 1e-4);
    LW_CHECK_NEAR(soaked.body_temp, 5.0 - 9.0, 1e-4);
    // In the cold the price is the same degrees - colder, never warmer.
    const M::SteamDryResult cold = M::SteamDry(-30.0f, 1.0f, false, m);
    LW_CHECK_NEAR(cold.body_temp, -45.0, 1e-4);

    const M::SteamDryResult dry = M::SteamDry(5.0f, 0.0f, false, m);
    LW_CHECK(dry.refused && std::string(dry.refused) == "dry");
    LW_CHECK_NEAR(dry.body_temp, 5.0, 1e-6);
    const M::SteamDryResult water = M::SteamDry(5.0f, 0.9f, true, m);
    LW_CHECK(water.refused && std::string(water.refused) == "water");
    LW_CHECK_NEAR(water.wetness, 0.9, 1e-6);
    LW_CHECK_NEAR(water.body_temp, 5.0, 1e-6);
    LW_CHECK(std::string(M::SteamDryText(soaked)) != std::string(M::SteamDryText(dry)));
    LW_CHECK(std::string(M::SteamDryText(water)) != std::string(M::SteamDryText(dry)));
}

// D288: a fire hit dries a share, the lock holds the next, never in the
// water, never below the floor; 0 turns it off.
LW_TEST(Fase16_FireDry_LockFloorAndWater)
{
    M::MapperParams m;
    const M::FireDryResult first = M::FireDry(0.8f, false, 1.0e9f, m);
    LW_CHECK(first.counted && !first.held);
    LW_CHECK_NEAR(first.removed, 0.35, 1e-6);
    LW_CHECK_NEAR(first.wetness, 0.45, 1e-6);
    const M::FireDryResult held = M::FireDry(0.45f, false, 2.0f, m);
    LW_CHECK(held.held && !held.counted);
    LW_CHECK_NEAR(held.wetness, 0.45, 1e-6);
    const M::FireDryResult after = M::FireDry(0.45f, false, 4.0f, m);
    LW_CHECK(after.counted);
    LW_CHECK_NEAR(after.wetness, 0.10, 1e-6);
    const M::FireDryResult wet = M::FireDry(0.8f, true, 1.0e9f, m);
    LW_CHECK(wet.in_water && !wet.counted);
    LW_CHECK_NEAR(wet.wetness, 0.8, 1e-6);

    m.fogo_seca_piso = 0.3f;
    const M::FireDryResult floor = M::FireDry(0.4f, false, 10.0f, m);
    LW_CHECK_NEAR(floor.wetness, 0.3, 1e-6);
    const M::FireDryResult under = M::FireDry(0.2f, false, 10.0f, m);
    LW_CHECK(under.counted);
    LW_CHECK_NEAR(under.removed, 0.0, 1e-6);
    LW_CHECK_NEAR(under.wetness, 0.2, 1e-6);

    m.fogo_seca = 0.0f;
    const M::FireDryResult off = M::FireDry(0.8f, false, 10.0f, m);
    LW_CHECK(!off.counted && !off.held);
    LW_CHECK_NEAR(off.wetness, 0.8, 1e-6);
}

// D289: next to a forge with the cooling wind, the body does not rise;
// never past the zero of the environment; off, the old numbers.
LW_TEST(Fase16_CoolingHold_BodyDoesNotRiseNearFire)
{
    M::MapperParams m;
    m.magia_vento_segura_fracao.aprendiz = 1.0f; // D338: the full hold of D289, measured here on the Apprentice
    const E::ThermalParams t;
    M::Harvest h = Hot();
    h.magic.cooling = M::MagicTier::Aprendiz;
    M::ActorThermalState s;
    s.body_temp = 10.0f;
    M::MapperParams off = m;
    off.magia_vento_segura = false;
    const M::Assembled before = Run(h, s, off, t);
    LW_CHECK_NEAR(before.magic.hold, 0.0, 1e-6);
    LW_CHECK(E::Tick(before.input, t).body_temp > 10.0f); // the defect of 11-16: it kept rising
    const M::Assembled held = Run(h, s, m, t);
    LW_CHECK(held.magic.hold > 0.0f);
    LW_CHECK(E::Tick(held.input, t).body_temp <= 10.0f + 1e-3f);
    LW_CHECK(E::EffectiveEnvironment(held.input, t) >= -1e-3f);
    LW_CHECK_NEAR(held.input.magic_bonus, before.input.magic_bonus - held.magic.hold, 1e-4);

    // A cold body warming toward neutral is not held.
    s.body_temp = -20.0f;
    const M::Assembled cold_body = Run(h, s, m, t);
    LW_CHECK(E::Tick(cold_body.input, t).body_temp <= 0.0f + 1e-3f || cold_body.magic.hold == 0.0f);
    // In the cold the wind does nothing at all.
    M::Harvest c = Cold();
    c.magic.cooling = M::MagicTier::Adepto;
    LW_CHECK_NEAR(Run(c, {}, m, t).magic.hold, 0.0, 1e-6);
    // No wind, no hold.
    M::Harvest plain = Hot();
    LW_CHECK_NEAR(Run(plain, s, m, t).magic.hold, 0.0, 1e-6);
}

// D290: Resist Frost degrees, capped, never negative; through the
// Assemble it fills the deficit the skin left, and nothing when warm.
LW_TEST(Fase16_ResistFrost_FillsTheDeficitLeft)
{
    const M::MapperParams m;
    const E::ThermalParams t;
    LW_CHECK_NEAR(M::ResistFrostDegrees(50.0f, m), 20.0, 1e-5);
    LW_CHECK_NEAR(M::ResistFrostDegrees(100.0f, m), 34.0, 1e-5); // capped at 85%
    LW_CHECK_NEAR(M::ResistFrostDegrees(-30.0f, m), 0.0, 1e-6);
    M::Harvest h = Cold();
    const M::Assembled bare = Run(h, {}, m, t);
    h.magic.resist_frost = 50.0f;
    const M::Assembled resist = Run(h, {}, m, t);
    LW_CHECK(resist.magic.resist > 0.0f);
    LW_CHECK(resist.magic.resist <= 20.0f + 1e-4f);
    LW_CHECK(E::EffectiveEnvironment(resist.input, t) > E::EffectiveEnvironment(bare.input, t));
    LW_CHECK(E::EffectiveEnvironment(resist.input, t) <= 1e-3f);
    h.magic.skin = M::MagicTier::Adepto;
    const M::Assembled both = Run(h, {}, m, t);
    LW_CHECK(E::EffectiveEnvironment(both.input, t) <= 1e-3f);
    M::Harvest w = Hot();
    w.magic.resist_frost = 50.0f;
    LW_CHECK_NEAR(Run(w, {}, m, t).magic.resist, 0.0, 1e-6);
}

// D292: what the menu shows - the .ini number in MAG, the shelter hours
// in TIME, the instants without TIME.
LW_TEST(Fase16_Shown_MagAndTime)
{
    const M::MapperParams m;
    const auto shown = [&](const char* key, float ts) { return M::ShownValuesOf(*ByKey(key), m, ts); };
    LW_CHECK_NEAR(shown("LW_SpellSkinNovice", 20.0f).magnitude, 10.0, 1e-6);
    LW_CHECK_EQ(shown("LW_SpellSkinNovice", 20.0f).duration, -1);
    LW_CHECK_NEAR(shown("LW_SpellWindAdept", 20.0f).magnitude, 30.0, 1e-6);
    LW_CHECK_NEAR(shown("LW_SpellSootheApprentice", 20.0f).magnitude, 25.0, 1e-6);
    LW_CHECK_EQ(shown("LW_SpellSootheApprentice", 20.0f).duration, -1);
    LW_CHECK_NEAR(shown("LW_SpellDrink", 20.0f).magnitude, 20.0, 1e-6);
    LW_CHECK_NEAR(shown("LW_SpellWard", 20.0f).magnitude, 75.0, 1e-6);
    LW_CHECK_NEAR(shown("LW_SpellDry", 20.0f).magnitude, 15.0, 1e-6);
    LW_CHECK(shown("LW_SpellShelterMenor", 20.0f).magnitude < 0.0f);
    LW_CHECK_EQ(shown("LW_SpellShelterMenor", 20.0f).duration, 360);
    LW_CHECK_EQ(shown("LW_SpellShelterMaior", 20.0f).duration, 1440);
    LW_CHECK_EQ(shown("LW_SpellShelterMaior", 10.0f).duration, 2880);
    LW_CHECK_EQ(shown("LW_SpellShelterMaior", 0.0f).duration, 1440); // bad scale reads as 20
}

// D291, D293: the defaults.
LW_TEST(Fase16_Defaults_DrinkMugAndCampComfort)
{
    const A::VisualParams v;
    LW_CHECK(v.beber_ligado);
    LW_CHECK(v.beber_caneca);
    LW_CHECK(v.beber_objeto.plugin == "Skyrim.esm" && v.beber_objeto.local_id == 0x0D36C8);
    const M::MapperParams m;
    // A full camp, 20 points: 8 game hours, 1440 real seconds at scale 20.
    LW_CHECK_NEAR(M::RestCapSeconds(20.0f, m, 20.0f) * 20.0f, 8.0f * 3600.0f, 0.5);
    LW_CHECK(m.magia_vento_segura);
}

LW_TEST(Fase16_Ini_Keys)
{
    const auto ini = M::Ini::Parse(
        "[Magia]\nfProtecaoAgua = 0.5\nfSecarCusto = 10\nbVentoSegura = 0\nfResistFrioGraus = 30\nfResistFrioTeto = 70\n"
        "[Umidade]\nfFogoSeca = 0.2\nfFogoSecaPiso = 0.1\nfFogoSecaTrava = 6\n"
        "[Acampamento]\nfSegundosPorPontoConforto = 900\n"
        "[Visual]\nbBeber = 0\nbBeberCaneca = 0\nfBeberCanecaSeg = 5\nsBeberObjeto = Skyrim.esm|0D36C9\n");
    M::MapperParams mapper;
    E::ThermalParams thermal;
    A::ConsequenceParams consequences;
    M::DebugFlags debug;
    A::VisualParams visual;
    const auto result = M::ApplyIni(ini, mapper, thermal, consequences, debug, visual);
    LW_CHECK_EQ(result.rejected, 0);
    LW_CHECK_NEAR(mapper.magia_protecao_agua, 0.5, 1e-6);
    LW_CHECK_NEAR(mapper.magia_secar_custo, 10.0, 1e-6);
    LW_CHECK(!mapper.magia_vento_segura);
    LW_CHECK_NEAR(mapper.magia_resist_frio_graus, 30.0, 1e-6);
    LW_CHECK_NEAR(mapper.magia_resist_frio_teto, 70.0, 1e-6);
    LW_CHECK_NEAR(mapper.fogo_seca, 0.2, 1e-6);
    LW_CHECK_NEAR(mapper.fogo_seca_piso, 0.1, 1e-6);
    LW_CHECK_NEAR(mapper.fogo_seca_trava, 6.0, 1e-6);
    LW_CHECK_NEAR(mapper.segundos_por_ponto_de_conforto, 900.0, 1e-6);
    LW_CHECK(!visual.beber_ligado);
    LW_CHECK(!visual.beber_caneca);
    LW_CHECK_NEAR(visual.beber_caneca_segundos, 5.0, 1e-6);
    LW_CHECK_EQ(visual.beber_objeto.local_id, static_cast<std::uint32_t>(0x0D36C9));
}
