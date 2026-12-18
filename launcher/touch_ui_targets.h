// What a finger can press in the game's window tree (InterfaceWindow): hit slop for taps and the 44 point target checker.
// The geometry itself is platform/touch/slop.h; this file is the part that reads the game.
#pragma once

#include <functional>
#include <vector>

#include "game_ui_tree.h"
#include "touch/slop.h"

namespace tpw::touch {

// Wires gTapSnap (hit slop) and gEachPass (the target checker) to the game's window tree. Called once touch is on.
void UseGameWindowTargets();

// Wires the hotkey strip (its keys go to the game's own key tables), the first-run hint card (shown until its Got it is tapped,
// then saveHintSeen runs) and the on-screen keyboard for text fields. Call after UseGameWindowTargets, once touch is on.
void UseHotkeyStrip(bool hintSeen, std::function<void()> saveHintSeen);

}  // namespace tpw::touch
