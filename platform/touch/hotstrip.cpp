#include "hotstrip.h"

#include <algorithm>

namespace tpw::touch {

KeyBinding BindingFor(StripButton button) {
    // The codes are the entries of overrides/src/game/keyboard.cpp: shortcuts "map" is 32 (space), game "turn clockwise" 44
    // (comma) and "counterclockwise" 46 (period), system "pause" 80 (P), game "abort requesters" 27 (Escape).
    switch (button) {
    case StripButton::Map: return {KeyTable::Shortcuts, 32, 0};
    case StripButton::RotateLeft: return {KeyTable::Game, 46, 0};
    case StripButton::RotateRight: return {KeyTable::Game, 44, 0};
    case StripButton::Pause: return {KeyTable::System, 80, 0};
    case StripButton::Keyboard: return {};
    case StripButton::Cancel: return {KeyTable::Game, 27, 0};
    }
    return {};
}

const char* StripLabelId(StripButton button) {
    switch (button) {
    case StripButton::Map: return "ct.hot.map";
    case StripButton::RotateLeft: return "ct.hot.rotateLeft";
    case StripButton::RotateRight: return "ct.hot.rotateRight";
    case StripButton::Pause: return "ct.hot.pause";
    case StripButton::Keyboard: return "ct.hot.keyboard";
    case StripButton::Cancel: return "ct.hot.cancel";
    }
    return "";
}

bool IsCameraLetter(const KeyBinding& binding) {
    if (binding.table == KeyTable::None) return false;
    const int key = binding.key;
    return key == 'W' || key == 'A' || key == 'S' || key == 'D' || key == 'w' || key == 'a' || key == 's' || key == 'd';
}

StripLayout PlaceStrip(float windowWidth, float windowHeight, const Insets& safe, bool rtl) {
    StripLayout layout;
    const float availableW = std::max(0.0f, windowWidth - safe.left - safe.right - 2 * kStripEdge);
    const float availableH = std::max(0.0f, windowHeight - safe.top - safe.bottom - 2 * kStripEdge);
    float cell = kStripCell;
    cell = std::min(cell, availableW / 2.0f);
    cell = std::min(cell, availableH / 3.0f);
    cell = std::max(cell, kStripMinCell);
    layout.cellSize = cell;
    const float trayW = cell * 2, trayH = cell * 3;
    float left = rtl ? safe.left + kStripEdge : windowWidth - safe.right - kStripEdge - trayW;
    left = std::clamp(left, 0.0f, std::max(0.0f, windowWidth - trayW));
    float top = safe.top + (windowHeight - safe.top - safe.bottom - trayH) * 0.5f;
    top = std::clamp(top, 0.0f, std::max(0.0f, windowHeight - trayH));
    layout.tray = {left, top, left + trayW, top + trayH};
    for (int i = 0; i < kStripButtonCount; ++i) {
        const int column = i % 2, row = i / 2;
        const float x = left + column * cell, y = top + row * cell;
        layout.cell[i] = {x, y, x + cell, y + cell};
    }
    return layout;
}

int StripButtonAt(const StripLayout& layout, float x, float y) {
    for (int i = 0; i < kStripButtonCount; ++i)
        if (layout.cell[i].Contains(x, y)) return i;
    return -1;
}

HintLayout PlaceHint(float windowWidth, float windowHeight, const Insets& safe) {
    return PlaceCard(windowWidth, windowHeight, safe, 420.0f, 260.0f);
}

HintLayout PlaceCard(float windowWidth, float windowHeight, const Insets& safe, float cardWidth, float cardHeight) {
    HintLayout layout;
    const float availableW = std::max(0.0f, windowWidth - safe.left - safe.right);
    const float availableH = std::max(0.0f, windowHeight - safe.top - safe.bottom);
    const float width = std::min(cardWidth, availableW - 24.0f);
    const float height = std::min(cardHeight, availableH - 24.0f);
    const float left = safe.left + (availableW - width) * 0.5f;
    const float top = safe.top + (availableH - height) * 0.5f;
    layout.card = {left, top, left + width, top + height};
    const float okHeight = std::max(kMinTouchTarget, 56.0f);
    const float okWidth = std::min(width - 32.0f, 200.0f);
    const float okLeft = left + (width - okWidth) * 0.5f;
    const float okTop = top + height - 16.0f - okHeight;
    layout.ok = {okLeft, okTop, okLeft + okWidth, okTop + okHeight};
    return layout;
}

bool KeyFilter::Accept(const KeyBinding& binding, std::uint32_t nowMs) {
    const bool same = have_ && binding.table == last_.table && binding.key == last_.key && binding.modifiers == last_.modifiers;
    if (same && nowMs - lastMs_ < kKeyRepeatGapMs) return false;
    last_ = binding;
    lastMs_ = nowMs;
    have_ = true;
    return true;
}

void KeyFilter::Reset() { have_ = false; }

TextInputStep NextTextInputStep(bool editingText, bool playerAsked, bool active) {
    const bool want = editingText || playerAsked;
    if (want && !active) return TextInputStep::Start;
    if (!want && active) return TextInputStep::Stop;
    return TextInputStep::Keep;
}

}  // namespace tpw::touch
