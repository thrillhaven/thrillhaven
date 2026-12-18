// What a finger can press in the game's window tree (InterfaceWindow): hit slop for taps and the 44 point target checker.
// The geometry itself is platform/touch/slop.h; this file is the part that reads the game.
#pragma once

#include <functional>
#include <vector>

#include "touch/slop.h"

namespace tpw::touch {

// Wires gTapSnap (hit slop) and gEachPass (the target checker) to the game's window tree. Called once touch is on.
void UseGameWindowTargets();

// Wires the hotkey strip (its keys go to the game's own key tables), the first-run hint card (shown until its Got it is tapped,
// then saveHintSeen runs) and the on-screen keyboard for text fields. Call after UseGameWindowTargets, once touch is on.
void UseHotkeyStrip(bool hintSeen, std::function<void()> saveHintSeen);

// Wires the native controller layer (platform/controller/controller_input.h) to the game: its keys go to the game's key tables by
// the strip's own path, the on-screen keyboard follows what it asks, and the button guide knows when the park is in view and
// runs saveGuideSeen once the player dismisses it. Needs no touch; call once the controller is on.
void UseControllerHooks(bool guideSeen, std::function<void()> saveGuideSeen);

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
