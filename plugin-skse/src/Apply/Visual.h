#pragma once

// Visual.h
// Longwinter - Apply (pure)
//
// What the player SEES of the thermal state, decided as plain data: which
// message a stage change shows, whether it is held back, which screen tint
// and how strong, and when the camera shakes. No engine header - the runtime
// (Runtime/Visual) does the drawing; this only says what to draw, which is
// what lets every rule here run on the bench.
//
// Every runtime effect sits behind its own switch in the [Visual] section of
// the .ini, and every switch is born OFF: an effect that never ran in game
// does not run by default.

#include "Apply/Intro.h"
#include "Apply/Markers.h"
#include "Apply/Reading.h"
#include "Apply/Thermometer.h"
#include "Engine/Thermal/ThermalTypes.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Longwinter::Apply
{
    inline constexpr float kHeatGestureIntervalDefault = 30.0f;
    inline constexpr float kHeatGestureIntervalMin = 10.0f;
    inline constexpr float kHeatGestureIntervalMax = 120.0f;

    // A form named by plugin and local id, the way the .ini writes it:
    // "Skyrim.esm|0B79F8". The runtime resolves it after the data loads.
    struct FormRef
    {
        std::string plugin;
        std::uint32_t local_id = 0;

        bool operator==(const FormRef&) const = default;
    };

    // "Plugin.ext|HEX" -> FormRef. The id is hex without prefix (0x also
    // accepted) and must fit in 24 bits - a light plugin uses 12 of them,
    // and the load order index is never part of it. Anything else: nullopt.
    std::optional<FormRef> ParseFormRef(std::string_view text);

    enum class VisualSide
    {
        None,
        Cold,
        Hot
    };

    const char* ToString(VisualSide side);

    // Moving AWAY from comfort (colder on the cold side, hotter on the hot
    // side) or back TOWARD it. The stage enum runs cold to hot, so the same
    // engine direction means worse on one side and better on the other.
    enum class MessageTrend
    {
        Worse,
        Better
    };

    const char* ToString(MessageTrend trend);

    constexpr std::size_t kStageCount = 10;

    using MessageTable = std::array<std::array<std::string, 2>, kStageCount>;

    // The built-in text of every stage and trend.
    MessageTable DefaultMessages();

    struct VisualParams
    {
        // --- The stage message (the HUD notification, top left) ---
        // Core HUD (D116/D142): sempre ligado por padrao. O jogador desliga
        // descomentando bMensagem=0 no .ini se quiser. Termometro (D142) continua
        // opcional em [Thermometer] bThermometerEnabled=0.
        bool mensagem_ligada = true;
        // Color markup around the text: blue on the cold side, orange on the
        // hot. The notification field is said to take HTML font tags; nobody
        // in this project has seen it render, so it is a switch of its own -
        // if the tags show up raw, turn it off and the text stays.
        bool mensagem_cor = false;
        // A message for a stage shown less than this many real seconds ago
        // is not shown again. The body moves slowly, but a target that swings
        // across a stage edge (in and out of a fire's reach) swings the stage
        // with it. 30 s: time to read, and short enough not to silence a
        // real change.
        float mensagem_intervalo_segundos = 30.0f;
        // Text per stage and trend, indexed by Stage then MessageTrend
        // (Worse, Better). Starts as the built-in text; the .ini overrides
        // it, which is how a player translates them without touching a
        // plugin.
        MessageTable mensagem_texto = DefaultMessages();

        // --- The screen tint (an image space modifier held while the stage
        // lasts) ---
        // Core HUD (D116): sempre ligado por padrao.
        bool tela_ligada = true;
        // Strength of the tint in the three deep stages of each side:
        // Freezing/Overheated, Hypothermia/Exhaustion, Death/Fainting.
        float tela_forca_1 = 0.33f;
        float tela_forca_2 = 0.66f;
        float tela_forca_3 = 1.0f;
        // Both are static modifiers from the base game (not animated, one
        // second long - the shape that stays until it is stopped).
        FormRef tela_frio{ "Skyrim.esm", 0x0B79F8 };  // MAGBlizzardHazardImod, pale blue
        FormRef tela_calor{ "Skyrim.esm", 0x0B3466 }; // BFXFireImod, warm orange

        // --- The camera shake, in the two deepest stages of each side ---
        // Core HUD (D116): sempre ligado por padrao.
        bool tremor_ligado = true;
        float tremor_forca = 0.2f;
        float tremor_duracao_segundos = 1.5f;
        float tremor_intervalo_segundos = 15.0f;

        // --- D266: a sound of ice with the cold tint ---
        // Each time the cold tint changes into level som_gelo_nivel or deeper
        // (2 = Hypothermia, 3 = Death), one base-game sound plays, beside the
        // shake. Once per change, never in a loop.
        bool som_gelo_ligado = true;
        int som_gelo_nivel = 2;
        float som_gelo_volume = 0.8f;
        FormRef som_gelo{ "Skyrim.esm", 0x03E5CC }; // MAGFrostBiteImpactSD

        // --- The fade when you faint from heat ---
        // Core HUD (D116): sempre ligado por padrao.
        bool desmaio_fade = true;
        FormRef desmaio_imod{ "Skyrim.esm", 0x0F756D }; // FadeToBlackImod, 3 s, animated

        // --- The drinking animation on the cold drink ---
        // D291 (Fase 16): on by default - the cold drink is a drink, and the
        // Chilled Draught raises the ethereal mug.
        bool beber_ligado = true;
        FormRef beber_idle{ "Skyrim.esm", 0x0D33B0 }; // IdleDrinkPotion
        // D291 (Fase 16): the Chilled Draught raises the ethereal mug. The
        // drink idle loads the vanilla animation object AnimObjectDrinkPotion;
        // its model is swapped to the mug for the drink and put back after
        // beber_caneca_segundos, so a potion drunk later is a bottle again.
        bool beber_caneca = true;
        float beber_caneca_segundos = 8.0f;
        FormRef beber_objeto{ "Skyrim.esm", 0x0D36C8 }; // AnimObjectDrinkPotion
        // D311: the drink idle over hands still holding the spell left the
        // graph stuck (no attack, no sheathe). The hands go down first - at
        // most beber_guardar_segundos of waiting - and the idle is let go with
        // IdleStop after beber_idle_segundos. Conserto rodada 10 C (D345):
        // 5.7, the length of the vanilla clip (idledrinkpotion.hkx, 5.67 s,
        // read in its header); at 1.95 the stop cut the clip at a third, and
        // the mug of the drink never showed.
        float beber_guardar_segundos = 3.0f;
        float beber_idle_segundos = 5.7f;

        // --- The cold sign on the body (D209): a base-game idle that reads
        // as cold, played in Cold or colder, or wet in a place below zero,
        // out of combat. IdleWarmArms: the arms rubbed against the cold, the
        // one the base game itself gives the pilgrims on the cold steps.
        // D221: the idle holds the body while it plays, so it waits for a
        // body that is safe to hold: still for a moment, hands empty, no
        // fight now or a moment ago, no enemy near. 120 s between signs (was
        // 45): a sign now and then, not a routine.
        bool sinal_frio_ligado = true;
        bool sinal_calor_ligado = false;
        bool sinal_calor_movimento_ligado = false;
        float sinal_calor_intervalo_segundos = kHeatGestureIntervalDefault;
        float sinal_frio_intervalo_segundos = 120.0f;
        float sinal_frio_depois_luta_segundos = 30.0f; // fSinalFrioDepoisLutaSeg
        float sinal_frio_perigo_metros = 30.0f;        // fSinalFrioPerigoMetros: a living enemy this close holds it
        float sinal_frio_parado_segundos = 3.0f;       // fSinalFrioParadoSeg: still this long before it plays
        float sinal_frio_maos_parado_segundos = 6.0f;
        // D227: the stillness above is real time, frame by frame, and none
        // of it plays within this many seconds of a cell change, a load or a
        // menu that covered the world: the first steps through a door are
        // the player's. 10 s: a door, a look around, a step - the sign
        // waits past that.
        float sinal_frio_carencia_segundos = 10.0f;    // fSinalFrioCarenciaSeg
        // D227: for this long after the idle is taken, a try to walk breaks
        // it and the player walks. Longer than the idle itself.
        float sinal_frio_gesto_segundos = 15.0f;       // fSinalFrioGestoSeg
        FormRef sinal_frio_idle{ "Skyrim.esm", 0x019793 }; // IdleWarmArms
        // Conserto rodada 9 A (D306): by a heat source, the hands warmed over
        // it instead (IdleWarmHandsStanding, read on Skyrim.esm: the same
        // two conditions as IdleWarmArms, no torch and no shield out).
        FormRef sinal_frio_idle_fogo{ "Skyrim.esm", 0x0E8642 }; // sSinalFrioIdleFogo

        // --- The temperature bar (D131 route A, D132, D144) ---
        // Drawn by the DLL over the frame. Off: the Present hook is never
        // installed - the way out for a conflict with a render mod.
        bool barra_ligada = true;

        // D170: the stage's display-only effect in Active Effects - its name
        // and what it is doing now. Applies nothing; the ledger bites.
        bool efeito_estagio_ligado = true;

        // --- The optional thermometer (D142 B, D147), section [Thermometer] ---
        ThermometerParams termometro;

        // --- The marker effects (D220), read by other mods ---
        MarkerParams marcadores;

        // --- Fase 13: the reading ([Leitura], D251-D253) and the causes ([Causas], D254) ---
        ReadingParams leitura;
        CauseParams causas;

        // --- Fase 18: the first run ([Inicio], D317-D323) ---
        IntroParams inicio;

        bool operator==(const VisualParams&) const = default;
    };

    // The .ini key of each message: "sMensagem<Stage><Worse|Better>", with
    // the stage in its ASCII name (Morte, Hipotermia, ... Desmaio).
    std::string MessageKey(Engine::Thermal::Stage stage, MessageTrend trend);

    // The trend of entering `stage` while the engine moved in `direction`.
    // Nenhuma (no move) reads as Worse; the caller only asks on a change.
    MessageTrend TrendOf(Engine::Thermal::Stage stage, Engine::Thermal::StageDirection direction);

    VisualSide SideOf(Engine::Thermal::Stage stage);

    // The built-in text. Death can only be entered getting colder and
    // Fainting only getting hotter, so their Better text is the Worse one.
    std::string_view DefaultMessage(Engine::Thermal::Stage stage, MessageTrend trend);

    // The text to show - the table's, or the built-in if the table's is
    // empty - wrapped in the side's color when the color switch is on.
    std::string MessageText(Engine::Thermal::Stage stage, MessageTrend trend, const VisualParams& params);

    // The oscillation lock: one clock, one "last shown" per stage.
    class MessageGate
    {
    public:
        enum class Verdict
        {
            Show,
            Held // same stage shown less than the interval ago
        };

        // `now` in real seconds on the caller's clock. A Show is recorded.
        Verdict Decide(Engine::Thermal::Stage stage, double now, float interval_seconds);

        void Clear();

    private:
        std::array<std::optional<double>, kStageCount> _last{};
    };

    const char* ToString(MessageGate::Verdict verdict);

    // The tint the stage asks for. Level 0 = none; 1-3 = the three deep
    // stages of the side, shallow to deep.
    struct ScreenTarget
    {
        VisualSide side = VisualSide::None;
        int level = 0;
        float strength = 0.0f;

        bool operator==(const ScreenTarget&) const = default;
    };

    ScreenTarget ScreenFor(Engine::Thermal::Stage stage, const VisualParams& params);

    // Hypothermia and Death only (D218: the heat keeps its tint, no shake).
    bool ShakesIn(Engine::Thermal::Stage stage);

    // D266: true when the tint going from `before` to `after` plays the ice
    // sound - on, a change, to the cold side, at som_gelo_nivel or deeper.
    bool IceSoundOn(const ScreenTarget& before, const ScreenTarget& after, const VisualParams& params);

    // The shake cadence: fires on entering a shaking stage, then once every
    // interval while it lasts; leaving resets it.
    class ShakeTimer
    {
    public:
        // `elapsed` in real seconds since the last call.
        bool Advance(bool active, float elapsed, float interval_seconds);

        void Clear();

    private:
        bool _active = false;
        float _since = 0.0f;
    };

    // --- The cold sign (D209) ---

    struct ColdSignInput
    {
        Engine::Thermal::Stage stage = Engine::Thermal::Stage::Morno;
        float wetness = 0.0f;       // 0..1, the clothing's water
        float wet_level = 0.27f;    // from here the clothing is "wet" (Mapper nivel_molhado)
        float place_ambient = 0.0f; // the place the body feels (D206), abstract scale, 0 = neutral
        bool in_combat = false;
        // D221: real seconds since the body was last in combat (large when
        // it never was), and whether a living enemy is within
        // sinal_frio_perigo_metros.
        float since_combat_seconds = 1.0e9f;
        bool enemy_near = false;
        // D306: a heat source (fire, forge) within its reach of the body.
        bool near_heat = false;
    };

    enum class ColdSignReason
    {
        None,   // not cold enough, or dry above zero
        Off,    // [Visual] bSinalFrio = 0
        Combat, // cold, but fighting or just out of a fight: the sign waits
        Danger, // cold, but a living enemy is near (D221)
        Stage,  // Cold or colder
        Wet,    // wet in a place below zero
        Fire    // standing by a real fire
    };

    const char* ToString(ColdSignReason reason);

    // Why the sign is (Stage, Wet) or is not (None, Off, Combat, Danger)
    // wanted now.
    ColdSignReason ColdSignWanted(const ColdSignInput& in, const VisualParams& params);
    ColdSignReason WarmHandsWanted(const ColdSignInput& in, const VisualParams& params);

    // D221, D227: the body has stood still long enough for the idle to take
    // it (`still_seconds`), and the world has run without a cell change, a
    // load or a covering menu for the grace (`calm_seconds`).
    inline bool ColdSignSettled(float still_seconds, float calm_seconds, const VisualParams& params)
    {
        return still_seconds >= params.sinal_frio_parado_segundos && calm_seconds >= params.sinal_frio_carencia_segundos;
    }

    // D227: a frame further apart than this from the last one is not
    // continuous time - a load, a pause or a hitch sat between them - and
    // counts as an interruption.
    inline constexpr float kColdSignFrameGapSeconds = 0.5f;

    // D227: the quiet the cold sign waits for, counted on frames and real
    // time (it used to be one sample per 3 s tick, and a tick that held a
    // door's load read as "still for 3 s").
    class ColdSignQuiet
    {
    public:
        // One frame of the world running. `real_dt`: real seconds since the
        // last frame. `moving`: walking, or the move keys held.
        // `interrupted`: a cell change or a menu over the world this frame.
        void Frame(float real_dt, bool moving, bool interrupted);

        // A load or a reset: both counts start over.
        void Interrupt();

        float Still() const { return _still; }
        float Calm() const { return _calm; }

    private:
        float _still = 0.0f;
        float _calm = 0.0f;
    };

    // D227: the move keys are held (the stick or WASD past a small dead zone).
    bool MoveIntent(float x, float y);

    // D311: how the drink plays. Hands down: the idle now. Hands out (a weapon
    // or a spell) out of a fight: put them away, then the idle. Hands out in
    // a fight: no idle - the drink still works, the fight keeps the hands.
    enum class DrinkPlan
    {
        Play,
        SheatheFirst,
        Skip
    };
    DrinkPlan PlanDrink(bool hands_out, bool in_combat);
    const char* ToString(DrinkPlan plan);

    // D227: the gesture, once taken, breaks on the first try to walk within
    // `window_seconds`; after that the window closes on its own.
    class ColdSignGesture
    {
    public:
        void Started();

        // True once: the frame the player asks to move while the window is
        // open. The window closes either way.
        bool Frame(float real_dt, bool wants_to_move, float window_seconds);

        bool Armed() const { return _armed; }
        void Clear();

    private:
        bool _armed = false;
        float _age = 0.0f;
    };

    inline bool ColdSignFires(ColdSignReason reason)
    {
        return reason == ColdSignReason::Stage || reason == ColdSignReason::Wet || reason == ColdSignReason::Fire;
    }

    // D306: the sign that fires by a heat source is the warming of the hands
    // (sinal_frio_idle_fogo); anywhere else, the arms. Only the idle changes:
    // the cadence, the stillness, the grace and the step that breaks it are
    // the D227 ones.
    inline bool ColdSignAtFire(const ColdSignInput& in, ColdSignReason reason)
    {
        return ColdSignFires(reason) && in.near_heat;
    }

    // The sign's cadence: due on entering the cold, then once every interval
    // after the last one that PLAYED. A due sign the runtime could not play
    // (walking, sitting, weapon out) stays due and is tried again on the
    // next tick; leaving the cold forgets it.
    class ColdSignTimer
    {
    public:
        // `elapsed` in real seconds since the last call. True = try now.
        bool Advance(bool wanted, float elapsed, float interval_seconds);

        // The idle was taken: the interval starts over.
        void Played();

        void Clear();

    private:
        bool _active = false;
        bool _due = false;
        float _since = 0.0f;
    };

    class WarmHandsRest
    {
    public:
        void Observe(bool moved, bool new_context);
        bool Due(float still_seconds, const VisualParams& params) const;
        bool Used() const { return _used; }
        void Attempted() { _used = true; }

    private:
        bool _used = false;
    };

    struct WarmHandsFrame
    {
        bool cell_changed = false;
        bool teleported = false;
        bool menu_open = false;
        bool frame_gap = false;
        bool moving = false;
        bool airborne = false;
        bool combat = false;
        bool superseded = false;
    };

    const char* WarmHandsFrameStop(const WarmHandsFrame& frame);
    bool WarmHandsPromptVisible(bool warming, bool aimed_at_target, float camera_forward_z);
    std::string WarmHandsPromptText(std::string_view binding, std::string_view action = "STOP WARMING HANDS");

    enum class HeatGestureMode { None, Stationary, Moving };

    struct HeatGestureLocomotion
    {
        bool stationary_enabled = false;
        bool moving_enabled = false;
        bool moving = false;
        bool walking_or_running = false;
        bool sprinting = false;
        bool displaced = false;
        bool input = false;
    };

    HeatGestureMode HeatGestureCandidate(const HeatGestureLocomotion& locomotion);
    bool HeatGestureContinues(HeatGestureMode playing, const HeatGestureLocomotion& locomotion);

    class HeatGestureCadence
    {
    public:
        // Called while the world runs continuously in a configured heat preview.
        void Advance(float elapsed);
        bool Ready(HeatGestureMode eligible, float elapsed, float interval);
        void Attempted(bool accepted);
        void InterruptEligibility();
        static constexpr float kRetrySeconds = 10.0f;

    private:
        HeatGestureMode _mode = HeatGestureMode::None;
        double _eligible = 0.0;
        double _retry = 0.0;
        std::optional<double> _since_start;
    };

    class WarmHandsActivatePress
    {
    public:
        bool Consume(std::uint32_t device, std::uint32_t key, bool down, bool pressed, bool stopped);
        void Clear() { _press.reset(); }

    private:
        struct Button
        {
            std::uint32_t device;
            std::uint32_t key;
            bool operator==(const Button&) const = default;
        };
        std::optional<Button> _press;
    };
}
