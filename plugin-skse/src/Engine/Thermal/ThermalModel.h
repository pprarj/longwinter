#pragma once

// ThermalModel.h
// Longwinter - Engine/Thermal (nucleo puro)
//
// O modelo termico inteiro, exatamente como o documento da Fase 1 decidiu
// (_Steward\Projetos\Longwinter\Fase-1-modelo-termico-puro.md). Zero
// include de engine - nenhuma linha deste arquivo ou do .cpp sabe que
// Skyrim existe.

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
    float SumHeatSources(const ThermalHeatSources& sources, const ThermalParams& params);

    // Fase 3b (D054): os parametros de um tique DESCANSADO. O descanso nao
    // e um termo novo da equacao - ele muda dois termos que o nucleo ja
    // calcula: a taxa de aquecer, so do lado frio (`prev_body_temp` < 0), e
    // o acumulo da divida. Nem a curva da divida nem o decaimento mudam.
    // Bonus negativo ou NaN conta 0; reducao fica em [0, 1].
    ThermalParams RestedParams(const ThermalParams& params, float prev_body_temp);
}
