// The game's window tree as the input layers read it: every pressable control as a box in window points, and the few questions
// about the game's state both touch and the controller ask (is the park in view, is a tool armed, is a point the bare park).
// Shared by launcher/touch_ui_targets.cpp (hit slop, the checker, the hotkey strip) and launcher/controller_ui_targets.cpp (the
// snapping pointer), so the controller layer builds without touch.
#pragma once

#include <vector>

#include "controller/controller_input.h"
#include "touch/hotstrip.h"
#include "touch/slop.h"

class InterfaceWindow;

namespace tpw::touch {

// One control found in the tree, in window points.
struct FoundTarget {
    Box box;
    int owner = 0;
    int id = 0;
    const void* window = nullptr;   // the InterfaceWindow, for the round trip through PointIn
    int kind = 0;   // InterfaceWindow::WhatAmI: 2 button, 3 scroll bar, 4 list box, 5 edit box, 7 list control, 8 check buttons, 11 knob, 12 vary box
};

// Every pressable control of the visible windows (the same rules as InterfaceWindow::PointIn), and for each the window
// that owns it: the panel under the park view's window, or the full-screen window.
std::vector<FoundTarget> CollectGameTargets();

// The walk itself, from `window` down, tagging each control with `owner`. `seenByKind` (16 counters, index: window kind), when
// given, counts every window met.
void WalkGameWindows(InterfaceWindow* window, int owner, std::vector<FoundTarget>& out, int* seenByKind = nullptr);

// A window point as the game's 2048 x 1536 interface units (the game's own pointer conversion); false before a screen exists.
bool PointsToUnits(float x, float y, short& unitX, short& unitY);

// The checker can measure as on a display of a given height: points per game pixel, 0 for the real window.
void SetReferencePointsPerPixel(double pointsPerPixel);

// The window that owns what is under the point: the child of the park view (or of the root) it is in; null for the bare park.
InterfaceWindow* OwnerOf(InterfaceWindow* under);
int OwnerNumber(const InterfaceWindow* owner);
bool IsPressableKind(int kind);

bool InPark();
// A tool is armed when the mouse is in a mode that places or paints (a path, a ride, a hired member of staff, a coaster).
bool ToolArmed();
bool PointIsPark(float x, float y);

// A key goes to the one table that owns it (a tap is down then up; the camera table's keys are read while held).
void SendGameKey(const KeyBinding& binding, controller::KeyPhase phase);
// The on-screen keyboard (SDL text input; the Steam keyboard on a Deck): for a text field the game is editing, or when the player
// asked for it. Never for the park.
void UpdateTextInput();

}  // namespace tpw::touch
