// The snapping pointer: with a controller, the pointer settles on the nearest button when the left stick is let go, rides slowly
// while it is on one, and lets go when pushed on. Pure functions over plain data (the targets are boxes in window points), no SDL
// and no game: a host test drives them. Which boxes exist is the game's answer (launcher/controller_ui_targets.cpp); what the
// snap does with them is here.
//
// The rules, in window points:
//  - Settle: when the stick comes back to rest and a target is within the attract radius (Low 16, Medium 28, High 44), the pointer
//    glides to that target's centre. The target ahead of the last push wins over one behind it; two different targets equally near
//    leave the pointer where it is.
//  - Stick on a snapped target: the pointer moves at a fraction of the usual speed (Low 0.7, Medium 0.45, High 0.3).
//  - Let go: the pointer is further than half the radius from the target's edge, or the stick is pushed past kSnapReleasePush.
//  - Never while a tool is armed (placing), a button is held or something has captured the pointer (a drag, a slider), or a text
//    box has the keys.
#pragma once

#include <cstdint>
#include <vector>

#include "controller_map.h"
#include "touch/slop.h"

namespace tpw::controller {

inline constexpr float kSnapRadiusLow = 16.0f, kSnapRadiusMedium = 28.0f, kSnapRadiusHigh = 44.0f;   // window points
inline constexpr float kSnapSlowLow = 0.7f, kSnapSlowMedium = 0.45f, kSnapSlowHigh = 0.3f;           // fraction of the usual speed
inline constexpr float kSnapReleasePush = 0.65f;       // stick magnitude (0..1) that lets go of a target
inline constexpr float kSnapTiePoints = 0.5f;          // two targets this close in score: not guessed between
inline constexpr float kSnapHeadingWeight = 0.5f;      // of the radius, given to the direction of the last push
inline constexpr std::uint32_t kSnapGlideMs = 80;

float AttractRadius(SnapStrength strength);
float StickSlowdown(SnapStrength strength);

// One thing the pointer can settle on. owner and id tell one control from another (a duplicate of the same pair is the same
// control); the box is in window points and its centre is known to be on the control.
struct SnapTarget {
    touch::Box box;
    int owner = 0;
    int id = 0;
    int kind = 0;
    bool selected = false;    // a tab or toggle the game shows as chosen (a hint: the game's own state bits)
};

// Why the snap stands down (the game's answer, the caller's own for a held button).
enum class SnapBlock { None, ToolArmed, ButtonHeld, Captured, Typing };
const char* BlockWords(SnapBlock block);

struct SnapState {
    bool snapped = false;
    SnapTarget target;        // while snapped
    bool pushing = false;     // the stick was pushed on the last pass
    Vec2 heading;             // the last push's direction, length 1 (0,0 before any)
};

enum class SnapEvent { None, Settled, Released, Cleared };

struct SnapDecision {
    SnapState state;          // the state for the next pass
    SnapEvent event = SnapEvent::None;
    bool glide = false;       // Settled: the pointer should glide to `to`
    Vec2 to;
    const char* why = "";     // the log's words for a Released or Cleared
};

// The target a pointer at `pointer` would settle on, or false when none is near enough or two are equally near. `heading` is the
// last push's direction (0,0 for none).
bool PickTarget(const std::vector<SnapTarget>& targets, Vec2 pointer, Vec2 heading, float radius, SnapTarget& chosen);

// Once a pass, after the stick moved the pointer: what the snap does now. `push` is the stick's vector this pass (0,0 at rest).
SnapDecision ChooseSnap(const std::vector<SnapTarget>& targets, Vec2 pointer, Vec2 push, const SnapState& previous,
                        SnapStrength strength, SnapBlock block);

// Before the stick moves the pointer: 1 for free movement, the strength's slowdown while the pointer rides a target and the push
// is gentle.
float StickSpeedFactor(const SnapState& state, Vec2 push, SnapStrength strength);

// The pointer a little way along a glide from `from` to `to`: eased, exactly `to` once `durationMs` has passed.
Vec2 GlidePoint(Vec2 from, Vec2 to, std::uint32_t elapsedMs, std::uint32_t durationMs);

// The targets whose centre is inside a window of width x height points.
std::vector<SnapTarget> OnScreen(const std::vector<SnapTarget>& targets, float width, float height);

// ---- stepping with the D-pad, and flipping tabs ----

enum class Direction { Up, Down, Left, Right };
const char* DirectionWords(Direction direction);

// The control the D-pad steps to from `current` (the one the pointer sits on; null: from the pointer's own place): the nearest whose
// centre lies in the 90 degree cone that way, scored as the way along plus twice the way across. A control that is only off to that
// side of the cone is taken when the cone is empty, so every control can be reached. -1 when nothing lies that way. A box with no
// size, or a copy of `current`, is never chosen. Without `current`, the smallest control the pointer is inside counts as it.
int StepFocus(const std::vector<SnapTarget>& targets, Vec2 pointer, const SnapTarget* current, Direction direction);

// A panel's tabs: the top row of three or more buttons of one height that sit side by side, left to right. Empty when there is none.
std::vector<SnapTarget> FindTabRow(const std::vector<SnapTarget>& panel);

// The tab the next flip leaves from: the one the game shows as chosen (when exactly one is), else the one with this id (`rememberedId`,
// the tab the last flip chose; -1 for none), else the one the pointer is on, else the first. An index into `row`.
int CurrentTab(const std::vector<SnapTarget>& row, int rememberedId, Vec2 pointer);

// The tab `step` (-1 or +1) from `current`, or -1 at the end of the row (no wrap).
int StepTab(int rowSize, int current, int step);

}  // namespace tpw::controller
