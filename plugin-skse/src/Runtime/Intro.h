#pragma once

// Intro.h
// Longwinter - Runtime (Fase 18, D317-D323)
//
// The first run, engine side: the welcome box, the guide book, and the
// first-time hints. The pure Apply/Intro decides; this reads the moment
// (combat, menus, controls, a faint or a blueprint), keeps the queue of the
// session, shows the message and writes the save's GLOB of each event
// (LW_StateIntro*, Longwinter_Core.esp, one per event: D071, no co-save).
// Log lines start with INTRO.

#include "Apply/Intro.h"
#include <string>

namespace Longwinter::Runtime::Intro
{
    // kDataLoaded: resolves the event globals and the book.
    void Initialize();

    // A load or a new game: the clocks restart and the book and the welcome
    // are queued (they drop at once when the game already had them).
    void Reset(const char* reason);

    // Conserto rodada 10 C (D343): the game's id. A new game gets a new one;
    // a save without one (from before 0.2.61) gets one from the character's
    // name, and its flags move to the player's file. Logs INTRO game.
    void BeginGame(bool new_game, const char* reason);

    // D343: the refusal, in the player's file: no first-run message in any
    // game while it is on. From the MCM, the SKSE Menu Framework page and the
    // box's second button.
    bool Refused();
    void SetRefused(bool refused, const char* source);

    // D343: "show again in this game": the messages of this game, the book
    // apart, come back (the welcome at once). Main thread, queued.
    void ResetSeen(const char* source);

    // Something happened that has a hint. Cheap; safe to call every tick.
    void Note(Apply::IntroEvent event, const char* source);

    // Every tick, on the main thread, after the stage is known.
    void OnTick(RE::PlayerCharacter* player, float delta_seconds);

    // The kit lesson (D175) asks the switches before it shows.
    bool KitLessonEnabled();

    // Another copy of the guide, from the MCM or the SKSE Menu Framework
    // page. Queued to the main thread; logs INTRO guide given.
    void GiveGuide(const char* source);

    // D341: a warning by the hints' form (iForma, D320), outside the first
    // run's queue. Main thread. Logs WARN <what> shown.
    void ShowWarning(const std::string& text, const char* what);
}
