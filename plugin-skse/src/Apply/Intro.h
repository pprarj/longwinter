#pragma once

// Intro.h
// Longwinter - Apply (pure, Fase 18, D317-D323)
//
// The first run: the welcome, the guide book and the first-time hints. Each
// one shows once per save; the save keeps a GLOB per event (D071: no
// co-save), and the runtime hands its value here as `shown`. What waits and
// what is dropped is decided here, from numbers the runtime reads: combat,
// a menu, a faint or a camp being placed, the seconds since the load and
// since the last message. Nothing here touches the game.
//
// A flag per hint and a master switch is the usual shape of first-run
// messages in survival mods; the waiting and the spacing are ours (D319).

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Longwinter::Apply
{
    // The order is the order of the queue: the book before the welcome (the
    // welcome says the book is in the pack), then the hints.
    enum class IntroEvent : std::uint8_t
    {
        Book = 0,
        Welcome,
        Cold,
        Wet,
        Shelter,
        Campfire,
        Tent,
        Faint,
        SkillPoint,
        Heat,
        Count
    };

    inline constexpr std::size_t kIntroEventCount = static_cast<std::size_t>(IntroEvent::Count);

    // "book", "welcome", "cold", ... for the log.
    std::string_view ToString(IntroEvent event);

    // The .ini key suffix of each event: bAviso<Suffix> and sAviso<Suffix>
    // for the hints, sLivro and sBoasVindas for the other two.
    std::string_view IntroIniSuffix(IntroEvent event);

    // True for the eight hints (Cold .. Heat), false for the book and the welcome.
    bool IsIntroHint(IntroEvent event);

    // How a hint reaches the player (D320). The welcome is always a box.
    enum class IntroForm : std::int32_t
    {
        Box = 0,          // a message box with OK; the game waits
        Notification = 1, // the HUD notification, top left
    };

    struct IntroParams
    {
        // [Inicio] bLigado: every part of the first run. Off, nothing shows
        // and nothing is marked shown, so turning it on later still shows it.
        bool ligado = true;
        bool boas_vindas = true; // bBoasVindas
        bool livro = true;       // bLivro: the book on the first load
        bool avisos = true;      // bAvisos: every hint at once
        // bAviso<Suffix>, one per event; only the hints read theirs.
        std::array<bool, kIntroEventCount> aviso{ true, true, true, true, true, true, true, true, true, true };
        // bAvisoKit: the camp kit lesson (D175) obeys bAvisos and this one.
        bool aviso_kit = true;
        // iForma: how a hint shows.
        IntroForm forma = IntroForm::Box;
        // fEsperaAposCargaSeg: real seconds of play after a load before
        // anything shows - the load screen fades and the player looks around.
        float espera_apos_carga_segundos = 8.0f;
        // fIntervaloSeg: real seconds between two messages of the first run,
        // so two events in one tick never stack two boxes.
        float intervalo_segundos = 45.0f;
        // D341: when the cold starts to wound, a warning by the same form
        // (iForma), at most once per aviso_dano_intervalo_segundos (real
        // seconds). Not part of the first run: bLigado does not gate it.
        bool aviso_dano = true;                       // bAvisoDano
        float aviso_dano_intervalo_segundos = 120.0f; // fAvisoDanoIntervaloSeg
        std::string texto_dano = "The cold is wounding you. Get to a fire or under a roof, or it will bring you down."; // sAvisoDano
        // Conserto rodada 10 C (D343): the player turned the first run off for
        // good. Not an .ini key: the runtime fills it from the player's file
        // (IntroMemory), which is where the menu toggle writes.
        bool recusado = false;
        // The texts (D117: every text in the .ini, so it can be translated).
        std::array<std::string, kIntroEventCount> texto;

        IntroParams();
        bool operator==(const IntroParams&) const = default;
    };

    // The default text of each event, the one the shipped .ini documents.
    std::string_view DefaultIntroText(IntroEvent event);

    // What the runtime reads of the moment.
    struct IntroMoment
    {
        bool in_combat = false;
        bool menu_open = false;          // a menu over the game: dialogue, crafting, a box...
        bool controls_locked = false;    // movement or fighting disabled: a cart ride, a scene
        bool busy = false;               // a faint in course, a camp being placed
        float seconds_since_load = 0.0f; // real seconds of play since the load
        // Real seconds since the last first-run message; large when none.
        float seconds_since_last = 1.0e9f;
    };

    enum class IntroVerdict : std::uint8_t
    {
        Show,
        Wait, // keep it queued, try again on the next tick
        Skip, // drop it without marking it shown
    };

    enum class IntroReason : std::uint8_t
    {
        None,
        AlreadyShown,
        ModOff,   // bLigado = 0
        PartOff,  // bBoasVindas = 0 or bLivro = 0
        HintsOff, // bAvisos = 0
        EventOff, // bAviso<Suffix> = 0
        Loading,  // fewer than fEsperaAposCargaSeg seconds since the load
        Combat,
        Menu,
        Controls,
        Busy,
        Spacing, // fewer than fIntervaloSeg seconds since the last message
        Refused, // D343: the player said "don't show these again"
    };

    std::string_view ToString(IntroReason reason);
    std::string_view ToString(IntroVerdict verdict);

    struct IntroDecision
    {
        IntroVerdict verdict = IntroVerdict::Wait;
        IntroReason reason = IntroReason::None;
    };

    // True when the switches let the event show at all (no moment involved).
    bool IntroEnabled(IntroEvent event, const IntroParams& params);

    // One event, one moment. The flag and the switches are read first (a
    // switch off drops the event), then the moment (a bad moment keeps it
    // waiting). The book ignores the spacing: it is an item and a line.
    IntroDecision DecideIntro(IntroEvent event, bool shown, const IntroParams& params, const IntroMoment& moment);

    // The events seen this session and not yet shown, one bit per event.
    struct IntroQueue
    {
        std::uint32_t pending = 0;

        void Note(IntroEvent event);
        bool Has(IntroEvent event) const;
        void Drop(IntroEvent event);
        bool Empty() const { return pending == 0; }
    };

    struct IntroStep
    {
        std::optional<IntroEvent> show;    // the event to show now, taken out of the queue
        std::optional<IntroEvent> dropped; // the event dropped this step, if any
        IntroReason dropped_reason = IntroReason::None;
        std::optional<IntroEvent> waiting; // the first event still waiting
        IntroReason waiting_reason = IntroReason::None;
    };

    // One pass over the queue, in event order. `shown` is each event's flag
    // as the save holds it. At most one event is dropped and at most one is
    // shown per step, so each gets its own log line; an event that waits
    // stops the pass only when the wait is about the moment, not about it.
    IntroStep StepIntro(IntroQueue& queue, const std::array<bool, kIntroEventCount>& shown, const IntroParams& params,
        const IntroMoment& moment);

    // The hint a thermal stage asks for, by the Engine's index (0 Morte ..
    // 9 Desmaio): Cold for Morte..ComFrio, Heat for Superaquecido and
    // Exaustao, none otherwise (the faint has its own hint, after waking).
    std::optional<IntroEvent> IntroStageEvent(int stage_index);

    // D341: the warning when the cold starts to wound. True on the tick the
    // damage starts, when the warning is on and the last one is at least
    // aviso_dano_intervalo_segundos behind (seconds of the ticks).
    struct DamageWarningState
    {
        bool damaging = false;
        float since_shown = 1.0e9f;
    };
    bool StepDamageWarning(DamageWarningState& state, bool damaging, float delta_seconds, const IntroParams& params);
}
