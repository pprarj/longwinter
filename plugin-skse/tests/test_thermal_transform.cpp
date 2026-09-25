// test_thermal_transform.cpp
// Q40 - a transformacao (lobisomem, vampiro comum, Vampire Lord) CESSA a
// progressao da hipotermia sem curar: o estagio congela onde esta e volta
// a andar ao destransformar. Ver o registro de decisoes desta fase para a
// leitura escolhida (pausa total do tique).

#include "TestFramework.h"

#include "Engine/Thermal/ThermalModel.h"

using namespace Longwinter::Engine::Thermal;

namespace
{
    void CheckFormPausesProgression(ActorForm form)
    {
        ThermalParams params;
        ThermalInput input;
        input.actor_form = form;
        input.prev_body_temp = -60.0f; // Congelando
        input.ambient_temp = -100.0f;  // puxaria forte para Hipotermia/Morte se nao estivesse pausado
        input.prev_exposure_debt = 3.0f;
        input.prev_frostbite_marker = false;
        input.delta_seconds = 3.0f * 1000.0f; // tempo de sobra, se nao pausasse cruzaria varios estagios

        const ThermalOutput out = Tick(input, params);

        LW_CHECK_NEAR(out.body_temp, input.prev_body_temp, 0.0001);
        LW_CHECK(out.stage == Stage::Congelando); // "o estagio congela onde esta"
        LW_CHECK(!out.stage_changed);
        LW_CHECK_NEAR(out.exposure_debt, input.prev_exposure_debt, 0.0001);
        LW_CHECK(!out.frostbite_marker); // nao pode nascer um marcador novo em estado pausado
    }
}

LW_TEST(Transform_Lobisomem_PausesProgression)
{
    CheckFormPausesProgression(ActorForm::Lobisomem);
}

LW_TEST(Transform_VampiroComum_PausesProgression)
{
    CheckFormPausesProgression(ActorForm::VampiroComum);
}

LW_TEST(Transform_VampireLord_PausesProgression)
{
    CheckFormPausesProgression(ActorForm::VampireLord);
}

// "Sem curar": a pausa nao MELHORA o estagio - so impede que piore. Um
// marcador de congelamento ja aceso antes da transformacao continua aceso.
LW_TEST(Transform_DoesNotCureExistingFrostbiteMarker)
{
    ThermalParams params;
    ThermalInput input;
    input.actor_form = ActorForm::Lobisomem;
    input.prev_body_temp = -75.0f; // Hipotermia
    input.prev_frostbite_marker = true;
    input.ambient_temp = 50.0f; // tentaria aquecer, se nao estivesse pausado

    const ThermalOutput out = Tick(input, params);

    LW_CHECK_NEAR(out.body_temp, input.prev_body_temp, 0.0001);
    LW_CHECK(out.frostbite_marker);
}

// De volta a forma normal (None), a progressao volta a andar.
LW_TEST(Transform_Reverting_ResumesProgression)
{
    ThermalParams params;
    ThermalInput input;
    input.actor_form = ActorForm::None;
    input.prev_body_temp = -60.0f;
    input.ambient_temp = -100.0f;
    input.delta_seconds = 3.0f * 1000.0f;

    const ThermalOutput out = Tick(input, params);

    LW_CHECK(out.body_temp != input.prev_body_temp);
}
