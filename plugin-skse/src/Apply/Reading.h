#pragma once

// Reading.h
// Longwinter - Apply (pure)
//
// Fase 13 (D251-D255): the reading the player asks for and the messages that
// name a cause. No engine header - the runtime fills ReadingInput from what
// the tick already assembled and computed, and sends the text; this decides
// every word, so the bench holds the bands, the trend, each line and each
// cause with its lock.
//
// The reading has six lines (D252): the place and where it is going, the
// body and where it is going, the clothing on its two axes, the water in the
// clothing, the shelter and why, and the fire. Every band comes from a value
// the core already computes; the causes (D254) are read from the core's own
// terms, so a message only says what the model is doing to the body.

#include "Apply/Thermometer.h"
#include "Engine/Thermal/ThermalInput.h"
#include "Engine/Thermal/ThermalParams.h"
#include "Engine/Thermal/ThermalTypes.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace Longwinter::Apply
{
    // [Leitura] (D251, D252, D253). Every number is a parameter; where each
    // default came from is in D253.
    struct ReadingParams
    {
        int tecla = 0;                    // iTecla: DirectInput code of the reading key; 0 = no key
        int forma = 0;                    // iForma: 0 = one message box, 1 = one notification per line
        float tendencia_segundos = 30.0f; // fTendenciaSeg: the window the place trend looks back over
        float tendencia_passo = 2.0f;     // fTendenciaPasso: the change in that window that is a trend
        float aquece_leve = 15.0f;        // fAqueceLeve: insulation from which the clothes are lightly warm
        float aquece_medio = 35.0f;       // fAqueceMedio: ... warm
        float aquece_muito = 55.0f;       // fAqueceMuito: ... very warm
        float veda_pouco = 0.20f;         // fVedaPouco: sealing from which they block a little wind
        float veda_metade = 0.40f;        // fVedaMetade: ... about half
        float veda_muito = 0.60f;         // fVedaMuito: ... most of it

        bool operator==(const ReadingParams&) const = default;
    };

    // [Causas] (D254). One switch per cause, the lock shared.
    struct CauseParams
    {
        bool vento = true;                 // bVento: the wind cuts through the clothes
        bool suor = true;                  // bSuor: sweating under too many layers
        bool molhado = true;               // bMolhado: wet clothes freezing
        float intervalo_segundos = 180.0f; // fIntervaloSeg: a cause shown is not shown again for this long
        float vento_forte = 30.0f;         // fVentoForte: the raw wind at or past -this is strong
        float vedacao_baixa = 0.50f;       // fVedacaoBaixa: sealing below this lets the strong wind through
        float suor_extra = 5.0f;           // fSuorExtra: the heat the clothing traps from which it is sweat
        // What the player reads; the .ini can translate each (sVento, sSuor,
        // sMolhado), as the stage messages (D117).
        std::string texto_vento = "The wind cuts through your clothes.";
        std::string texto_suor = "You are sweating under too many layers.";
        std::string texto_molhado = "Your wet clothes are freezing on you.";

        bool operator==(const CauseParams&) const = default;
    };

    // --- The bands ---

    enum class PlaceTrend
    {
        Cooling,
        Steady,
        Warming
    };

    const char* ToString(PlaceTrend trend); // for the log

    // 0 barely, 1 lightly, 2 warm, 3 very warm.
    int WarmthBand(float insulation, const ReadingParams& params);
    // 0 lets it through, 1 a little, 2 about half, 3 most.
    int WindBand(float sealing, const ReadingParams& params);
    const char* WarmthWords(int band);
    const char* WindWords(int band);

    // 0 dry, 1 damp, 2 wet, 3 soaked - the same lines the wetness bar marks
    // and the wetness notices use ([Umidade] fNivelUmido and the two after it).
    int WetBand(float wetness, float line_damp, float line_wet, float line_soaked);
    const char* WetWords(int band);

    // The place trend: the place now against the oldest sample still inside
    // the window. A sample that is not finite is skipped; a window or a step
    // that is not positive reads as steady.
    class PlaceTrendMeter
    {
    public:
        void Push(float value, float delta_seconds, float window_seconds);
        PlaceTrend Trend(float step) const;
        std::size_t Samples() const { return samples_.size(); }
        void Clear()
        {
            samples_.clear();
            clock_ = 0.0f;
        }

    private:
        struct Sample
        {
            float at = 0.0f;
            float value = 0.0f;
        };
        std::vector<Sample> samples_;
        float clock_ = 0.0f;
    };

    // --- The reading ---

    enum class ShelterKind
    {
        Open,
        Indoors,
        Tent,
        MakeshiftTent,
        Conjured,
        ExternalColdTent
    };

    // The menu summary keeps the existing shelter contract for ordinary shelters.
    const char* ShelterStatus(ShelterKind shelter, bool sheltered);

    // What one reading reads, as plain data: the tick fills it (Runtime).
    struct ReadingInput
    {
        float place = 0.0f; // the place as the body feels it, fires in (the thermometer widget's, D217)
        PlaceTrend trend = PlaceTrend::Steady;
        float body = 0.0f;
        Engine::Thermal::Stage stage = Engine::Thermal::Stage::Morno;
        float settled_body = 0.0f; // where the body settles if this tick held (ProjectSettled)
        float insulation = 0.0f;   // the clothing as worn, perks in (ThermalInput)
        float sealing = 0.0f;
        float wetness = 0.0f;
        float wet_net = 0.0f;      // wetting minus drying this tick, per second
        bool wet_freezing = false; // wet and the place colder than the wet-cold line
        float line_damp = 0.05f;   // MapperParams nivel_umido
        float line_wet = 0.27f;    // nivel_molhado
        float line_soaked = 0.73f; // nivel_encharcado
        ShelterKind shelter = ShelterKind::Open;
        float fire_heat = 0.0f;    // the heat sources near (fires, forges), before the ceiling
        // Fase 15 (D283): game hours left on the hot food and hot drink
        // clocks (0 = none). Either running adds a seventh line.
        float hot_food_hours = 0.0f;
        float hot_drink_hours = 0.0f;
        float alcohol_hours = 0.0f;
        std::optional<int> survival_perk_points;
        std::optional<int> camping_perk_points;
        std::optional<std::array<int, 3>> adjusted_perk_levels;
    };

    // Whether a wet body counts as freezing for the reading: wet at all and
    // the place below the core's wet-cold line (molhado_frio_limiar).
    bool WetFreezing(const Engine::Thermal::ThermalInput& input, const Engine::Thermal::ThermalParams& params);

    // The six base lines, followed by active food and available perk points.
    // The body line uses the thermometer's own
    // presentation (iThermometerMode), without the [sheltered] tag - the
    // shelter has its own line.
    inline constexpr std::size_t kReadingLines = 6;
    std::vector<std::string> ReadingLines(const ReadingInput& input, const ReadingParams& params,
        const ThermometerParams& thermometer);

    // The lines as one message box text, and as one log field.
    std::string ReadingBoxText(const std::vector<std::string>& lines);
    std::string ReadingLogText(const std::vector<std::string>& lines);

    // One clothing piece as the Status page lists it.
    std::string PieceLine(const std::string& name, float insulation, float sealing, const ReadingParams& params,
        bool outer_cloak = false);

    // --- The causes ---

    enum class Cause
    {
        Vento,
        Suor,
        Molhado
    };
    inline constexpr std::size_t kCauseCount = 3;

    const char* CauseName(Cause cause); // for the log
    // What the player reads: the cause's text in the params; an empty one
    // reads as the default.
    std::string CauseText(Cause cause, const CauseParams& params);

    struct CauseFlags
    {
        bool vento = false;
        bool suor = false;
        bool molhado = false;

        bool Get(Cause cause) const;
    };

    // What the core does to the body this tick, read from its own terms:
    //   vento   - the raw wind at or past -vento_forte, the sealing below
    //             vedacao_baixa, and the clothed target cold;
    //   suor    - the environment warm, the heat the clothing traps
    //             (env x HeatRetention) at or above suor_extra, and the
    //             clothed target in Warm or hotter;
    //   molhado - the wetness that reaches the body at or above the wet line,
    //             the clothed target cold, and the heat sources below the
    //             core's wet heat line (molhado_calor_limiar).
    // A cause switched off is never true.
    CauseFlags CausesOf(const Engine::Thermal::ThermalInput& input, const Engine::Thermal::ThermalParams& thermal,
        float line_wet, const CauseParams& params);

    // One cause becoming true this tick, shown or held back.
    struct CauseEvent
    {
        Cause cause = Cause::Vento;
        bool shown = false;
        const char* reason = ""; // "new", "lock", "stage_tick"
    };

    // The lock. A cause is told when it BECOMES true, never while it stays
    // true; told again only once it went away and came back after the
    // interval. On a tick the stage message spoke (D117), a cause waits for
    // the next tick, so the two never stack.
    class CauseGate
    {
    public:
        std::vector<CauseEvent> Step(const CauseFlags& now, float delta_seconds, float interval_seconds,
            bool stage_spoke);
        void Clear() { slots_ = {}; }

    private:
        struct Slot
        {
            bool active = false;
            float since_shown = 1.0e9f;
        };
        std::array<Slot, kCauseCount> slots_{};
    };
}
