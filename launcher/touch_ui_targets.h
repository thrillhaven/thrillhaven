// What a finger can press in the game's window tree (InterfaceWindow): hit slop for taps and the 44 point target checker.
// The geometry itself is platform/touch/slop.h; this file is the part that reads the game.
#pragma once

#include <vector>

#include "touch/slop.h"

namespace tpw::touch {

// Wires gTapSnap (hit slop) and gEachPass (the target checker) to the game's window tree. Called once touch is on.
void UseGameWindowTargets();

// One control found in the tree, in window points.
struct FoundTarget {
    Box box;
    int owner = 0;
    int id = 0;
    const void* window = nullptr;   // the InterfaceWindow, for the checker's round trip
    int kind = 0;   // InterfaceWindow::WhatAmI: 2 button, 3 scroll bar, 4 list box, 5 edit box, 7 list control, 8 check buttons, 11 knob, 12 vary box
};

// Every pressable control of the visible windows (the same rules as InterfaceWindow::PointIn), and for each the window
// that owns it: the panel under the park view's window, or the full-screen window.
std::vector<FoundTarget> CollectGameTargets();

}  // namespace tpw::touch
