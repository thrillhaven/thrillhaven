// The controller layer's snapping pointer and input-source rules with no SDL and no game: where the pointer settles, when it lets
// go, what it does near nothing or between two buttons, the glide, and which input (touch, keyboard and mouse, controller) the
// display follows, with scripted times.
#include "input_source.h"
#include "pad_identity.h"
#include "snap.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {
using namespace tpw::controller;
using tpw::touch::Box;
int checks = 0, failures = 0;
void Check(bool good, const char* message) {
    ++checks;
    if (!good) {
        ++failures;
        std::fprintf(stderr, "controller snap: FAIL: %s\n", message);
    }
}
bool Near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

SnapTarget Button(int id, float left, float top, float width, float height, int owner = 1) {
    SnapTarget target;
    target.box = {left, top, left + width, top + height};
    target.owner = owner;
    target.id = id;
    target.kind = 2;
    return target;
}

constexpr Vec2 kNoPush{0.0f, 0.0f};
constexpr Vec2 kPushRight{0.5f, 0.0f};

// One pass of a stick pushed to rest after a push, from `at`.
SnapDecision Release(const std::vector<SnapTarget>& targets, Vec2 at, Vec2 heading, SnapStrength strength = SnapStrength::Medium,
                     SnapBlock block = SnapBlock::None) {
    SnapState state;
    state.pushing = true;
    state.heading = heading;
    return ChooseSnap(targets, at, kNoPush, state, strength, block);
}

void TestNumbers() {
    Check(AttractRadius(SnapStrength::Low) == 16.0f && AttractRadius(SnapStrength::Medium) == 28.0f && AttractRadius(SnapStrength::High) == 44.0f,
          "the attract radius is 16, 28, 44 points");
    Check(StickSlowdown(SnapStrength::Low) == 0.7f && StickSlowdown(SnapStrength::Medium) == 0.45f && StickSlowdown(SnapStrength::High) == 0.3f,
          "the slowdown on a button is 0.7, 0.45, 0.3");
    Check(kSnapReleasePush == 0.65f && kSnapGlideMs == 80, "the release push and the glide are the plan's");
}

void TestSettle() {
    const std::vector<SnapTarget> targets = {Button(10, 100, 100, 40, 20)};
    // Within the radius of the box's edge: settles on the centre.
    SnapDecision d = Release(targets, {120, 140}, {0, -1});   // 20 below the box: inside Medium's 28
    Check(d.event == SnapEvent::Settled && d.glide && d.state.snapped && d.state.target.id == 10, "released within the radius: settles");
    Check(Near(d.to.x, 120.0f) && Near(d.to.y, 110.0f), "and glides to the button's centre");
    // Just outside: nothing.
    d = Release(targets, {120, 149}, {0, -1});   // 29 below
    Check(d.event == SnapEvent::None && !d.state.snapped && !d.glide, "outside the radius: nothing");
    // The radius follows the strength.
    d = Release(targets, {120, 135}, {0, -1}, SnapStrength::Low);   // 15 below
    Check(d.state.snapped, "Low: 15 points away still settles");
    d = Release(targets, {120, 140}, {0, -1}, SnapStrength::Low);   // 20 below
    Check(!d.state.snapped, "Low: 20 points away does not");
    d = Release(targets, {120, 160}, {0, -1}, SnapStrength::High);  // 40 below
    Check(d.state.snapped, "High: 40 points away settles");
    // On the box itself (inside): settles to centre too.
    d = Release(targets, {105, 105}, {1, 0});
    Check(d.state.snapped && Near(d.to.x, 120.0f), "released on the button: settles to its centre");
    // Only the stick coming back to rest settles: a pointer that was never pushed stays.
    SnapState idle;
    d = ChooseSnap(targets, {120, 140}, kNoPush, idle, SnapStrength::Medium, SnapBlock::None);
    Check(d.event == SnapEvent::None && !d.state.snapped, "a pointer nobody pushed does not snap");
    // Still pushing: nothing yet.
    SnapState pushing;
    pushing.pushing = true;
    d = ChooseSnap(targets, {120, 140}, kPushRight, pushing, SnapStrength::Medium, SnapBlock::None);
    Check(d.event == SnapEvent::None && !d.state.snapped && d.state.pushing, "pushing: free movement, nothing settles");
    Check(Near(d.state.heading.x, 1.0f) && Near(d.state.heading.y, 0.0f), "and the push's direction is remembered, length 1");
    // Nothing to settle on.
    d = Release({}, {120, 140}, {1, 0});
    Check(d.event == SnapEvent::None, "no targets: nothing");
}

void TestDirectionAndTies() {
    // Two buttons, one ahead (to the right) and one behind (to the left), the same distance from the pointer.
    const std::vector<SnapTarget> targets = {Button(1, 60, 100, 40, 20), Button(2, 160, 100, 40, 20)};
    const Vec2 at{130, 110};   // 30 from both edges: needs High (44) to see either
    SnapDecision d = Release(targets, at, {1, 0}, SnapStrength::High);
    Check(d.state.snapped && d.state.target.id == 2, "heading right: the button ahead wins over the one behind");
    d = Release(targets, at, {-1, 0}, SnapStrength::High);
    Check(d.state.snapped && d.state.target.id == 1, "heading left: the other");
    d = Release(targets, at, {0, 0}, SnapStrength::High);
    Check(!d.state.snapped, "no heading, two equally near: the pointer stays, no guess");
    d = Release(targets, at, {0, -1}, SnapStrength::High);   // heading up: both equally across
    Check(!d.state.snapped, "heading across both: still a tie, no guess");
    // A little nearer wins without a heading.
    const std::vector<SnapTarget> unequal = {Button(1, 60, 100, 40, 20), Button(2, 150, 100, 40, 20)};   // 30 and 20 away
    d = Release(unequal, at, {0, 0}, SnapStrength::High);
    Check(d.state.snapped && d.state.target.id == 2, "the nearer of two wins");
    // The same control twice is one control, not a tie.
    const std::vector<SnapTarget> twice = {Button(1, 100, 100, 40, 20), Button(1, 100, 100, 40, 20)};
    d = Release(twice, {120, 130}, {0, -1});
    Check(d.state.snapped && d.state.target.id == 1, "a duplicate of the same control is not a tie");
    // Pointer on a button inside a bigger one: the smaller wins.
    const std::vector<SnapTarget> nested = {Button(1, 100, 100, 200, 100), Button(2, 120, 120, 40, 20)};
    d = Release(nested, {130, 130}, {1, 0});
    Check(d.state.snapped && d.state.target.id == 2, "on a button inside a bigger control: the button");
    // Same size, same place, different controls: a guess, so none.
    const std::vector<SnapTarget> stacked = {Button(1, 100, 100, 40, 20), Button(2, 100, 100, 40, 20, 2)};
    d = Release(stacked, {110, 110}, {1, 0});
    Check(!d.state.snapped, "two different controls of one size in one place: no guess");
    // Owners are different controls even with the same id.
    const std::vector<SnapTarget> owners = {Button(1, 100, 100, 40, 20, 1), Button(1, 100, 100, 40, 20, 2)};
    d = Release(owners, {110, 110}, {1, 0});
    Check(!d.state.snapped, "the same id under two owners is two controls");
    // Empty or inverted boxes are never targets.
    const std::vector<SnapTarget> flat = {Button(1, 100, 100, 0, 20), Button(2, 100, 100, 40, 0)};
    d = Release(flat, {100, 100}, {1, 0});
    Check(!d.state.snapped, "a box with no width or no height is not a target");
}

void TestRide() {
    const SnapTarget target = Button(7, 100, 100, 40, 20);
    SnapState on;
    on.snapped = true;
    on.target = target;
    const std::vector<SnapTarget> targets = {target};
    // Slow while on the button, free at full push.
    Check(StickSpeedFactor(on, {0.3f, 0}, SnapStrength::Medium) == 0.45f, "a gentle push on a button is slowed to 0.45");
    Check(StickSpeedFactor(on, {0.3f, 0}, SnapStrength::Low) == 0.7f && StickSpeedFactor(on, {0.3f, 0}, SnapStrength::High) == 0.3f,
          "0.7 at Low, 0.3 at High");
    Check(StickSpeedFactor(on, {0.9f, 0}, SnapStrength::Medium) == 1.0f, "a hard push is not slowed");
    Check(StickSpeedFactor(SnapState{}, {0.3f, 0}, SnapStrength::Medium) == 1.0f, "off a button: full speed");
    // Stays while inside.
    SnapDecision d = ChooseSnap(targets, {120, 110}, {0.3f, 0}, on, SnapStrength::Medium, SnapBlock::None);
    Check(d.state.snapped && d.event == SnapEvent::None, "inside the box and a gentle push: stays");
    // Leaves by distance: further than half the radius (14) from the edge.
    d = ChooseSnap(targets, {154, 110}, {0.3f, 0}, on, SnapStrength::Medium, SnapBlock::None);   // 14 right of the edge
    Check(d.state.snapped, "exactly half the radius out: still on");
    d = ChooseSnap(targets, {155, 110}, {0.3f, 0}, on, SnapStrength::Medium, SnapBlock::None);
    Check(!d.state.snapped && d.event == SnapEvent::Released && std::string(d.why) == "moved away", "past half the radius: let go");
    d = ChooseSnap(targets, {140, 110}, {0.3f, 0}, on, SnapStrength::Low, SnapBlock::None);
    Check(d.state.snapped, "Low: 0 away from the edge is on");
    d = ChooseSnap(targets, {149, 110}, {0.3f, 0}, on, SnapStrength::Low, SnapBlock::None);   // 9 out, half of 16 is 8
    Check(!d.state.snapped, "Low lets go sooner: half of 16");
    // Leaves by push.
    d = ChooseSnap(targets, {120, 110}, {0.66f, 0}, on, SnapStrength::Medium, SnapBlock::None);
    Check(!d.state.snapped && d.event == SnapEvent::Released && std::string(d.why) == "pushed on", "pushed past 0.65: let go");
    d = ChooseSnap(targets, {120, 110}, {0.65f, 0}, on, SnapStrength::Medium, SnapBlock::None);
    Check(d.state.snapped, "pushed exactly 0.65: still on");
    // The control went away.
    d = ChooseSnap({}, {120, 110}, kNoPush, on, SnapStrength::Medium, SnapBlock::None);
    Check(!d.state.snapped && d.event == SnapEvent::Released, "the control is gone: let go");
    // The control moved: the box follows.
    const std::vector<SnapTarget> moved = {Button(7, 110, 100, 40, 20)};
    d = ChooseSnap(moved, {120, 110}, kNoPush, on, SnapStrength::Medium, SnapBlock::None);
    Check(d.state.snapped && Near(d.state.target.box.left, 110.0f), "a control that moved: the snap follows its box");
    // A rest while on a button does not settle again, it already is.
    SnapState resting = on;
    resting.pushing = true;
    d = ChooseSnap(targets, {120, 110}, kNoPush, resting, SnapStrength::Medium, SnapBlock::None);
    Check(d.state.snapped && !d.glide, "rest on a button: no second glide");
}

void TestNever() {
    const std::vector<SnapTarget> targets = {Button(10, 100, 100, 40, 20)};
    for (const SnapBlock block : {SnapBlock::ToolArmed, SnapBlock::ButtonHeld, SnapBlock::Captured, SnapBlock::Typing}) {
        const SnapDecision d = Release(targets, {120, 110}, {1, 0}, SnapStrength::High, block);
        Check(!d.state.snapped && d.event == SnapEvent::None && !d.glide, "no snap while placing, holding a button, dragging or typing");
        Check(std::string(BlockWords(block)).size() > 0, "and the log has words for why");
        SnapState on;
        on.snapped = true;
        on.target = targets[0];
        const SnapDecision cleared = ChooseSnap(targets, {120, 110}, kNoPush, on, SnapStrength::Medium, block);
        Check(!cleared.state.snapped && cleared.event == SnapEvent::Cleared, "and a snap in place is cleared");
    }
    Check(std::string(BlockWords(SnapBlock::None)).empty(), "no block, no words");
}

void TestGlideAndScreen() {
    const Vec2 from{10, 10}, to{110, 60};
    Vec2 at = GlidePoint(from, to, 0, 80);
    Check(Near(at.x, 10) && Near(at.y, 10), "a glide starts where it was");
    at = GlidePoint(from, to, 40, 80);
    Check(Near(at.x, 60) && Near(at.y, 35), "halfway through it is halfway there");
    at = GlidePoint(from, to, 80, 80);
    Check(Near(at.x, 110) && Near(at.y, 60), "at 80 ms it is there");
    at = GlidePoint(from, to, 500, 80);
    Check(Near(at.x, 110) && Near(at.y, 60), "and stays");
    float last = 0.0f;
    bool rising = true;
    for (std::uint32_t t = 0; t <= 80; t += 8) {
        const Vec2 step = GlidePoint(from, to, t, 80);
        rising = rising && step.x >= last;
        last = step.x;
    }
    Check(rising, "it never goes backwards");
    Check(Near(GlidePoint(from, to, 10, 0).x, 110), "a zero-length glide is a jump");

    const std::vector<SnapTarget> all = {Button(1, 10, 10, 20, 20), Button(2, -50, 10, 20, 20), Button(3, 1250, 770, 40, 40), Button(4, 100, 900, 20, 20)};
    const std::vector<SnapTarget> shown = OnScreen(all, 1280, 800);
    Check(shown.size() == 2 && shown[0].id == 1 && shown[1].id == 3, "only controls whose centre is in the window count");
    Check(OnScreen({}, 1280, 800).empty(), "no controls, none on screen");
}

void TestSource() {
    constexpr std::uint32_t kEcho = kSourceEchoMs, kBack = kSwitchBackDwellMs;
    Check(kSourceEchoMs == 60 && kSwitchBackDwellMs == 250 && kMouseMovePoints == 12.0f && kMouseMoveWindowMs == 200,
          "the plan's numbers: 60 ms echo, 250 ms dwell, 12 points in 200 ms");
    // A real key switches a controller's display to the keyboard and mouse.
    SourceTracker t;
    t.NoteController(1000);
    Check(t.Current() == InputSource::Controller, "pad input: controller");
    Check(t.NoteKeyOrClick(1000 + kEcho - 1) == RealInput::Echo && t.Current() == InputSource::Controller, "a key 59 ms after pad input is an echo: no switch");
    Check(t.NoteKeyOrClick(1000 + kEcho) == RealInput::Ignored && t.Current() == InputSource::Controller,
          "a key 60 ms after pad input is real, but inside the dwell after the switch to controller: ignored");
    Check(t.NoteKeyOrClick(1000 + kBack - 1) == RealInput::Ignored, "still inside the 250 ms dwell");
    Check(t.NoteKeyOrClick(1000 + kBack) == RealInput::Switched && t.Current() == InputSource::KeyboardMouse, "a key 250 ms after: the keyboard and mouse");
    Check(t.NoteKeyOrClick(5000) == RealInput::Already, "more keys change nothing");
    // And back, only for real pad input and only after the dwell.
    Check(!t.NoteController(1000 + kBack + kBack - 1) && t.Current() == InputSource::KeyboardMouse, "pad input inside the dwell does not take it back");
    Check(t.NoteController(1000 + kBack + kBack) && t.Current() == InputSource::Controller, "after the dwell it does");
    // Mouse motion: 12 points within 200 ms.
    SourceTracker m;
    m.NoteController(0);
    const std::uint32_t t0 = 10000;
    Check(m.NoteMouseMove(t0, 5.0f) == RealInput::Ignored && m.Current() == InputSource::Controller, "5 points: a nudge");
    Check(m.NoteMouseMove(t0 + 50, 6.0f) == RealInput::Ignored, "11 points: still a nudge");
    Check(m.NoteMouseMove(t0 + 100, 1.0f) == RealInput::Switched && m.Current() == InputSource::KeyboardMouse, "12 points within 200 ms: a real move");
    SourceTracker slow;
    slow.NoteController(0);
    bool switched = false;
    for (std::uint32_t at = 10000; at < 12000; at += 250) switched = switched || slow.NoteMouseMove(at, 5.0f) == RealInput::Switched;
    Check(!switched && slow.Current() == InputSource::Controller, "5 points every 250 ms never adds up: a slow drift is not use");
    SourceTracker jitter;
    jitter.NoteController(0);
    switched = false;
    for (std::uint32_t at = 10000; at < 20000; at += 20) switched = switched || jitter.NoteMouseMove(at, 0.5f) == RealInput::Switched;
    Check(!switched, "half a point every 20 ms is 5 in 200 ms: jitter is not use");
    // Steam's desktop layout echoing the pad as mouse motion.
    SourceTracker e;
    e.NoteController(20000);
    Check(e.NoteMouseMove(20030, 40.0f) == RealInput::Echo && e.Current() == InputSource::Controller, "a big move 30 ms after pad input is an echo");
    // A finger always wins at once, and the keyboard and mouse after it.
    SourceTracker f;
    f.NoteController(0);
    f.NoteKeyOrClick(1000);
    Check(f.Current() == InputSource::KeyboardMouse, "keyboard and mouse");
    Check(f.NoteTouch(1100) && f.Current() == InputSource::Touch, "a finger takes it at once");
    Check(!f.NoteController(1200) && f.Current() == InputSource::Touch, "and the controller waits out the touch dwell");
    Check(f.NoteKeyOrClick(1300) == RealInput::Switched && f.Current() == InputSource::KeyboardMouse, "the keyboard and mouse after a finger switch at once");
    // Flip-flop: pad and trackpad used together never flip faster than the dwell.
    SourceTracker both;
    both.NoteController(0);
    int flips = 0;
    InputSource last = both.Current();
    for (std::uint32_t at = 1000; at < 6000; at += 16) {
        both.NoteController(at);
        both.NoteMouseMove(at + 5, 3.0f);   // 5 ms after the pad: an echo
        if (both.Current() != last) {
            ++flips;
            last = both.Current();
        }
    }
    Check(flips == 0 && both.Current() == InputSource::Controller, "a trackpad echoing pad input never takes the display");
    SourceTracker alt;
    alt.NoteController(0);
    flips = 0;
    last = alt.Current();
    for (std::uint32_t at = 1000; at < 6000; at += 100) {   // a pad event, then a real key 100 ms later, forever
        alt.NoteController(at);
        alt.NoteKeyOrClick(at + 70);
        if (alt.Current() != last) {
            ++flips;
            last = alt.Current();
        }
    }
    Check(flips <= 5000 / 250, "alternating pad and keys flips no faster than the 250 ms dwell");
    // Reset.
    alt.Reset();
    Check(alt.Current() == InputSource::Touch, "reset goes back to touch");
}

void TestIdentity() {
    PadIdentity pad;
    pad.name = "Steam Deck";
    pad.vendor = 0x28de;
    pad.product = 0x1205;
    pad.type = 0;
    pad.steamHandle = false;
    pad.steamDeck = "1";
    pad.desktop = "KDE";
    const std::string line = DescribePad(pad);
    Check(line == "pad: Steam Deck vid:pid=28de:1205 type=0 steam_handle=0 env SteamDeck=1 SteamGamepadUI=unset desktop=KDE ignore_devices=unset",
          "the identity line names the ids, the handle and Steam's environment");
    pad.vendor = 0x28de;
    pad.product = 0x11ff;
    pad.steamHandle = true;
    pad.steamGamepadUi = "1";
    pad.ignoreDevicesSet = true;
    const std::string virtualPad = DescribePad(pad);
    Check(virtualPad.find("vid:pid=28de:11ff") != std::string::npos && virtualPad.find("steam_handle=1") != std::string::npos &&
              virtualPad.find("SteamGamepadUI=1") != std::string::npos && virtualPad.find("ignore_devices=set") != std::string::npos,
          "Steam's virtual pad reads differently from the raw Deck");
    Check(line != virtualPad, "so the two cases are told apart");
    PadIdentity empty;
    const std::string bare = DescribePad(empty);
    Check(bare.find("a gamepad") != std::string::npos && bare.find("0000:0000") != std::string::npos, "a pad with no name or ids still reads");
}

}  // namespace

int main() {
    TestNumbers();
    TestSettle();
    TestDirectionAndTies();
    TestRide();
    TestNever();
    TestGlideAndScreen();
    TestSource();
    TestIdentity();
    std::printf("controller snap: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
