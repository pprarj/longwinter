// test_mapper_body.cpp
// Fase 2, Etapa A - umidade (molhado, seco, vedacao atrasa a secagem),
// atividade, raca e forma.

#include "TestFramework.h"

#include "Mapper/Body.h"

#include <cmath>
#include <limits>

using namespace Longwinter::Mapper;
using Longwinter::Engine::Thermal::ActorForm;
using Longwinter::Engine::Thermal::PlayableRace;

LW_TEST(Mapper_Wetness_RainWets_ClearSkyDries)
{
    MapperParams params;
    WetnessEnvironment rain;
    rain.exposed_rain = true;
    const float wet = StepWetness(0.0f, 0.0f, rain, 10.0f, params);
    LW_CHECK(wet > 0.0f);

    WetnessEnvironment clear;
    const float dry = StepWetness(0.5f, 0.0f, clear, 10.0f, params);
    LW_CHECK(dry < 0.5f);
}

LW_TEST(Mapper_Wetness_Swimming_SoaksAtOnce)
{
    MapperParams params;
    WetnessEnvironment swim;
    swim.swimming = true;
    LW_CHECK_NEAR(StepWetness(0.0f, 1.0f, swim, 0.1f, params), 1.0, 1e-6);
}

// N-3: a velocidade de secagem sai da vedacao - mais vedada, seca mais
// devagar. E a vedacao tambem barra a chuva.
LW_TEST(Mapper_Wetness_SealingSlowsDrying_AndBlocksRain)
{
    MapperParams params;
    WetnessEnvironment clear;
    const float loose = StepWetness(1.0f, 0.0f, clear, 30.0f, params);
    const float sealed = StepWetness(1.0f, 1.0f, clear, 30.0f, params);
    LW_CHECK(sealed > loose); // secou menos

    WetnessEnvironment rain;
    rain.exposed_rain = true;
    const float wet_loose = StepWetness(0.0f, 0.0f, rain, 10.0f, params);
    const float wet_sealed = StepWetness(0.0f, 0.8f, rain, 10.0f, params);
    LW_CHECK(wet_sealed < wet_loose);
}

LW_TEST(Mapper_Wetness_HeatSpeedsDrying)
{
    MapperParams params;
    WetnessEnvironment cold;
    WetnessEnvironment fire;
    fire.heat_received = 40.0f;
    LW_CHECK(StepWetness(1.0f, 0.3f, fire, 10.0f, params) < StepWetness(1.0f, 0.3f, cold, 10.0f, params));
}

// Muitos tiques: a umidade fica em [0,1] e chega a seco, sem oscilar.
LW_TEST(Mapper_Wetness_ManyTicks_BoundedAndSettles)
{
    MapperParams params;
    WetnessEnvironment rain;
    rain.exposed_rain = true;
    float w = 0.0f;
    for (int i = 0; i < 200; ++i) {
        w = StepWetness(w, 0.2f, rain, 3.0f, params);
        LW_CHECK(w >= 0.0f && w <= 1.0f);
    }
    LW_CHECK_NEAR(w, 1.0, 1e-6);
    WetnessEnvironment clear;
    for (int i = 0; i < 2000; ++i) {
        w = StepWetness(w, 0.2f, clear, 3.0f, params);
        LW_CHECK(w >= 0.0f && w <= 1.0f);
    }
    LW_CHECK_NEAR(w, 0.0, 1e-6);
}

LW_TEST(Mapper_Wetness_NaN_StaysFinite)
{
    MapperParams params;
    const float nan_v = std::numeric_limits<float>::quiet_NaN();
    WetnessEnvironment env;
    env.heat_received = nan_v;
    const float w = StepWetness(nan_v, nan_v, env, nan_v, params);
    LW_CHECK(std::isfinite(w));
    LW_CHECK(w >= 0.0f && w <= 1.0f);
}

LW_TEST(Mapper_Activity_TakesStrongest_NotSum)
{
    MapperParams params;
    ActivityState idle;
    LW_CHECK_NEAR(MapActivity(idle, params), params.atividade_andar, 1e-6);

    ActivityState all;
    all.sprinting = true;
    all.running = true;
    all.in_combat = true;
    LW_CHECK_NEAR(MapActivity(all, params), params.atividade_disparar, 1e-6);
}

LW_TEST(Mapper_Race_VanillaAndVampireVariants)
{
    LW_CHECK(MapRace("NordRace") == PlayableRace::Nord);
    LW_CHECK(MapRace("NordRaceVampire") == PlayableRace::Nord);
    LW_CHECK(MapRace("HighElfRace") == PlayableRace::Altmer);
    LW_CHECK(MapRace("WoodElfRaceVampire") == PlayableRace::Bosmer);
    LW_CHECK(MapRace("DarkElfRace") == PlayableRace::Dunmer);
    LW_CHECK(MapRace("ArgonianRace") == PlayableRace::Argonian);
    LW_CHECK(MapRace("ElderRace") == PlayableRace::None);
    LW_CHECK(MapRace("") == PlayableRace::None);
}

LW_TEST(Mapper_Form_BeastRacesAndVampireKeyword)
{
    LW_CHECK(MapForm("WerewolfBeastRace", false) == ActorForm::Lobisomem);
    LW_CHECK(MapForm("DLC2WerebearBeastRace", false) == ActorForm::Lobisomem);
    LW_CHECK(MapForm("DLC1VampireBeastRace", true) == ActorForm::VampireLord);
    LW_CHECK(MapForm("NordRaceVampire", true) == ActorForm::VampiroComum);
    LW_CHECK(MapForm("NordRace", false) == ActorForm::None);
}
