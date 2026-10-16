#include "Engine/Thermal/StageTable.h"

namespace Longwinter::Engine::Thermal
{
    Stage ClassifyStage(float body_temp)
    {
        // Frio: faixas do documento, de -100 para 0. O limite EXATO
        // (-90/-70/-50/-25) pertence ao lado mais extremo - "-25 a -50"
        // le-se como (-50, -25], nao [-50, -25) - por simetria com o lado
        // quente, onde a mesma leitura sai naturalmente do `<` em cascata
        // ascendente (25.0 cai em Quente, nao em Morno).
        if (body_temp <= -90.0f) {
            return Stage::Morte;
        }
        if (body_temp <= -70.0f) {
            return Stage::Hipotermia;
        }
        if (body_temp <= -50.0f) {
            return Stage::Congelando;
        }
        if (body_temp <= -25.0f) {
            return Stage::ComFrio;
        }
        if (body_temp < 0.0f) {
            return Stage::Fresco;
        }

        // Calor: faixas do documento, de 0 para +100. Zero cai aqui
        // (Morno) - ver nota de convencao no header.
        if (body_temp < 25.0f) {
            return Stage::Morno;
        }
        if (body_temp < 50.0f) {
            return Stage::Quente;
        }
        if (body_temp < 70.0f) {
            return Stage::Superaquecido;
        }
        if (body_temp < 90.0f) {
            return Stage::Exaustao;
        }
        return Stage::Desmaio;
    }

    void ReconcileStageAcrossRelief(ThermalOutput& output, Stage stage_before_relief)
    {
        output.stage_changed = (output.stage != stage_before_relief);
        const int before = static_cast<int>(stage_before_relief);
        const int now = static_cast<int>(output.stage);
        if (now < before) {
            output.stage_direction = StageDirection::Esfriando;
        } else if (now > before) {
            output.stage_direction = StageDirection::Aquecendo;
        } else {
            output.stage_direction = StageDirection::Nenhuma;
        }
    }

    bool IsLethalStage(Stage stage, HeatRegime heat, ColdRegime cold)
    {
        if (stage == Stage::Morte) {
            return cold == ColdRegime::Letal; // D134: so Realista mata por frio
        }
        if (stage == Stage::Desmaio) {
            return heat == HeatRegime::Letal; // so o Realista mata por calor
        }
        return false;
    }
}
