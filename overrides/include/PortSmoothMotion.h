// PortSmoothMotion.h: the launcher's "Smooth motion" (launcher.ini smooth_motion=1, or TPW_SMOOTH_MOTION=1/0 over it),
// experimental and off by default. The park simulation ticks every 31 ms and moves its guests and staff once a world
// turn (every eighth tick, 248 ms nominal); between turns GAMESYSTEM_Tick (src/game/GameSys.cpp, state 10) hands
// CWorld::UpdateThingsInEngine a step, (gTickNow - gLastTurnTime) / 248, by which CPeep::UpdatePositionInEngine draws
// each one between its place before the turn and its place after it (clamped to 0..1). The tick loop adds 31 to the
// tick time before it runs a tick, so the turn labelled gLastTurnTime ran while the clock was up to 31 ms short of the
// label: just after each turn the step is negative (down to -30/248) and the guests stand still for a frame or two at
// 60 or 90 frames a second, then go on from 0; the last step before the next turn is about 217/248, so a guest also
// jumps the remaining eighth of its stride at each turn. Measured (spike M1): the step ran -0.121 .. 0.875, negative on
// 12% of park passes at 60 Hz, and 10 to 13% of non-tick passes drew a walking guest in the same place twice.
//
// With the setting on, the step is counted from when that turn could first run (its label less one tick, 31 ms), so it
// runs from just above 0 to 1 across each turn and the guests move on every frame drawn, without the hold and the jump.
// Render only: the step reaches nothing but the drawing of guests and staff (their sprite, thought bubble and balloon
// places). The ticks, the turns, the clock, the random numbers and the save are the original's; the places blended
// from are the game's own (set at each turn, at a spawn and at a teleport, src/game/people/Peep.cpp), so a teleport or a
// new guest is not smeared. Off (the default) or in a program that never sets it (the tests), the original's step.
#pragma once

#include <cstdint>

// TPW_PORT_FIX smooth gPortSmoothMotion | Mac: no such switch | Port: true when the launcher's "Smooth motion" is on (or TPW_SMOOTH_MOTION=1): the guests' and staff's turn step is counted from one tick before the turn's label (PortSmoothTurnStep, GameSys.cpp state 10); false, the original's step, by default | Why: at 60 and 90 frames a second the guests held still for a frame or two after every turn and then jumped (spike M1); an opt-in display setting, experimental
inline bool gPortSmoothMotion = false;

namespace tpw {

inline constexpr int32_t kSmoothTickTime = 31;    // GAMESYSTEM_Tick's tick (ms)
inline constexpr int32_t kSmoothTurnTime = 248;   // a world turn: every eighth tick

// The original's turn step, as GAMESYSTEM_Tick writes it.
inline float OriginalTurnStep(int32_t now, int32_t lastTurn) {
    return static_cast<float>(now - lastTurn) / 248.0f;
}

// The smoothed turn step: counted from one tick before the label of the last turn, the earliest clock at which the tick
// loop runs that turn. The caller (CPeep::UpdatePositionInEngine) clamps it as it does the original's: below 0 stands at
// the place before the turn, above 1 at the place after it (a pause holds both still; a long gap waits at the end).
inline float PortSmoothTurnStep(int32_t now, int32_t lastTurn) {
    return static_cast<float>(now - lastTurn + kSmoothTickTime) / static_cast<float>(kSmoothTurnTime);
}

}  // namespace tpw
