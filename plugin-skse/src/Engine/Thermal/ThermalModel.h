#pragma once

// ThermalModel.h
// Longwinter - Engine/Thermal (nucleo puro)
//
// O modelo termico inteiro. Zero include de engine - nenhuma linha deste
// arquivo ou do .cpp sabe que Skyrim existe.

#include "Engine/Thermal/ThermalInput.h"
#include "Engine/Thermal/ThermalOutput.h"
#include "Engine/Thermal/ThermalParams.h"

namespace Longwinter::Engine::Thermal
{
    // Um tique do modelo. Pura: mesma entrada, mesma saida, sempre - o que
    // muda entre chamadas e o `prev_*` da entrada.
    ThermalOutput Tick(const ThermalInput& input, const ThermalParams& params);

    // Q31/Q33: exposta separada do Tick porque o volume nao participa da
    // equacao de T_corpo - so gera penalidade de saida, em paralelo.
    // `Tick` ja a chama e a inclui no ThermalOutput; exposta aqui tambem
    // para quem so precisar da penalidade (ex.: prova de vida do
    // inventario, fora do laco termico).
    VolumePenalty ComputeVolumePenalty(float volume, const ThermalParams& params);

    // Q24/Q38: soma das fontes de calor com queda por raio. Exposta para
    // teste isolado; `Tick` a usa internamente como parcela de
    // Calor_recebido.
    float HeatAtDistance(const ThermalHeatSource& source, const ThermalParams& params);
    float SumHeatSources(const ThermalHeatSources& sources, const ThermalParams& params);
    float EnvironmentalFireHeat(const ThermalInput& input, const ThermalParams& params);

    // Optional canvas only relieves the cold below neutral.
    float ApplyColdRelief(float environment, float relief);

    // Everything the body receives as heat, before the difficulty scales it:
    // the sources, hot food, hot drink, magic and the racial bonus. `Tick`
    // adds exactly this to the place; exposed so the Mapper can read the
    // same sum when a shelter changes how it is scaled.
    float HeatReceived(const ThermalInput& input, const ThermalParams& params);

    // D212: the heat the body receives that is not a fire - hot food, hot
    // drink, magic and the racial bonus. A shelter unscales exactly this
    // (the fire is never scaled).
    float NonFireHeat(const ThermalInput& input);

    // D212: what the fires add to `base_env`, the environment the world
    // gives without them (already scaled by difficulty). The fire fills the
    // gap up to teto_fogo and stops there; above the line it adds nothing,
    // and it never cools. Not scaled by difficulty. A non-positive
    // `fire_heat` passes through unchanged.
    float FireWarmth(float fire_heat, float base_env, const ThermalParams& params);

    // D212: the core's first step - the environment the target is built on.
    // (place + wind through the sealing - drying + race) * severity, then
    // the fire up to its ceiling, then (food + drink + magic) * severity.
    // `Tick` uses exactly this; exposed so the Mapper reads the same number.
    float EffectiveEnvironment(const ThermalInput& input, const ThermalParams& params);

    // D156: true when the body may not warm this tick - wet at or above the
    // line, the place colder than the cold line, and the heat sources below
    // the heat line. Food, drink, magic and race are not heat sources here.
    bool WetColdHoldsWarming(const ThermalInput& input, const ThermalParams& params);

    // D262: the place the extreme-cold rule reads - EffectiveEnvironment with
    // the wind at full strength (sealing 0) and no drying cost.
    float ExtremeColdPlace(const ThermalInput& input, const ThermalParams& params);

    // D262: how much of the extreme-cold rule holds, [0,1]: 0 out of the open
    // sky (ThermalInput::open_sky), 0 at or above
    // extremo_inicio, 1 at or below extremo_pleno, a line between.
    float ExtremeColdShare(const ThermalInput& input, const ThermalParams& params);

    // D160 (M2): what drying at `evaporation` (wetness per second, the part
    // the body pays) takes from the environment, >= 0, before the
    // difficulty. custo_secar_maximo * r / (r + custo_secar_meia), with r the
    // rate per minute (custo_secar_meia is per minute);
    // 0 for no drying, and never NaN.
    float EvaporativeCost(float evaporation, const ThermalParams& params);

    // The target the body settles at, before activity, from what the world
    // does to it (`env`, already scaled by difficulty) and what the clothing
    // does back. Clothing never ADDS heat of its own - that is what made a
    // warm coat cook the player in a room that was already comfortable:
    //
    //   env <  0 : env + min(insulation, -env)
    //              Insulation wins back at most what the cold took, and not
    //              a degree more. A fixed amount weighs more where the world
    //              is milder, so the same coat solves the cold on an easy
    //              level and only eases it on a hard one.
    //   env >= 0 : env * (1 + HeatRetention(insulation))
    //              In the heat the same coat traps it: the dressed player
    //              feels the fire MORE than the naked one.
    //
    // With env = 0 no insulation value can move the target. Both branches
    // meet at 0, so there is no step between them.
    // D336: `wet_body` cools the warm side (molhado_resfria_calor); the cold
    // side does not read it (the wet aggravation is the core's, after).
    float ClothedTarget(float env, float insulation, const ThermalParams& params, float wet_body = 0.0f);

    // D336: the share of the clothing's insulation the water takes, [0, 1]:
    // perda_por_molhado * wet_body ^ perda_molhado_curva.
    float WetInsulationLoss(float wet_body, const ThermalParams& params);

    // D310: the insulation the clothing gives after the water. Soaked
    // (wet_body = wetness * wet_weight) loses perda_por_molhado of it; in the
    // water (is_swimming) only roupa_na_agua of it is left, whatever the
    // wetness.
    float EffectiveInsulation(const ThermalInput& input, float wet_body, const ThermalParams& params);

    // How much the clothing multiplies the heat, >= 0: 0 with no clothing,
    // growing with insulation and saturating at `calor_retido_maximo`, so an
    // absurd insulation from a modded armor cannot run the heat away.
    float HeatRetention(float insulation, const ThermalParams& params);

    // Os parametros de um tique DESCANSADO. O descanso nao
    // e um termo novo da equacao - ele muda dois termos que o nucleo ja
    // calcula: a taxa de aquecer, so do lado frio (`prev_body_temp` < 0), e
    // o acumulo da divida. Nem a curva da divida nem o decaimento mudam.
    // Bonus negativo ou NaN conta 0; reducao fica em [0, 1].
    ThermalParams RestedParams(const ThermalParams& params, float prev_body_temp);
}
