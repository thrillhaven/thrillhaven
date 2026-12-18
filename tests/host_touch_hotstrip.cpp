// The hotkey strip's bindings and layout, the hint card, the duplicate key filter and the on-screen keyboard rule, with no game.
#include "chip_art.h"
#include "hotstrip.h"
#include "touch_strings.h"

#include <cstdio>
#include <cstring>

namespace {
using namespace tpw::touch;
int checks = 0, failures = 0;
void Check(bool good, const char* message) {
    ++checks;
    if (!good) { ++failures; std::fprintf(stderr, "touch hotstrip: FAIL: %s\n", message); }
}
bool Disjoint(const Box& a, const Box& b) { return a.right <= b.left || b.right <= a.left || a.bottom <= b.top || b.bottom <= a.top; }
bool Inside(const Box& b, float left, float top, float right, float bottom) { return b.left >= left - 0.01f && b.top >= top - 0.01f && b.right <= right + 0.01f && b.bottom <= bottom + 0.01f; }

void TestBindings() {
    // The key and the table that owns it, as keyboard.cpp's entry arrays have them.
    const struct { StripButton button; KeyTable table; int key; } expected[] = {
        {StripButton::Map, KeyTable::Shortcuts, 32},
        {StripButton::RotateLeft, KeyTable::Game, 46},
        {StripButton::RotateRight, KeyTable::Game, 44},
        {StripButton::Pause, KeyTable::System, 80},
        {StripButton::Cancel, KeyTable::Game, 27},
    };
    for (const auto& row : expected) {
        const KeyBinding binding = BindingFor(row.button);
        Check(binding.table == row.table && binding.key == row.key && binding.modifiers == 0, "a strip button's key is on the table that owns it");
    }
    Check(BindingFor(StripButton::Keyboard).table == KeyTable::None, "the Keyboard button has no key");
    Check(BindingFor(StripButton::Cancel).table != KeyTable::Shortcuts, "Cancel is not the shortcuts table's Escape (the menu)");
    for (int i = 0; i < kStripButtonCount; ++i)
        Check(!IsCameraLetter(BindingFor(static_cast<StripButton>(i))), "no strip button sends W, A, S or D");
    Check(IsCameraLetter({KeyTable::Game, 'W', 0}) && IsCameraLetter({KeyTable::Game, 's', 0}), "the camera letters are recognised");
    Check(!IsCameraLetter({KeyTable::None, 'W', 0}), "no table, no key");
    // Two buttons never share a binding.
    for (int a = 0; a < kStripButtonCount; ++a)
        for (int b = a + 1; b < kStripButtonCount; ++b) {
            const KeyBinding x = BindingFor(static_cast<StripButton>(a)), y = BindingFor(static_cast<StripButton>(b));
            if (x.table == KeyTable::None) continue;
            Check(!(x.table == y.table && x.key == y.key), "two buttons never share a key");
        }
    for (int i = 0; i < kStripButtonCount; ++i)
        Check(!Text(StripLabelId(static_cast<StripButton>(i))).empty(), "every button has a label string");
}

void TestStripLayout() {
    const Insets none{}, deck{24, 0, 24, 0}, notch{47, 20, 47, 34};
    const struct { float w, h; } windows[] = {{1280, 800}, {1920, 1080}, {844, 390}, {390, 844}, {320, 240}, {100, 100}};
    for (const Insets& safe : {none, deck, notch})
        for (const auto& win : windows)
            for (bool rtl : {false, true}) {
                const StripLayout layout = PlaceStrip(win.w, win.h, safe, rtl);
                bool wide = true, apart = true, inside = true, tallEnough = true;
                for (int i = 0; i < kStripButtonCount; ++i) {
                    wide = wide && layout.cell[i].Width() >= kMinTouchTarget && layout.cell[i].Height() >= kMinTouchTarget;
                    for (int j = i + 1; j < kStripButtonCount; ++j) apart = apart && Disjoint(layout.cell[i], layout.cell[j]);
                    // Whenever the window can hold the minimum, the cell is inside the safe area.
                    if (win.w - safe.left - safe.right >= 2 * kStripMinCell && win.h - safe.top - safe.bottom >= 3 * kStripMinCell)
                        inside = inside && Inside(layout.cell[i], safe.left, safe.top, win.w - safe.right, win.h - safe.bottom);
                    tallEnough = tallEnough && layout.cell[i].Height() > 0;
                }
                Check(wide, "every cell is at least 44 points");
                Check(apart, "cells never overlap");
                Check(inside, "the strip stays in the safe area");
                Check(tallEnough, "cells have a size");
            }
    const StripLayout deckLayout = PlaceStrip(1280, 800, deck, false);
    Check(deckLayout.cellSize == kStripCell, "at 1280 by 800 a cell is the kit's 72 points");
    Check(deckLayout.cell[0].left > 640 && deckLayout.cell[1].left > deckLayout.cell[0].left, "the strip is on the right, button 0 left of button 1");
    const StripLayout rtlLayout = PlaceStrip(1280, 800, deck, true);
    Check(rtlLayout.tray.left < 640, "rtl puts the strip on the left");
    for (int i = 0; i < kStripButtonCount; ++i) {
        Check(StripButtonAt(deckLayout, deckLayout.cell[i].CentreX(), deckLayout.cell[i].CentreY()) == i, "a cell's centre hits that button");
        Check(StripButtonAt(deckLayout, deckLayout.cell[i].left + 1, deckLayout.cell[i].top + 1) == i, "a cell's corner hits that button");
    }
    Check(StripButtonAt(deckLayout, 100, 100) == -1, "a point off the tray hits nothing");
    Check(StripButtonAt(deckLayout, deckLayout.tray.right + 1, deckLayout.tray.top + 1) == -1, "just right of the tray hits nothing");
    // The strip does not sit on the game's own toolbar (lower left) or advisor (lower right) at the Deck's size.
    Check(deckLayout.tray.bottom < 800 - 100, "the strip stays clear of the bottom edge toolbar band");
}

void TestHint() {
    const Insets deck{24, 0, 24, 0};
    for (const Insets& safe : {Insets{}, deck, Insets{47, 20, 47, 34}}) {
        const HintLayout layout = PlaceHint(1280, 800, safe);
        Check(Inside(layout.card, safe.left, safe.top, 1280 - safe.right, 800 - safe.bottom), "the card is inside the safe area");
        Check(Inside(layout.ok, layout.card.left, layout.card.top, layout.card.right, layout.card.bottom), "Got it is inside the card");
        Check(layout.ok.Width() >= kMinTouchTarget && layout.ok.Height() >= kMinTouchTarget, "Got it is at least 44 points");
    }
    const HintLayout small = PlaceHint(320, 240, Insets{});
    Check(Inside(small.card, 0, 0, 320, 240), "the card fits a small window");
    Check(small.ok.Height() >= kMinTouchTarget, "Got it stays tall enough in a small window");
    for (const char* id : {"ct.hint.title", "ct.hint.tap", "ct.hint.hold", "ct.hint.pan", "ct.hint.pinch", "ct.hint.ok"})
        Check(!Text(id).empty(), "every hint line has a string");
}

void TestKeyFilter() {
    KeyFilter filter;
    const KeyBinding map = BindingFor(StripButton::Map), pause = BindingFor(StripButton::Pause);
    Check(filter.Accept(map, 1000), "the first press goes through");
    Check(!filter.Accept(map, 1100), "the same key again within the gap is dropped");
    Check(!filter.Accept(map, 1000 + kKeyRepeatGapMs - 1), "just inside the gap is still dropped");
    Check(filter.Accept(map, 1000 + kKeyRepeatGapMs), "at the gap the key goes through");
    Check(filter.Accept(pause, 1000 + kKeyRepeatGapMs + 10), "a different key is never held back");
    Check(filter.Accept(map, 1000 + kKeyRepeatGapMs + 20), "going back to the first key right after another goes through");
    filter.Reset();
    Check(filter.Accept(map, 1000 + kKeyRepeatGapMs + 30), "after Reset the same key goes through");
    KeyFilter fresh;
    Check(fresh.Accept(map, 0), "a press at time 0 goes through");
}

void TestTextInput() {
    Check(NextTextInputStep(true, false, false) == TextInputStep::Start, "editing a text field opens the keyboard");
    Check(NextTextInputStep(true, false, true) == TextInputStep::Keep, "an open keyboard stays open while editing");
    Check(NextTextInputStep(false, false, true) == TextInputStep::Stop, "no text field and no request closes it");
    Check(NextTextInputStep(false, false, false) == TextInputStep::Keep, "the park alone never opens it");
    Check(NextTextInputStep(false, true, false) == TextInputStep::Start, "the player's request opens it");
    Check(NextTextInputStep(false, true, true) == TextInputStep::Keep, "the player's request keeps it open");
    Check(NextTextInputStep(true, true, false) == TextInputStep::Start, "both reasons open it once");
}

void TestArt() {
    const Bitmap button = RenderStripButton(72, 72, nullptr, nullptr, false);
    Check(button.width == 72 && button.height == 72, "a button bitmap has the asked size");
    const std::uint8_t* centre = button.Pixel(36, 36);
    const std::uint8_t* corner = button.Pixel(0, 0);
    Check(centre[3] == 255, "a button's face is solid");
    Check(corner[3] == 0, "a button's corner is clear");
    const Bitmap pressed = RenderStripButton(72, 72, nullptr, nullptr, true);
    Check(std::memcmp(pressed.Pixel(36, 36), centre, 4) != 0, "a pressed button looks different");
    Mask glyph;
    glyph.width = glyph.height = 8;
    glyph.alpha.assign(64, 255);
    const Bitmap withGlyph = RenderStripButton(72, 72, &glyph, nullptr, false);
    Check(std::memcmp(withGlyph.Pixel(36, 36), button.Pixel(36, 36), 4) != 0, "a glyph changes the face");
    const Bitmap card = RenderHintCard(420, 260, nullptr, 0, nullptr, false);
    Check(card.width == 420 && card.height == 260 && card.Pixel(210, 130)[3] == 255, "the hint card is solid inside");
    const Bitmap tiny = RenderStripButton(1, 1, nullptr, nullptr, false);
    Check(tiny.rgba.size() == 4, "a one pixel button does not crash");
}
}  // namespace

int main() {
    TestBindings();
    TestStripLayout();
    TestHint();
    TestKeyFilter();
    TestTextInput();
    TestArt();
    std::printf("touch hotstrip: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
