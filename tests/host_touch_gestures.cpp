// Synthetic touch streams through the platform recogniser, with no game or window.
#include "gesture.h"
#include "gesture_thresholds.h"

#include <cmath>
#include <cstdio>

namespace {
using namespace tpw::touch;
using Type = ActionType;
int checks = 0, failures = 0;

void Check(bool good, const char* message) {
    ++checks;
    if (!good) { ++failures; std::fprintf(stderr, "touch gestures: FAIL: %s\n", message); }
}

bool Near(float actual, float expected) { return std::fabs(actual - expected) < .002f; }

Action Expect(GestureRecognizer& gesture, Type type, const char* message) {
    Action action;
    Check(gesture.PopAction(action) && action.type == type, message);
    return action;
}

void Empty(GestureRecognizer& gesture, const char* message) {
    Action action;
    Check(!gesture.PopAction(action), message);
}

void TapAt(GestureRecognizer& gesture, FingerId id, float x, TimeMs time) {
    gesture.OnFingerDown(id, x, 0, time);
    gesture.OnFingerUp(id, x, 0, time + 20);
}

void TestTap() {
    GestureRecognizer gesture;
    gesture.OnFingerDown(900, 10, 20, 0);
    Empty(gesture, "finger-down is silent");
    gesture.OnFingerMove(900, 16, 20, 10);
    Empty(gesture, "dead-zone jitter is silent");
    gesture.OnFingerUp(900, 14, 22, 30);
    const auto tap = Expect(gesture, Type::Tap, "jitter still allows a tap");
    Check(Near(tap.x, 10) && Near(tap.y, 20), "tap uses original press point");
    Empty(gesture, "one action on a tap");
    gesture.OnFingerDown(901, 20, 0, 1000);
    gesture.OnFingerUp(901, 20, 0, 1000 + thresholds::tapMaxMs);
    Empty(gesture, "a tap must lift before tapMaxMs");
}

void TestDrag() {
    GestureRecognizer gesture;
    gesture.OnFingerDown(999, 10, 20, 0);
    gesture.OnFingerMove(999, 18, 20, 10);
    Empty(gesture, "8 pt is still inside the dead zone");
    gesture.OnFingerMove(999, 19, 20, 20);
    const auto begin = Expect(gesture, Type::DragBegin, "9 pt starts a drag");
    Check(Near(begin.x, 10) && Near(begin.y, 20), "drag starts at press point");
    auto move = Expect(gesture, Type::DragMove, "initial drag motion");
    Check(Near(move.x, 19) && Near(move.dx, 9), "first drag delta includes travel from press");
    gesture.OnFingerMove(999, 10, 20, 30);
    Expect(gesture, Type::DragMove, "return through dead zone remains a drag");
    gesture.OnFingerUp(999, 10, 20, 40);
    Expect(gesture, Type::DragEnd, "drag ends on lift");
    Empty(gesture, "slide-off never produces a tap");
}

void TestDoubleTap() {
    GestureRecognizer gesture;
    TapAt(gesture, 1005, 0, 0);
    Expect(gesture, Type::Tap, "first tap emitted immediately");
    TapAt(gesture, 1006, thresholds::doubleTapRadiusPoints, 350);
    Expect(gesture, Type::DoubleTap, "two taps at the window and radius limits double tap");
    Empty(gesture, "second tap emits only DoubleTap");
    TapAt(gesture, 1007, 0, 1000);
    Expect(gesture, Type::Tap, "new double-tap sequence");
    TapAt(gesture, 1008, 0, 1351);
    Expect(gesture, Type::Tap, "351 ms is too long for a double tap");
    TapAt(gesture, 1008, thresholds::doubleTapRadiusPoints + 1, 1400);
    Expect(gesture, Type::Tap, "outside radius, reused id is an independent tap");
}

void TestHold() {
    GestureRecognizer gesture;
    gesture.OnFingerDown(1, 0, 0, 0);
    gesture.Poll(449);
    Empty(gesture, "no long press before 450 ms");
    gesture.Poll(450);
    Expect(gesture, Type::LongPress, "stationary finger long-presses from Poll");
    gesture.Poll(1000);
    gesture.OnFingerUp(1, 0, 0, 1001);
    Empty(gesture, "long press fires once and suppresses tap");

    gesture.OnFingerDown(2, 0, 0, 1100);
    gesture.OnFingerMove(2, 9, 0, 1110);
    Expect(gesture, Type::DragBegin, "early movement begins drag");
    Expect(gesture, Type::DragMove, "early movement updates drag");
    gesture.Poll(1800);
    Empty(gesture, "movement beyond dead zone suppresses long press");
    gesture.OnFingerUp(2, 9, 0, 1900);
    Expect(gesture, Type::DragEnd, "early drag ends");

    gesture.OnFingerDown(3, 0, 0, 2000);
    gesture.OnFingerMove(3, 10, 0, 2000 + thresholds::holdDragMs);
    Expect(gesture, Type::HoldDragBegin, "stationary hold begins hold drag");
    Expect(gesture, Type::HoldDragMove, "initial hold-drag movement");
    gesture.OnFingerUp(3, 10, 0, 2451);
    Expect(gesture, Type::HoldDragEnd, "hold drag ends on lift");
    Empty(gesture, "hold drag suppresses tap");
}

void Pair(GestureRecognizer& gesture) {
    gesture.OnFingerDown(42, -50, 0, 0);
    gesture.OnFingerDown(77, 50, 0, 1);
}

void TestPinch() {
    GestureRecognizer gesture;
    Pair(gesture);
    gesture.OnFingerMove(77, 55, 0, 2);
    Empty(gesture, "5% span change does not pinch");
    gesture.OnFingerMove(77, 56, 0, 3);
    auto step = Expect(gesture, Type::PinchStep, "6% span expansion emits a step");
    Check(step.direction == 1 && Near(step.scale, 1.06f), "expansion direction and cumulative scale");
    gesture.OnFingerMove(77, 68, 0, 4);
    step = Expect(gesture, Type::PinchStep, "second 6% expansion step");
    Check(Near(step.scale, 1.1236f), "second step compounds");
    Empty(gesture, "one step per crossed threshold");
    gesture.OnFingerMove(77, 49, 0, 5);
    step = Expect(gesture, Type::PinchStep, "contraction emits a step");
    Check(step.direction == -1 && Near(step.scale, 1.056184f), "first contraction step");
    step = Expect(gesture, Type::PinchStep, "one event can cross multiple contraction steps");
    Check(step.direction == -1 && Near(step.scale, .992813f), "second contraction step");
    Empty(gesture, "correct number of contraction steps");
}

void TestArbitration() {
    GestureRecognizer pan;
    Pair(pan);
    pan.OnFingerMove(77, 51, 17, 2);
    const auto motion = Expect(pan, Type::TwoFingerPan, "centroid wins with slight span and angle noise");
    Check(Near(motion.dy, 8.5f), "pan uses centroid delta");
    pan.OnFingerMove(77, 85, 17, 3);
    Expect(pan, Type::TwoFingerPan, "pan remains locked through deliberate span change");
    pan.OnFingerUp(42, -50, 0, 4);
    pan.OnFingerMove(77, 95, 27, 5);
    pan.OnFingerUp(77, 95, 27, 6);
    Empty(pan, "lifting one finger ends the pair without a jump or tap");

    GestureRecognizer pinch;
    Pair(pinch);
    pinch.OnFingerMove(77, 80, 0, 2);
    Expect(pinch, Type::PinchStep, "deliberate span wins over simultaneous centroid movement");

    GestureRecognizer twist;
    Pair(twist);
    twist.OnFingerMove(77, 47.02957f, 24.19219f, 2);  // 14 degrees.
    Empty(twist, "twist waits until 15 degrees");
    twist.OnFingerMove(77, 46.12617f, 27.56374f, 3);  // 16 degrees.
    const auto turn = Expect(twist, Type::Twist, "deliberate angle wins over simultaneous centroid movement");
    Check(Near(turn.degreesDelta, 16), "first twist reports the accumulated turn");
    twist.OnFingerMove(77, 36.60254f, 50, 4);        // 30 degrees.
    Check(Near(Expect(twist, Type::Twist, "twist continues").degreesDelta, 14), "twist reports incremental turn");
}

void TestPairTapAndHold() {
    GestureRecognizer gesture;
    Pair(gesture);
    gesture.OnFingerDown(12000, 100, 0, 2);
    gesture.OnFingerMove(12000, 200, 0, 3);
    Empty(gesture, "second and third finger-down and ignored move are silent");
    gesture.OnFingerUp(42, -50, 0, 10);
    Empty(gesture, "first lift never generates a single tap");
    gesture.OnFingerUp(77, 50, 0, 20);
    const auto tap = Expect(gesture, Type::TwoFingerTap, "quick pair has one two-finger tap");
    Check(Near(tap.x, 0) && Near(tap.y, 0), "two-finger tap uses original centroid");
    gesture.OnFingerUp(12000, 200, 0, 30);
    Empty(gesture, "third finger cannot generate an action");

    gesture.OnFingerDown(101, -50, 0, 100);
    gesture.OnFingerDown(102, 50, 0, 101);
    gesture.Poll(101 + thresholds::holdDragMs);
    Empty(gesture, "two held fingers do not emit single long press");
    gesture.OnFingerMove(102, 50, 10, 101 + thresholds::holdDragMs);
    Check(Near(Expect(gesture, Type::TwoFingerHoldDrag, "still pair begins hold-drag").dy, 5),
          "pair hold-drag uses centroid movement");
    gesture.OnFingerUp(102, 50, 10, 600);
    gesture.OnFingerUp(101, -50, 0, 601);
    Empty(gesture, "pair hold-drag ends with no tap");

    gesture.OnFingerDown(202, 0, 0, 700);
    gesture.OnFingerDown(203, 30, 0, 701);
    gesture.OnFingerUp(202, 0, 0, 710);
    gesture.OnFingerMove(203, 40, 0, 720);
    gesture.OnFingerUp(203, 30, 0, 730);
    Empty(gesture, "movement after first lift suppresses the pair tap");
}

void TestInvalidAndCancel() {
    GestureRecognizer gesture;
    gesture.OnFingerUp(88, 0, 0, 1000);
    gesture.OnFingerCancel(88);
    Empty(gesture, "unknown release and cancel are ignored");
    gesture.OnFingerDown(88, 5, 7, 10);
    gesture.OnFingerDown(88, 20, 20, 1000);
    gesture.OnFingerMove(88, 100, 100, 9);
    gesture.OnFingerUp(88, 5, 7, 30);
    const auto tap = Expect(gesture, Type::Tap, "duplicate down and stale move are ignored");
    Check(Near(tap.x, 5) && Near(tap.y, 7), "invalid events preserve original contact");
    gesture.OnFingerDown(89, 5, 7, 40);
    gesture.OnFingerCancel(89);
    Expect(gesture, Type::GestureCancelled, "active cancel emits a cancellation");
    gesture.OnFingerUp(89, 5, 7, 50);
    Empty(gesture, "cancelled contact produces no tap");
    TapAt(gesture, 89, 5, 60);
    Expect(gesture, Type::Tap, "cancel clears double-tap history and permits id reuse");
}
} // namespace

int main() {
    TestTap();
    TestDrag();
    TestDoubleTap();
    TestHold();
    TestPinch();
    TestArbitration();
    TestPairTapAndHold();
    TestInvalidAndCancel();
    std::printf("touch gestures: %d passed, %d failed\n", checks - failures, failures);
    return failures != 0;
}
