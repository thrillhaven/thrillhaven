// The controller layer's view of the game: its keys, its on-screen keyboard, and the controls its snapping pointer can settle on.
// The layer itself is platform/controller/controller_input.h; this is the part that reads the game's window tree.
#pragma once

#include <functional>

namespace tpw::touch {

// Wires the native controller layer to the game: its keys go to the game's key tables, the on-screen keyboard follows what it asks,
// the snapping pointer reads the game's controls, and the button guide knows when the park is in view and runs saveGuideSeen once
// the player dismisses it. Needs no touch; call once the controller is on.
void UseControllerHooks(bool guideSeen, std::function<void()> saveGuideSeen);

}  // namespace tpw::touch
