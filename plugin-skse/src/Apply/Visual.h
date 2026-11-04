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

#include "Apply/Thermometer.h"
#include "Engine/Thermal/ThermalTypes.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Longwinter::Apply
{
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

        // --- The fade when you faint from heat ---
        // Core HUD (D116): sempre ligado por padrao.
        bool desmaio_fade = true;
        FormRef desmaio_imod{ "Skyrim.esm", 0x0F756D }; // FadeToBlackImod, 3 s, animated

        // --- The drinking animation on the cold drink ---
        bool beber_ligado = false;
        FormRef beber_idle{ "Skyrim.esm", 0x0D33B0 }; // IdleDrinkPotion

        // --- The temperature bar (D131 route A, D132, D144) ---
        // Drawn by the DLL over the frame. Off: the Present hook is never
        // installed - the way out for a conflict with a render mod.
        bool barra_ligada = true;

        // D170: the stage's display-only effect in Active Effects - its name
        // and what it is doing now. Applies nothing; the ledger bites.
        bool efeito_estagio_ligado = true;

        // --- The optional thermometer (D142 B, D147), section [Thermometer] ---
        ThermometerParams termometro;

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

    // Hypothermia and Death, Exhaustion and Fainting.
    bool ShakesIn(Engine::Thermal::Stage stage);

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
}
