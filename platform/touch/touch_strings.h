// The words touch controls show, keyed by the native UI kit's string ids (strings.en.json), never hard-coded where they are
// drawn, so a translation is a table of the same ids. English is the built-in default.
#pragma once

#include <string>
#include <string_view>

namespace tpw::touch {

// Kit ids used so far: ct.chip.place, ct.chip.cancel, ct.hot.map, ct.hot.rotateLeft, ct.hot.rotateRight, ct.hot.pause,
// ct.hot.keyboard, ct.hot.cancel, ct.hint.title, ct.hint.tap, ct.hint.hold, ct.hint.pan, ct.hint.pinch, ct.hint.ok, and the controller's cp.* (the button guide and the action names).
// An id nobody knows answers an empty string, never the id itself (no raw ids on screen).
std::string Text(std::string_view id);

// Replaces a word (a translation); an empty text removes the replacement.
void SetText(std::string_view id, std::string_view text);

}  // namespace tpw::touch
