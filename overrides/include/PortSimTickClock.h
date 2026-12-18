// PortSimTickClock.h: "tick-time clock for the park simulation", the launcher's "Steady simulation" (automatic, on or off;
// platform/sim_tick_resolve.h; launcher.ini sim_tick_clock, or TPW_SIM_TICK_CLOCK=1/0 over it). The park ticks every 31 ms of the game clock
// (gClock), catching up from the clock's reading at the start of each main-loop pass (GAMESYSTEM_Tick, src/game/GameSys.cpp,
// state 10). Code inside a tick still reads gClock, and it answers the pass's reading, not the tick's: the tick labelled T
// runs while the clock is anywhere up to about 31 ms short of T, by an amount that depends on how often passes come. Ride
// effect scripts (RSSE_Tick), the high-level sprite scripts (SCR_ScriptTick) and thought bubbles schedule from that reading.
// Once a pass, RSSE_RenderTick (WALKNODE_Tick, BOUNCE_Tick) draws the guests walking a ride's nodes and, with the same
// reading, moves each walk on to its next state (on the ride, off it) which the ride scripts then wait for. So the same park
// played at another frame rate takes other turns (spike W3a; diagnosed in spike v3-RNG, 2026-12-18).
//
// With the switch on: a gClock reading inside a tick answers that tick's label (gTickTime); the once-a-pass RSSE_RenderTick
// reads the last tick's label; and between two ticks run in the same pass, RSSE_RenderTick is also run at the first one's
// label, as a pass in between would have. The ticks, their 31 ms, the turns, the random numbers (no draw added or moved),
// the formulas and the save are the original's; only the times those readers see. Measured: three per-pass steps (33, 16.5
// and 8.25 ms) give identical park state over 4,000 ticks. Cost: the walking-node and bouncing guests are drawn at the tick's
// time, so they step at the tick rate (about 32 a second) instead of the frame rate. Off (the default), or in a program that
// never sets it, every reading is the original's.
#pragma once

#include <cstdint>

// TPW_PORT_FIX simclock gPortSimTickClock | Mac: no such switch | Port: true when the launcher's Steady simulation resolves on (launcher.ini sim_tick_clock, platform/sim_tick_resolve.h; or TPW_SIM_TICK_CLOCK=1): the park's clock answers the running tick's time inside a tick, and the ride effects' walk states move on at tick times (GAMESYSTEM_Tick state 10, CSaveableTime::ReadSaveableTime); false, every reading the original's, when it resolves off (the original pace) | Why: the same park played at another frame rate took other turns (spikes W3a, v3-RNG); resolved once at start
inline bool gPortSimTickClock = false;

// The off-proof build (-DTPW_OFFPROOF_SIM_TICK_CLOCK) puts the literal false in place of the switch, so the objects it makes
// can be compared byte for byte with the files before the fix.
#if defined(TPW_OFFPROOF_SIM_TICK_CLOCK)
#define TPW_SIM_TICK_CLOCK_ON() false
#else
#define TPW_SIM_TICK_CLOCK_ON() gPortSimTickClock
#endif

namespace tpw::simclock {

inline constexpr const char* kSettingKey = "sim_tick_clock";   // launcher.ini (the Steady simulation row)
inline constexpr int32_t kTickTime = 31;                       // GAMESYSTEM_Tick's tick (ms)

inline bool gPinned = false;   // true while gClock answers gAt (inside the ticks of a pass, or around RSSE_RenderTick)
inline int32_t gAt = 0;        // the time it answers

// gClock's reading as the switch has it: `real` (the original's) unless pinned.
inline int32_t Answer(int32_t real) { return gPinned ? gAt : real; }

// Runs `call` with gClock answering `at`, then as before.
inline void RunAt(int32_t at, void (*call)()) {
    const bool wasPinned = gPinned;
    const int32_t wasAt = gAt;
    gPinned = true;
    gAt = at;
    call();
    gPinned = wasPinned;
    gAt = wasAt;
}

// At the start of each tick, after the tick time has moved on to its label: a tick already ran in this pass, so first the
// once-a-pass `between` (RSSE_RenderTick) at that tick's label, unless it is null (the pass draws nothing, as when the game
// is full screen and inactive); then gClock answers this tick's label.
inline void BeforeTick(int32_t label, void (*between)()) {
    if (gPinned && between != nullptr) RunAt(label - kTickTime, between);
    gPinned = true;
    gAt = label;
}

// After the pass's ticks: gClock answers the original's reading again.
inline void AfterTicks() { gPinned = false; }

}  // namespace tpw::simclock
