// Touch's small on-screen controls over the park: the hotkey strip (Map, Rotate left, Rotate right, Pause, Keyboard, Cancel), the
// first-run hint card and the rule for when the on-screen keyboard opens. Pure geometry and decisions in window points, so a host
// test can check them; TouchInput does the touching and the launcher sends the keys.
#pragma once

#include <cstdint>

#include "chips.h"

namespace tpw::touch {

enum class StripButton { Map = 0, RotateLeft, RotateRight, Pause, Keyboard, Cancel };
inline constexpr int kStripButtonCount = 6;

// The game's key tables a strip key goes to. A key is asked of one table (the one that owns it), never of all of them: Escape is
// "abort requesters" in the game table and "menu" in the shortcuts table, and the strip's Cancel must be only the first.
// Camera is the camera table, whose keys the game reads while they are held (the controller's turn buttons).
enum class KeyTable { None, System, Game, Shortcuts, Camera };

struct KeyBinding {
    KeyTable table = KeyTable::None;
    std::int16_t key = 0;         // the table's own key code (a Mac character code, as in keyboard.cpp's entry arrays)
    std::int16_t modifiers = 0;
};

// The key behind a button. Keyboard has none (it opens the on-screen keyboard). The four W A S D letters are never bound: with
// "W A S D move the camera" on, they belong to the camera table.
KeyBinding BindingFor(StripButton button);
// The kit's string id of a button's label (ct.hot.*).
const char* StripLabelId(StripButton button);
// Whether a binding is one of the letters W, A, S, D (what the strip must never send).
bool IsCameraLetter(const KeyBinding& binding);

struct StripLayout {
    Box tray;                         // the whole tray, for the housing
    Box cell[kStripButtonCount];      // each button's touch cell (the finger's target)
    float cellSize = 0;               // a cell is cellSize square
};
inline constexpr float kStripCell = 72.0f;      // the kit's hit size
inline constexpr float kStripEdge = 12.0f;      // from the window edge, beyond the safe area
inline constexpr float kStripMinCell = 44.0f;
// Two columns of three on the end side of the window (right, or left when rtl), centred vertically in the safe area, shrinking
// in a small window but never below the touch minimum.
StripLayout PlaceStrip(float windowWidth, float windowHeight, const Insets& safe, bool rtl = false);
// The button a point is on, -1 for none.
int StripButtonAt(const StripLayout& layout, float x, float y);

struct HintLayout {
    Box card, ok;
};
// The hint card centred in the safe area, with its Got it button at the foot (at least the touch minimum tall).
HintLayout PlaceHint(float windowWidth, float windowHeight, const Insets& safe);
// The same card at a size of its own (up to cardWidth x cardHeight, less in a small window): the controller's button guide is
// taller than the touch hint.
HintLayout PlaceCard(float windowWidth, float windowHeight, const Insets& safe, float cardWidth, float cardHeight);

// One tap, one key: the same binding asked twice within kKeyRepeatGapMs is dropped (a double tap, or a controller or keyboard
// press of the same key a moment later), a different binding is never held back.
inline constexpr std::uint32_t kKeyRepeatGapMs = 250;
class KeyFilter {
public:
    bool Accept(const KeyBinding& binding, std::uint32_t nowMs);
    void Reset();

private:
    KeyBinding last_;
    std::uint32_t lastMs_ = 0;
    bool have_ = false;
};

// The on-screen keyboard: opens for a text field the game is editing, or when the player asks for it with the strip, and closes
// again when neither holds. Never for the park itself.
enum class TextInputStep { Keep, Start, Stop };
TextInputStep NextTextInputStep(bool editingText, bool playerAsked, bool active);

}  // namespace tpw::touch
