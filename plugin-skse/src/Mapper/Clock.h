#pragma once

// Longwinter - the game clock gate (D214).
//
// The model runs on frames of real time, and the game does not always pause
// when its clock stops: a menu drawn over the world (the settings pages among
// them) can hold the calendar while the player update keeps firing. The body
// must not move while the game's time does not. This decides, from the
// calendar read at the last tick and now, how many seconds the model may
// advance. Pure: no engine header.

namespace Longwinter::Mapper
{
    struct ClockReading
    {
        // The seconds the model advances this tick: the real elapsed time, or
        // zero when the clock is measurably held.
        float model_seconds = 0.0f;
        // True when the clock was measurably held over the tick.
        bool held = false;
        // True when the clock could be read against the previous tick; false
        // on the first tick, on a non-finite reading or a non-positive
        // timescale, and when the advance expected is below what a float hour
        // count can resolve (the gate then lets the real time pass).
        bool measurable = false;
    };

    // `real_seconds` the frames accumulated since the last tick; `hours_before`
    // and `hours_now` the calendar's hours passed at the last tick and now
    // (NaN for "no previous reading"); `timescale` game seconds per real
    // second. The clock is held when it was measurable and did not advance at
    // all; any advance, a jump forward included (sleep, wait, a rescue), lets
    // the real time pass unchanged.
    ClockReading GateByClock(float real_seconds, float hours_before, float hours_now, float timescale);

    // Credit eligible frame time only in an ordinary calendar interval.
    float ThermalRecoveryTime(float elapsed, float eligible, float hours_before, float hours_now, float timescale);
}
