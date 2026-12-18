// Hit slop for touch: a tap that lands on no control is moved to the nearest control of the same window when one is close
// enough. Pure geometry in window points; the game's window tree is read elsewhere (launcher/touch_ui_targets.cpp).
#pragma once

#include <vector>

namespace tpw::touch {

struct Box {
    float left = 0, top = 0, right = 0, bottom = 0;
    float Width() const { return right - left; }
    float Height() const { return bottom - top; }
    float CentreX() const { return (left + right) * 0.5f; }
    float CentreY() const { return (top + bottom) * 0.5f; }
    bool Contains(float x, float y) const { return x >= left && x < right && y >= top && y < bottom; }
};

// One thing a finger can press: where it is, which window owns it and a number that tells one action from another.
struct Target {
    Box box;
    int owner = 0;
    int id = 0;
};

inline constexpr int kNoOwner = -1;   // the tap is over the bare park view: nothing is snapped there
inline constexpr float kDefaultSlopPoints = 10.0f;

struct SlopResult {
    bool snapped = false;
    float x = 0, y = 0;    // where the tap goes (the original point when it is not snapped)
    int targetId = 0;      // the control it was moved to (only when snapped)
};

// A tap at (x, y) over the window `owner`. Moved only on a miss: when a control of that window is under the tap nothing
// changes, and when the tap is over the bare park view (kNoOwner) nothing changes. Only controls of that window count,
// so a tap never crosses to another panel's action; the nearest one within `slop` points wins, and when two different
// actions are equally near (within half a point) the tap stays where it is rather than guess. The moved point is the
// control's centre, which is always on it.
SlopResult ResolveSlop(const std::vector<Target>& targets, int owner, float x, float y, float slop = kDefaultSlopPoints);

// How far (x, y) is from the box, 0 when inside.
float DistanceToBox(const Box& box, float x, float y);

}  // namespace tpw::touch
