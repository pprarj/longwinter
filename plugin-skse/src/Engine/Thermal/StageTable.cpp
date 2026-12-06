#include "Engine/Thermal/StageTable.h"

namespace Longwinter::Engine::Thermal
{
    std::span<const float> StageBorders()
    {
        return kStageBorders;
    }

    float ThermalBarFraction(float body_temp)
    {
        if (!(body_temp == body_temp)) {
            return 0.5f; // NaN: the zero line
        }
        constexpr float kLeft = -100.0f; // the body's range (ThermalModel)
        constexpr float kRight = 100.0f;
        const float t = body_temp < kLeft ? kLeft : (body_temp > kRight ? kRight : body_temp);
        return (t - kLeft) / (kRight - kLeft);
    }

    Stage ClassifyStage(float body_temp)
    {
        // Frio: faixas do documento, de -100 para 0. O limite EXATO
        // (-90/-70/-50/-25) pertence ao lado mais extremo - "-25 a -50"
        // le-se como (-50, -25], nao [-50, -25) - por simetria com o lado
        // quente, onde a mesma leitura sai naturalmente do `<` em cascata
        // ascendente (25.0 cai em Quente, nao em Morno).
        if (body_temp <= kStageBorders[0]) {
            return Stage::Morte;
        }
        if (body_temp <= kStageBorders[1]) {
            return Stage::Hipotermia;
        }
        if (body_temp <= kStageBorders[2]) {
            return Stage::Congelando;
        }
        if (body_temp <= kStageBorders[3]) {
            return Stage::ComFrio;
        }
        if (body_temp < 0.0f) {
            return Stage::Fresco;
        }

        // Calor: faixas do documento, de 0 para +100. Zero cai aqui
        // (Morno) - ver nota de convencao no header.
        if (body_temp < kStageBorders[4]) {
            return Stage::Morno;
        }
        if (body_temp < kStageBorders[5]) {
            return Stage::Quente;
        }
        if (body_temp < kStageBorders[6]) {
            return Stage::Superaquecido;
        }
        if (body_temp < kStageBorders[7]) {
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
