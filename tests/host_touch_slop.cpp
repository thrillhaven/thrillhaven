// Hit slop geometry with no game or window: only on a miss, only within the owning window, never between two actions.
#include "slop.h"

#include <cmath>
#include <cstdio>

namespace {
using namespace tpw::touch;
int checks = 0, failures = 0;
void Check(bool good, const char* message) {
    ++checks;
    if (!good) { ++failures; std::fprintf(stderr, "touch slop: FAIL: %s\n", message); }
}
bool Near(float a, float b) { return std::fabs(a - b) < 0.01f; }

constexpr int kToolbar = 1, kPanel = 2;

std::vector<Target> Scene() {
    return {
        {{100, 100, 130, 130}, kToolbar, 10},   // a toolbar button
        {{200, 100, 230, 130}, kToolbar, 11},   // another toolbar button, 70 points away
        {{104, 160, 134, 190}, kPanel, 20},     // a panel's button, 30 points below the first toolbar button
        {{400, 400, 440, 440}, kPanel, 21},
    };
}

void TestHitStays() {
    const SlopResult r = ResolveSlop(Scene(), kToolbar, 110, 110);
    Check(!r.snapped && Near(r.x, 110) && Near(r.y, 110), "a tap on a control is not moved");
}

void TestMissSnapsToNearest() {
    const SlopResult r = ResolveSlop(Scene(), kToolbar, 137, 115);   // 7 points right of control 10
    Check(r.snapped && r.targetId == 10, "a near miss snaps to the control beside it");
    Check(Near(r.x, 115) && Near(r.y, 115), "the snapped tap is the control's centre");
}

void TestTooFarStays() {
    const SlopResult r = ResolveSlop(Scene(), kToolbar, 150, 115);   // 20 points from 10, 50 from 11
    Check(!r.snapped, "a miss farther than the slop stays");
    const SlopResult exact = ResolveSlop(Scene(), kToolbar, 140, 115);   // 10 points: inside the slop
    Check(exact.snapped, "a miss at the slop's edge snaps");
}

void TestNeverCrossesWindow() {
    // 12 points above panel control 20 is 0 points from nothing; the toolbar control 10 is 30 points away but panel 20 is
    // in another window and must not be chosen for a toolbar tap, whatever the distances.
    const SlopResult r = ResolveSlop(Scene(), kToolbar, 119, 143);   // 13 pt below control 10, 17 above control 20
    Check(!r.snapped, "no control of the owning window is within the slop, so a tap beside another window's stays");
    const SlopResult near20 = ResolveSlop(Scene(), kPanel, 119, 150);   // 10 points above control 20
    Check(near20.snapped && near20.targetId == 20, "the same tap over the panel snaps to the panel's control");
    const SlopResult closeToOther = ResolveSlop(Scene(), kToolbar, 119, 150);   // owner toolbar; nearest toolbar ctrl 20 pts away
    Check(!closeToOther.snapped, "a control of another window is never chosen even when it is the nearest");
}

void TestBareParkNeverSnaps() {
    const SlopResult r = ResolveSlop(Scene(), kNoOwner, 137, 115);
    Check(!r.snapped, "a tap over the bare park view is never snapped");
}

void TestAmbiguousStays() {
    std::vector<Target> two = {{{100, 100, 120, 120}, kToolbar, 1}, {{140, 100, 160, 120}, kToolbar, 2}};
    const SlopResult r = ResolveSlop(two, kToolbar, 130, 110);   // 10 points from each, a different action each
    Check(!r.snapped, "a tap equally near two different actions stays");
    const SlopResult lean = ResolveSlop(two, kToolbar, 129, 110);   // 9 from one, 11 from the other (outside slop for 2)
    Check(lean.snapped && lean.targetId == 1, "a clearly nearer action wins");
    std::vector<Target> sameAction = {{{100, 100, 120, 120}, kToolbar, 7}, {{140, 100, 160, 120}, kToolbar, 7}};
    const SlopResult same = ResolveSlop(sameAction, kToolbar, 130, 110);
    Check(same.snapped && same.targetId == 7, "two pieces of one action are not an ambiguity");
}

void TestDegenerate() {
    Check(!ResolveSlop({}, kToolbar, 1, 1).snapped, "no targets: nothing to snap to");
    const std::vector<Target> flat = {{{10, 10, 10, 40}, kToolbar, 3}};
    Check(!ResolveSlop(flat, kToolbar, 12, 20).snapped, "an empty box is not a target");
    Check(!ResolveSlop(Scene(), kToolbar, 137, 115, 0.0f).snapped, "a zero slop never snaps");
}
}  // namespace

int main() {
    TestHitStays();
    TestMissSnapsToNearest();
    TestTooFarStays();
    TestNeverCrossesWindow();
    TestBareParkNeverSnaps();
    TestAmbiguousStays();
    TestDegenerate();
    std::printf("touch slop: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
