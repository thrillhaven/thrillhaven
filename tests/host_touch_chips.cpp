// The chips' placement, the confirm style setting and the chips' pixels, with no game or window.
#include "chip_art.h"
#include "chips.h"
#include "touch_strings.h"

#include <cmath>
#include <cstdio>

namespace {
using namespace tpw::touch;
int checks = 0, failures = 0;
void Check(bool good, const char* message) {
    ++checks;
    if (!good) { ++failures; std::fprintf(stderr, "touch chips: FAIL: %s\n", message); }
}

bool Disjoint(const Box& a, const Box& b) { return a.right <= b.left || b.right <= a.left || a.bottom <= b.top || b.bottom <= a.top; }
bool Inside(const Box& b, float left, float top, float right, float bottom) { return b.left >= left - 0.01f && b.top >= top - 0.01f && b.right <= right + 0.01f && b.bottom <= bottom + 0.01f; }

void TestSetting() {
    Check(ConfirmStyleFromSetting("gestures") == ConfirmStyle::Gestures, "gestures");
    Check(ConfirmStyleFromSetting("chips") == ConfirmStyle::Chips, "chips");
    Check(ConfirmStyleFromSetting("both") == ConfirmStyle::Both, "both");
    Check(ConfirmStyleFromSetting("") == ConfirmStyle::Both, "absent is both, the default");
    Check(ConfirmStyleFromSetting("nonsense") == ConfirmStyle::Both, "unknown is both");
}

void TestPlacement() {
    const float windowW = 1280, windowH = 800;
    const Insets none{};
    const Insets deck{24, 0, 24, 0};
    const float anchors[][2] = {{640, 400}, {10, 10}, {1270, 790}, {640, 20}, {640, 790}, {30, 400}, {1250, 400}, {0, 0}};
    for (const Insets& safe : {none, deck}) {
        for (const auto& a : anchors) {
            const ChipRects r = PlaceChips(a[0], a[1], windowW, windowH, safe);
            Check(r.confirm.Width() >= kMinTouchTarget && r.confirm.Height() >= kMinTouchTarget &&
                      r.cancel.Width() >= kMinTouchTarget && r.cancel.Height() >= kMinTouchTarget,
                  "both chips are at least 44 points");
            Check(Inside(r.confirm, safe.left, safe.top, windowW - safe.right, windowH - safe.bottom) &&
                      Inside(r.cancel, safe.left, safe.top, windowW - safe.right, windowH - safe.bottom),
                  "both chips are inside the safe area");
            Check(Disjoint(r.confirm, r.cancel), "the chips do not overlap");
            Check(!r.confirm.Contains(a[0], a[1]) && !r.cancel.Contains(a[0], a[1]), "no chip covers the preview point");
            Check(r.confirm.left > r.cancel.left, "Confirm is on the right in a left to right language");
        }
    }
    const ChipRects up = PlaceChips(640, 400, windowW, windowH, none);
    Check(up.confirm.bottom < 400 && up.cancel.bottom < 400, "with room above, the chips sit above the finger");
    const ChipRects down = PlaceChips(640, 20, windowW, windowH, none);
    Check(down.confirm.top > 20, "with no room above, the chips sit below");
    const ChipRects rtl = PlaceChips(640, 400, windowW, windowH, none, true);
    Check(rtl.confirm.left < rtl.cancel.left, "Confirm is on the left in a right to left language");
    const ChipRects narrow = PlaceChips(150, 300, 300, 600, none);
    Check(narrow.confirm.Width() >= kMinTouchTarget && Inside(narrow.confirm, 0, 0, 300, 600) && Inside(narrow.cancel, 0, 0, 300, 600) &&
              Disjoint(narrow.confirm, narrow.cancel),
          "in a narrow window the chips narrow, stay on the screen and stay 44 wide");
}

void TestStrings() {
    Check(Text("ct.chip.place") == "Place" && Text("ct.chip.cancel") == "Cancel", "the kit's chip words");
    Check(Text("no.such.id").empty(), "an unknown id is empty, never the raw id");
    SetText("ct.chip.place", "Platzieren");
    Check(Text("ct.chip.place") == "Platzieren", "a translation replaces the word");
    SetText("ct.chip.place", "");
    Check(Text("ct.chip.place") == "Place", "an empty text removes the translation");
}

int Alpha(const Bitmap& b, int x, int y) { return b.Pixel(x, y)[3]; }

void TestArt() {
    Mask label;
    label.width = 40;
    label.height = 14;
    label.alpha.assign(40 * 14, 255);
    const Bitmap confirm = RenderChip(ChipKind::Confirm, 168, 56, &label, false, false);
    Check(confirm.width == 168 && confirm.height == 56 && confirm.rgba.size() == 168u * 56 * 4, "the chip has the size asked for");
    Check(Alpha(confirm, 0, 0) == 0 && Alpha(confirm, 167, 55) == 0, "the pill's corners are transparent");
    Check(Alpha(confirm, 84, 28) == 255 || Alpha(confirm, 100, 28) > 200, "the middle is opaque");
    // The face is at the start: gold under the check's neighbourhood, and the label's cream to its right.
    const std::uint8_t* face = confirm.Pixel(10, 14);
    Check(face[0] > 200 && face[1] > 150 && face[2] < 160, "the Confirm face is gold");
    const Bitmap cancel = RenderChip(ChipKind::Cancel, 168, 56, &label, false, false);
    const std::uint8_t* pale = cancel.Pixel(10, 14);
    Check(pale[2] > 150 && pale[2] >= pale[0], "the Cancel face is pale blue");
    const Bitmap pressed = RenderChip(ChipKind::Confirm, 168, 56, &label, false, true);
    Check(pressed.rgba != confirm.rgba, "a pressed chip looks different");
    const Bitmap mirrored = RenderChip(ChipKind::Confirm, 168, 56, &label, true, false);
    const std::uint8_t* goldRight = mirrored.Pixel(168 - 10 - 1, 14);
    Check(goldRight[0] > 200 && goldRight[2] < 160, "in a right to left language the face is at the right");
    int labelPixels = 0;
    for (int x = 66; x < 150; ++x)
        for (int y = 14; y < 42; ++y)
            if (confirm.Pixel(x, y)[0] > 240 && confirm.Pixel(x, y)[1] > 230 && confirm.Pixel(x, y)[2] > 190) ++labelPixels;
    Check(labelPixels > 200, "the label's cream shows beside the face");
    const Bitmap bare = RenderChip(ChipKind::Cancel, 168, 56, nullptr, false, false);
    Check(bare.width == 168, "a chip with no label still draws");
    const Bitmap tiny = RenderChip(ChipKind::Confirm, 1, 1, nullptr, false, false);
    Check(tiny.rgba.size() == 4, "a one pixel chip does not crash");
}
}  // namespace

int main() {
    TestSetting();
    TestPlacement();
    TestStrings();
    TestArt();
    std::printf("touch chips: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
