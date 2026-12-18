// The snapping pointer and the keyboard-and-mouse guarantee through the real run loop (UGamework::Run), with the game's controls
// replaced by a fake list. The first half is what the pointer does with a pad; the second half is what the layer must NOT do:
//  - a keyboard and mouse run comes out identical with the layer off, on with no pad, and on with a pad that nobody touches;
//  - a real key, press, wheel step or mouse move ends the snap and its ring the same pass, and the pad's snap stays off until the
//    pad is used again.
// No game data, no game art.
#include "controller_harness.h"

namespace {

using tpw::touch::Box;

// The fake game screen: one wide button right of where the pointer starts, and what the game says about the pointer.
ctl::SnapBlock gBlock = ctl::SnapBlock::None;
int gAsked = 0;   // how many times the layer asked the game for its controls

void UseFakeScreen(const std::vector<ctl::SnapTarget>& targets, ctl::SnapBlock block = ctl::SnapBlock::None) {
    static std::vector<ctl::SnapTarget> held;
    held = targets;
    gBlock = block;
    gAsked = 0;
    ctl::gSnapWorld = [](ctl::SnapWorld& world) {
        ++gAsked;
        world.targets = held;
        world.block = gBlock;
        return true;
    };
}

ctl::SnapTarget Button(int id, float left, float top, float width, float height) {
    ctl::SnapTarget target;
    target.box = {left, top, left + width, top + height};
    target.owner = 1;
    target.id = id;
    target.kind = 2;
    return target;
}

constexpr float kStartX = 100, kStartY = 100;              // where a real mouse puts the pointer first
constexpr float kButtonLeft = 130, kButtonTop = 80, kButtonWide = 200, kButtonHigh = 50;   // centre (230,105)
constexpr float kCentreX = kButtonLeft + kButtonWide * 0.5f, kCentreY = kButtonTop + kButtonHigh * 0.5f;

// How the recorder names a window point: the game's own pixels, through the fit. Measured, not computed, so the tests do not
// depend on the window's size.
std::string Named(float x, float y) {
    ResetWorld();
    Recorder probe;
    probe.onPass = [x, y](int pass) {
        if (pass == 1) PushMouse(SDL_EVENT_MOUSE_MOTION, 1, x, y, 5);
    };
    Run(probe, 4);
    for (const std::string& line : probe.log)
        if (line.rfind("move", 0) == 0) return PointOf(line);
    return "";
}

std::string LastMove(const Recorder& game) {
    for (size_t i = game.log.size(); i > 0; --i)
        if (game.log[i - 1].rfind("move", 0) == 0) return PointOf(game.log[i - 1]);
    return "";
}

// Everything the display shows that the layer could touch.
std::string Digest(const tpw::touch::OverlayState& o) {
    char text[200];
    std::snprintf(text, sizeof text, "chips=%d strip=%d hint=%d guide=%d keyboard=%d ring=%d box=%.1f,%.1f,%.1f,%.1f", o.chipsVisible, o.stripVisible,
                  o.hintVisible, o.guideVisible, o.keyboardAsked, o.focusVisible, static_cast<double>(o.focusBox.left),
                  static_cast<double>(o.focusBox.top), static_cast<double>(o.focusBox.right), static_cast<double>(o.focusBox.bottom));
    return text;
}

constexpr int kPassMs = 40;   // a pass is this long, so the 80 ms glide and the 250 ms dwell take real passes

// ---- the pad: settle, ride, let go ----

void TestSettle() {
    const std::string start = Named(kStartX, kStartY), centre = Named(kCentreX, kCentreY);
    Check(!start.empty() && !centre.empty() && start != centre, "the test can name the start and the button's centre");

    ResetWorld();
    ctl::gLogOn = true;
    UseFakeScreen({Button(42, kButtonLeft, kButtonTop, kButtonWide, kButtonHigh)});
    Recorder game;
    std::string ringDuring, ringAfter, ringBeforeRest;
    bool snappedFlag = false;
    RunScript(game, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, kStartX, kStartY, 5); PushPadAdded(); }},
                     {3, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767); }},
                     {6, [&] { ringBeforeRest = Digest(tpw::touch::Overlay()); PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 0); }},
                     {7, [&] { ringDuring = Digest(tpw::touch::Overlay()); }},
                     {11, [&] { ringAfter = Digest(tpw::touch::Overlay()); snappedFlag = tpw::touch::Overlay().focusVisible; }}}, 13, kPassMs);
    Check(ringBeforeRest.find("ring=0") != std::string::npos, "while the stick is pushed there is no ring: free movement");
    Check(ringDuring.find("ring=1") != std::string::npos, "the stick let go near a button: the ring shows at once");
    Check(snappedFlag && ringAfter.find("ring=1") != std::string::npos, "and stays");
    Check(LastMove(game) == centre, "the pointer ends on the button's centre");
    Check(gAsked >= 1 && gAsked <= 14, "the game's controls are asked for only around a rest and while on a button");
    Check(HasLog("snap: to id=42"), "the log says where it settled");
    Check(ringAfter.find("box=130.0,80.0,330.0,130.0") != std::string::npos, "the ring is the button's box in window points");

    // A click after the settle lands on the button's centre.
    ResetWorld();
    UseFakeScreen({Button(42, kButtonLeft, kButtonTop, kButtonWide, kButtonHigh)});
    Recorder click;
    RunScript(click, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, kStartX, kStartY, 5); PushPadAdded(); }},
                      {3, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767); }},
                      {6, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 0); }},
                      {11, [] { PushButton(SDL_GAMEPAD_BUTTON_SOUTH, true); }},
                      {13, [] { PushButton(SDL_GAMEPAD_BUTTON_SOUTH, false); }}}, 16, kPassMs);
    bool onCentre = false;
    for (const std::string& line : click.log)
        if (line.rfind("down 0", 0) == 0 && PointOf(line) == centre) onCentre = true;
    Check(onCentre, "A after a settle clicks the button's centre");

    // Nothing near: the pointer stays where the stick left it.
    ResetWorld();
    UseFakeScreen({Button(7, 380, 200, 10, 10)});
    Recorder far;
    std::string ringFar;
    RunScript(far, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, kStartX, kStartY, 5); PushPadAdded(); }},
                    {3, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767); }},
                    {5, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 0); }},
                    {10, [&] { ringFar = Digest(tpw::touch::Overlay()); }}}, 12, kPassMs);
    Check(ringFar.find("ring=0") != std::string::npos && LastMove(far) != centre, "no button near: the pointer stays, no ring");

    // Snap off in the Settings: free movement as before.
    ResetWorld();
    ctl::gSettings.snapToButtons = false;
    UseFakeScreen({Button(42, kButtonLeft, kButtonTop, kButtonWide, kButtonHigh)});
    Recorder off;
    std::string ringOff;
    RunScript(off, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, kStartX, kStartY, 5); PushPadAdded(); }},
                    {3, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767); }},
                    {6, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 0); }},
                    {11, [&] { ringOff = Digest(tpw::touch::Overlay()); }}}, 13, kPassMs);
    Check(ringOff.find("ring=0") != std::string::npos && LastMove(off) != centre && gAsked == 0,
          "Snap pointer to buttons off: no snap, no ring, and the game is never asked");
}

void TestLetGo() {
    ResetWorld();
    UseFakeScreen({Button(42, kButtonLeft, kButtonTop, kButtonWide, kButtonHigh)});
    ctl::gLogOn = true;
    Recorder game;
    std::string onButton, afterPush;
    RunScript(game, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, kStartX, kStartY, 5); PushPadAdded(); }},
                     {3, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767); }},
                     {5, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 0); }},
                     {10, [&] { onButton = Digest(tpw::touch::Overlay()); PushAxis(SDL_GAMEPAD_AXIS_LEFTY, 32767); }},   // a hard push down
                     {12, [&] { afterPush = Digest(tpw::touch::Overlay()); }}}, 14, kPassMs);
    Check(onButton.find("ring=1") != std::string::npos, "snapped");
    Check(afterPush.find("ring=0") != std::string::npos && HasLog("snap: released (pushed on)"), "a hard push lets go: the ring goes, the log says why");
}

void TestNever() {
    const std::string centre = Named(kCentreX, kCentreY);
    for (const ctl::SnapBlock block : {ctl::SnapBlock::ToolArmed, ctl::SnapBlock::Captured, ctl::SnapBlock::Typing}) {
        ResetWorld();
        ctl::gLogOn = true;
        UseFakeScreen({Button(42, kButtonLeft, kButtonTop, kButtonWide, kButtonHigh)}, block);
        Recorder game;
        std::string ring;
        RunScript(game, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, kStartX, kStartY, 5); PushPadAdded(); }},
                         {3, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767); }},
                         {6, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 0); }},
                         {11, [&] { ring = Digest(tpw::touch::Overlay()); }}}, 13, kPassMs);
        Check(ring.find("ring=0") != std::string::npos && LastMove(game) != centre,
              "no snap while placing, dragging or typing: the game's answer keeps the pointer free");
        Check(HasLog("snap: none (") , "and the log says so");
    }
    // A pad button holding the pointer (a drag with A held): no snap on the stick's rest.
    ResetWorld();
    UseFakeScreen({Button(42, kButtonLeft, kButtonTop, kButtonWide, kButtonHigh)});
    Recorder game;
    std::string ring;
    RunScript(game, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, kStartX, kStartY, 5); PushPadAdded(); }},
                     {3, [] { PushButton(SDL_GAMEPAD_BUTTON_SOUTH, true); }},
                     {4, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767); }},
                     {7, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 0); }},
                     {12, [&] { ring = Digest(tpw::touch::Overlay()); PushButton(SDL_GAMEPAD_BUTTON_SOUTH, false); }}}, 14, kPassMs);
    Check(ring.find("ring=0") != std::string::npos && LastMove(game) != centre, "no snap while a pad button holds the pointer (a drag)");
}

// ---- the keyboard and mouse: nothing of the layer ----

// The same real keyboard and mouse session: moves, presses, a wheel step, keys.
void KeyboardAndMouseSession(Recorder& game, bool padAttached) {
    const auto at = [](float x, float y) { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, x, y, 30); };
    std::initializer_list<std::pair<int, std::function<void()>>> script = {
        {1, [=] { if (padAttached) PushPadAdded(); at(60, 60); }},
        {2, [=] { at(90, 70); }},
        {3, [=] { PushMouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 1, 90, 70); }},
        {4, [=] { PushMouse(SDL_EVENT_MOUSE_BUTTON_UP, 1, 90, 70); at(140, 100); }},
        {5, [=] { PushWheel(1); PushKey(SDLK_A, true); }},
        {6, [=] { PushKey(SDLK_A, false); at(200, 120); }},
        {7, [=] { at(230, 105); }},   // right over the fake button
        {8, [=] { at(231, 106); }},
        {9, [=] { PushMouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 1, 231, 106); }},
        {10, [=] { PushMouse(SDL_EVENT_MOUSE_BUTTON_UP, 1, 231, 106); }},
    };
    RunScript(game, script, 14, kPassMs);
}

struct Outcome {
    std::vector<std::string> log;
    std::vector<KeyCall> keys;
    std::string overlay;
    std::vector<std::pair<float, float>> camera;
    int asked = 0;
};

Outcome RunSession(bool layerOn, bool padAttached, bool snapOn = true) {
    ResetWorld();
    ctl::gEnabled = layerOn;
    ctl::gSettings.snapToButtons = snapOn;
    UseFakeScreen({Button(42, kButtonLeft, kButtonTop, kButtonWide, kButtonHigh)});
    Recorder game;
    KeyboardAndMouseSession(game, padAttached);
    Outcome out;
    out.log = game.log;
    out.keys = keys;
    out.overlay = Digest(tpw::touch::Overlay());
    out.camera = game.cameraAxes;
    out.asked = gAsked;
    return out;
}

void TestKeyboardAndMouseIdentical() {
    const Outcome off = RunSession(false, false);
    const Outcome noPad = RunSession(true, false);
    const Outcome idlePad = RunSession(true, true);
    Check(off.log.size() >= 8, "the keyboard and mouse session reaches the game (a positive control: the recording is not empty)");
    Check(off.log == noPad.log, "keyboard and mouse: layer on with no pad is the same as the layer off (what reaches the game)");
    Check(off.log == idlePad.log, "keyboard and mouse: layer on with an idle pad is the same as the layer off (what reaches the game)");
    Check(off.keys == noPad.keys && off.keys == idlePad.keys && off.keys.empty(), "no key is injected, ever");
    Check(off.overlay == noPad.overlay && off.overlay == idlePad.overlay && off.overlay.find("ring=0") != std::string::npos,
          "the display is the same: no ring, no guide, no chips");
    Check(off.camera == noPad.camera && off.camera == idlePad.camera, "the camera's axes are the same: at rest");
    Check(off.asked == 0 && noPad.asked == 0 && idlePad.asked == 0, "the game's controls are never even read for a keyboard and mouse player");
    // With the snap switched off too, still the same.
    const Outcome idleNoSnap = RunSession(true, true, false);
    Check(idleNoSnap.log == off.log && idleNoSnap.overlay == off.overlay, "an idle pad with the snap off: the same");
    // The positive control for the identity test: a real pad stick DOES change what reaches the game.
    ResetWorld();
    UseFakeScreen({Button(42, kButtonLeft, kButtonTop, kButtonWide, kButtonHigh)});
    Recorder moved;
    PushPadAdded();
    RunScript(moved, {{1, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767); }}, {4, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 0); }}}, 10, kPassMs);
    Check(moved.log != off.log && !moved.log.empty(), "positive control: a pad stick does change what the game gets");
}

void TestKeyboardAndMouseTakesOver() {
    const std::string centre = Named(kCentreX, kCentreY);
    // Snapped, then a real mouse move: ring off the same pass, no more injected motion.
    ResetWorld();
    ctl::gLogOn = true;
    UseFakeScreen({Button(42, kButtonLeft, kButtonTop, kButtonWide, kButtonHigh)});
    Recorder game;
    std::string snapped, afterMove, afterKey;
    size_t movesBefore = 0, movesAfter = 0;
    int clicksAfter = 0;
    RunScript(game, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, kStartX, kStartY, 5); PushPadAdded(); }},
                     {3, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767); }},
                     {5, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 0); }},
                     {9, [&] { snapped = Digest(tpw::touch::Overlay()); movesBefore = game.log.size(); }},
                     {10, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, 40, 40, 30); }},   // 30 points, long after the pad
                     {11, [&] {
                          afterMove = Digest(tpw::touch::Overlay());
                          movesAfter = game.log.size();
                      }},
                     {14, [&] { afterKey = Digest(tpw::touch::Overlay()); }}}, 16, kPassMs);
    Check(snapped.find("ring=1") != std::string::npos, "the pad snapped");
    Check(afterMove.find("ring=0") != std::string::npos, "a real mouse move: the ring is gone in the pass it arrives");
    Check(!ctl::ControllerInUse(), "and the controller is no longer the display's input");
    Check(HasLog("source: controller -> keyboard and mouse (mouse moved)") && HasLog("snap: cleared"), "the log says so");
    Check(movesAfter == movesBefore + 1, "the only move after it is the real mouse's own: nothing injected");
    for (const std::string& line : game.log) clicksAfter += line.rfind("down", 0) == 0 ? 1 : 0;
    Check(clicksAfter == 0 && keys.empty(), "no click and no key came out of it");
    Check(afterKey.find("ring=0") != std::string::npos, "and it stays off");

    // A real key, a real press and a wheel step each hand it over too (a nudge below 12 points does not).
    struct Case { const char* name; std::function<void()> push; bool hands; };
    const Case cases[] = {
        {"a real key", [] { PushKey(SDLK_A, true); }, true},
        {"a real mouse press", [] { PushMouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 1, 150, 150); }, true},
        {"a real wheel step", [] { PushWheel(1); }, true},
        {"a nudge of 5 points", [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, 150, 150, 5); }, false},
        {"a move of 12 points", [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, 150, 150, 12); }, true},
    };
    for (const Case& c : cases) {
        ResetWorld();
        UseFakeScreen({Button(42, kButtonLeft, kButtonTop, kButtonWide, kButtonHigh)});
        Recorder g;
        std::string after;
        bool inUseBefore = false, inUseAfter = false;
        RunScript(g, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, kStartX, kStartY, 5); PushPadAdded(); }},
                      {3, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767); }},
                      {5, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 0); }},
                      {9, [&] { inUseBefore = ctl::ControllerInUse(); AdvanceMs(300); c.push(); }},
                      {10, [&] { after = Digest(tpw::touch::Overlay()); inUseAfter = ctl::ControllerInUse(); }}}, 12, kPassMs);
        const std::string label = std::string(c.name) + (c.hands ? " hands the display back to the keyboard and mouse" : " does not");
        // (A nudge still moves the real pointer, so the snapped button is let go; the display stays the controller's.)
        Check(inUseBefore && (inUseAfter != c.hands) && (!c.hands || after.find("ring=0") != std::string::npos), label.c_str());
    }

    // Right after the switch (inside the 250 ms dwell) the stick is a pad input again but cannot take the display back, so no snap.
    ResetWorld();
    UseFakeScreen({Button(42, kButtonLeft, kButtonTop, kButtonWide, kButtonHigh)});
    Recorder quick;
    std::string ringQuick;
    bool backInUse = false;
    RunScript(quick, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, kStartX, kStartY, 5); PushPadAdded(); }},
                      {3, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767); }},
                      {5, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 0); }},
                      {9, [] { AdvanceMs(300); PushKey(SDLK_A, true); }},
                      {10, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767); }},   // inside the dwell after the key
                      {11, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 0); }},
                      {13, [&] { ringQuick = Digest(tpw::touch::Overlay()); backInUse = ctl::ControllerInUse(); }}}, 15, kPassMs);
    Check(ringQuick.find("ring=0") != std::string::npos && !backInUse, "a pad nudge inside the dwell after a key does not snap and does not take the display");

    // Real pad input after the dwell: the controller is back, and snapping works again.
    ResetWorld();
    UseFakeScreen({Button(42, kButtonLeft, kButtonTop, kButtonWide, kButtonHigh)});
    Recorder back;
    std::string ringBack;
    RunScript(back, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, kStartX, kStartY, 5); PushPadAdded(); }},
                     {3, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767); }},
                     {5, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 0); }},
                     {9, [] { AdvanceMs(300); PushKey(SDLK_A, true); }},
                     {11, [] { AdvanceMs(300); PushMouse(SDL_EVENT_MOUSE_MOTION, 1, kStartX, kStartY, 20); }},
                     {13, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767); }},
                     {15, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 0); }},
                     {21, [&] { ringBack = Digest(tpw::touch::Overlay()); }}}, 23, kPassMs);
    Check(ringBack.find("ring=1") != std::string::npos, "pad input after the dwell takes the display back and the snap works again");
}

void TestUnplugClears() {
    ResetWorld();
    UseFakeScreen({Button(42, kButtonLeft, kButtonTop, kButtonWide, kButtonHigh)});
    Recorder game;
    std::string snapped, unplugged;
    bool inUseAfter = true;
    RunScript(game, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, kStartX, kStartY, 5); PushPadAdded(); }},
                     {3, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767); }},
                     {5, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 0); }},
                     {9, [&] { snapped = Digest(tpw::touch::Overlay()); PushPadRemoved(); }},
                     {11, [&] { unplugged = Digest(tpw::touch::Overlay()); inUseAfter = ctl::ControllerInUse(); }}}, 13, kPassMs);
    Check(snapped.find("ring=1") != std::string::npos, "snapped before the pad goes");
    Check(unplugged.find("ring=0") != std::string::npos && !inUseAfter, "unplugging the pad clears the ring and the source");
}

void TestIdentityLine() {
    ResetWorld();
    Recorder game;
    PushPadAdded();
    Run(game, 4);
    Check(HasLog("connected (1 connected)"), "a pad coming is logged, as before");
    bool identity = false, steamWords = false;
    for (const std::string& line : logLines) {
        if (line.find("pad: ") != std::string::npos && line.find("vid:pid=") != std::string::npos && line.find("steam_handle=") != std::string::npos &&
            line.find("SteamDeck=") != std::string::npos && line.find("ignore_devices=") != std::string::npos)
            identity = true;
        if (line.find("Steam Input's own") != std::string::npos) steamWords = true;
    }
    Check(identity, "and so is its identity: ids, Steam handle, Steam's environment");
    Check(!steamWords, "the unreliable 'Steam Input's own' guess is gone");
    int identityLines = 0;
    for (const std::string& line : logLines) identityLines += line.find("pad: ") != std::string::npos ? 1 : 0;
    ResetWorld();
    Recorder again;
    Run(again, 8);
    Check(identityLines == 1 && logLines.empty(), "one identity line a pad, and none with no pad");
}


// ---- round a panel, a dialog and the lobby ----

// What the fake game says: the controls (and the open panel's own), whether a panel or the lobby is up, and the keys it was sent.
struct FakeWorld {
    std::vector<ctl::SnapTarget> targets, panel;
    bool uiOpen = false, lobby = false;
    ctl::SnapBlock block = ctl::SnapBlock::None;
};
FakeWorld gWorld;
std::vector<ctl::UiKey> gUiKeys;

void UseWorld(const FakeWorld& world) {
    gWorld = world;
    gAsked = 0;
    gUiKeys.clear();
    ctl::gSnapWorld = [](ctl::SnapWorld& out) {
        ++gAsked;
        out.block = gWorld.block;
        out.uiOpen = gWorld.uiOpen;
        out.lobby = gWorld.lobby;
        if (out.needTargets) {
            out.targets = gWorld.targets;
            out.panel = gWorld.panel;
        }
        return true;
    };
    ctl::gUiKey = [](ctl::UiKey key) { gUiKeys.push_back(key); };
}

// Three buttons in a row: centres (90,115), (190,115), (290,115).
std::vector<ctl::SnapTarget> Row3() { return {Button(1, 60, 100, 60, 30), Button(2, 160, 100, 60, 30), Button(3, 260, 100, 60, 30)}; }
constexpr float kRowY = 115;

int CountWheel(const Recorder& game) { return Count(game.log, "wheel"); }
bool Mentions(const Recorder& game, const std::string& point, const char* prefix) {
    for (const std::string& line : game.log)
        if (line.rfind(prefix, 0) == 0 && PointOf(line) == point) return true;
    return false;
}
bool RingIs(const char* box) { return Digest(tpw::touch::Overlay()).find(box) != std::string::npos; }

void TestDpadStepsInAPanel() {
    const std::string one = Named(90, kRowY), two = Named(190, kRowY), three = Named(290, kRowY);
    ResetWorld();
    ctl::gLogOn = true;
    FakeWorld world;
    world.uiOpen = true;
    world.targets = Row3();
    UseWorld(world);
    Recorder game;
    std::string afterFirst, afterSecond, afterEdge, afterBack;
    RunScript(game, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, 90, kRowY, 5); PushPadAdded(); }},
                     {3, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true); }},
                     {4, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, false); }},
                     {5, [&] { afterFirst = Digest(tpw::touch::Overlay()); PushButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true); }},
                     {6, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, false); }},
                     {7, [&] { afterSecond = Digest(tpw::touch::Overlay()); PushButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true); }},
                     {8, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, false); }},
                     {9, [&] { afterEdge = Digest(tpw::touch::Overlay()); PushButton(SDL_GAMEPAD_BUTTON_DPAD_LEFT, true); }},
                     {10, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_LEFT, false); }},
                     {11, [&] { afterBack = Digest(tpw::touch::Overlay()); }}}, 13, kPassMs);
    Check(afterFirst.find("ring=1") != std::string::npos && afterFirst.find("box=160.0,100.0,220.0,130.0") != std::string::npos,
          "in a panel the D-pad steps to the next button: the ring is on it");
    Check(afterSecond.find("box=260.0,100.0,320.0,130.0") != std::string::npos, "and the next");
    Check(afterEdge.find("box=260.0,100.0,320.0,130.0") != std::string::npos && HasLog("dpad: nothing right"), "at the end of the row it stays, and the log says so");
    Check(afterBack.find("box=160.0,100.0,220.0,130.0") != std::string::npos, "left goes back");
    Check(Mentions(game, two, "move") && Mentions(game, three, "move") && CountWheel(game) == 0 && keys.empty(), "the pointer moved to each centre and nothing zoomed or turned");
    (void)one;

    // Held: it repeats after 350 ms.
    ResetWorld();
    UseWorld(world);
    Recorder held;
    std::string heldRing;
    RunScript(held, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, 90, kRowY, 5); PushPadAdded(); }},
                     {3, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true); }},
                     {5, [&] { heldRing = Digest(tpw::touch::Overlay()); }},
                     {15, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, false); }},
                     {17, [&] { }}}, 18, kPassMs);
    Check(heldRing.find("box=160.0,100.0,220.0,130.0") != std::string::npos, "held: first the next button");
    Check(RingIs("box=260.0,100.0,320.0,130.0"), "held longer: it repeats to the one after");

    // The pad's A then clicks the centre of the button it stepped to.
    ResetWorld();
    UseWorld(world);
    Recorder click;
    RunScript(click, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, 90, kRowY, 5); PushPadAdded(); }},
                      {3, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true); }},
                      {4, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, false); }},
                      {6, [] { PushButton(SDL_GAMEPAD_BUTTON_SOUTH, true); }},
                      {8, [] { PushButton(SDL_GAMEPAD_BUTTON_SOUTH, false); }}}, 11, kPassMs);
    Check(Mentions(click, two, "down 0"), "A after a step clicks the stepped-to button's centre");

    // Text entry: stepping still works while a text box has the keys.
    ResetWorld();
    FakeWorld typing = world;
    typing.block = ctl::SnapBlock::Typing;
    UseWorld(typing);
    Recorder type;
    std::string typingRing;
    RunScript(type, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, 90, kRowY, 5); PushPadAdded(); }},
                     {3, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true); }},
                     {4, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, false); }},
                     {7, [&] { typingRing = Digest(tpw::touch::Overlay()); }}}, 9, kPassMs);
    Check(typingRing.find("ring=1") != std::string::npos && Mentions(type, two, "move"), "while a text box has the keys the D-pad still steps between the buttons, and the ring stays");

    // Not while placing, or while A holds the pointer: the D-pad keeps its old job.
    for (const bool placing : {true, false}) {
        ResetWorld();
        FakeWorld blocked = world;
        if (placing) blocked.block = ctl::SnapBlock::ToolArmed;
        UseWorld(blocked);
        Recorder old;
        RunScript(old, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, 90, kRowY, 5); PushPadAdded(); }},
                        {3, [placing] { if (!placing) PushButton(SDL_GAMEPAD_BUTTON_SOUTH, true); PushButton(SDL_GAMEPAD_BUTTON_DPAD_UP, true); }},
                        {4, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_UP, false); }},
                        {6, [placing] { if (!placing) PushButton(SDL_GAMEPAD_BUTTON_SOUTH, false); }}}, 9, kPassMs);
        Check(CountWheel(old) >= 1 && !Mentions(old, two, "move"), placing ? "placing: the D-pad up still zooms" : "A held (a drag): the D-pad up still zooms");
    }

    // The snap setting off: the pointer keeps its old D-pad.
    ResetWorld();
    ctl::gSettings.snapToButtons = false;
    UseWorld(world);
    Recorder snapOff;
    RunScript(snapOff, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, 90, kRowY, 5); PushPadAdded(); }},
                        {3, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_UP, true); }},
                        {4, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_UP, false); }}}, 7, kPassMs);
    Check(CountWheel(snapOff) >= 1 && !Mentions(snapOff, two, "move"), "Snap pointer to buttons off: the D-pad zooms as before");
}

void TestDpadInTheBarePark() {
    ResetWorld();
    FakeWorld world;   // nothing open
    world.targets = Row3();
    UseWorld(world);
    Recorder game;
    RunScript(game, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, 90, kRowY, 5); PushPadAdded(); }},
                     {3, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_UP, true); }},
                     {4, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_UP, false); PushButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true); }},
                     {6, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, false); }}}, 9, kPassMs);
    const auto turned = [&] {
        for (const KeyCall& call : keys)
            if (call.phase == ctl::KeyPhase::Down) return true;
        return false;
    }();
    Check(CountWheel(game) >= 1 && turned && gUiKeys.empty(), "no panel open: the D-pad up zooms and the right turns the camera, as before");
}

void TestBClosesAPanel() {
    ResetWorld();
    FakeWorld world;
    world.uiOpen = true;
    world.targets = Row3();
    UseWorld(world);
    Recorder game;
    RunScript(game, {{1, [] { PushPadAdded(); }},
                     {3, [] { PushButton(SDL_GAMEPAD_BUTTON_EAST, true); }},
                     {4, [] { PushButton(SDL_GAMEPAD_BUTTON_EAST, false); }}}, 7, kPassMs);
    Check(gUiKeys.size() == 1 && gUiKeys[0] == ctl::UiKey::Escape && keys.empty(), "B with a panel or dialog open sends Escape to the interface and not the game's Cancel key");

    for (const char* what : {"nothing open", "placing"}) {
        ResetWorld();
        FakeWorld other;
        other.uiOpen = what[0] == 'p';
        if (what[0] == 'p') other.block = ctl::SnapBlock::ToolArmed;
        UseWorld(other);
        Recorder old;
        RunScript(old, {{1, [] { PushPadAdded(); }},
                        {3, [] { PushButton(SDL_GAMEPAD_BUTTON_EAST, true); }},
                        {4, [] { PushButton(SDL_GAMEPAD_BUTTON_EAST, false); }}}, 7, kPassMs);
        Check(gUiKeys.empty() && keys.size() == 1 && keys[0].table == KeyTable::Game && keys[0].key == 27, what[0] == 'p' ? "placing: B stays the game's Cancel" : "nothing open: B stays the game's Cancel");
    }

    // B remapped to something else is not a close.
    ResetWorld();
    ctl::gSettings.slots[1] = ctl::Action::Map;
    UseWorld(world);
    Recorder remapped;
    RunScript(remapped, {{1, [] { PushPadAdded(); }},
                         {3, [] { PushButton(SDL_GAMEPAD_BUTTON_EAST, true); }},
                         {4, [] { PushButton(SDL_GAMEPAD_BUTTON_EAST, false); }}}, 7, kPassMs);
    Check(gUiKeys.empty() && !keys.empty(), "B set to another action does that action");
}

void TestShouldersFlipTabs() {
    // A panel: tabs at the top, a list below.
    FakeWorld world;
    world.uiOpen = true;
    ctl::SnapTarget list = Button(50, 20, 60, 300, 150);
    list.kind = 7;
    world.panel = {Button(1, 20, 20, 90, 24), Button(2, 120, 20, 90, 24), Button(3, 220, 20, 90, 24), list};
    world.targets = world.panel;
    const std::string two = Named(165, 32), three = Named(265, 32), one = Named(65, 32);

    ResetWorld();
    ctl::gLogOn = true;
    UseWorld(world);
    Recorder game;
    RunScript(game, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, 65, 32, 5); PushPadAdded(); }},
                     {3, [] { PushButton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true); }},
                     {4, [] { PushButton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, false); }},
                     {7, [] { PushButton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true); }},
                     {8, [] { PushButton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, false); }},
                     {11, [] { PushButton(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true); }},
                     {12, [] { PushButton(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, false); }},
                     {15, [] { PushButton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true); }},
                     {16, [] { PushButton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, false); }},
                     {19, [] { PushButton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true); }},
                     {20, [] { PushButton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, false); }}}, 24, kPassMs);
    int downs = Count(game.log, "down 0");
    Check(Mentions(game, two, "down 0") && Mentions(game, three, "down 0") && downs == 4, "in a panel with tabs the right shoulder clicks the next tab, and the left the one before");
    Check(keys.empty(), "and nothing is rotated");
    Check(HasLog("tabs: next to id=2") && HasLog("tabs: next to id=3") && HasLog("tabs: previous to id=2") && HasLog("tabs: no next tab"), "the log says which, and where the row ends");
    (void)one;

    // No tabs: a list under the pointer pages; otherwise the shoulder is still rotate.
    FakeWorld noTabs = world;
    noTabs.panel = {list};
    noTabs.targets = noTabs.panel;
    ResetWorld();
    UseWorld(noTabs);
    Recorder page;
    RunScript(page, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, 100, 120, 5); PushPadAdded(); }},
                     {3, [] { PushButton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true); }},
                     {4, [] { PushButton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, false); }}}, 7, kPassMs);
    Check(CountWheel(page) == 3 && keys.empty(), "no tabs, the pointer on a list: a shoulder pages it");
    ResetWorld();
    UseWorld(noTabs);
    Recorder rotate;
    RunScript(rotate, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, 380, 230, 5); PushPadAdded(); }},
                       {3, [] { PushButton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true); }},
                       {4, [] { PushButton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, false); }}}, 7, kPassMs);
    Check(CountWheel(rotate) == 0 && !keys.empty(), "no tabs and the pointer off the list: the shoulder is the rotate key as before");

    // Placing, or nothing open: rotate, untouched.
    for (const char* what : {"placing", "nothing open"}) {
        ResetWorld();
        FakeWorld other = world;
        if (what[0] == 'p') other.block = ctl::SnapBlock::ToolArmed;
        else other.uiOpen = false;
        UseWorld(other);
        Recorder old;
        RunScript(old, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, 65, 32, 5); PushPadAdded(); }},
                        {3, [] { PushButton(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true); }},
                        {4, [] { PushButton(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, false); }}}, 7, kPassMs);
        Check(Count(old.log, "down") == 0 && keys.size() == 1 && keys[0].table == KeyTable::Game && keys[0].key == 46,
              what[0] == 'p' ? "placing: the shoulder still rotates" : "nothing open: the shoulder still rotates");
    }
}

void TestLobby() {
    FakeWorld world;
    world.lobby = true;
    const std::string free = Named(200, 150), onButton = Named(90, kRowY);
    ResetWorld();
    UseWorld(world);
    Recorder game;
    RunScript(game, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, 200, 150, 5); PushPadAdded(); }},
                     {3, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true); }},
                     {4, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, false); PushButton(SDL_GAMEPAD_BUTTON_DPAD_LEFT, true); }},
                     {5, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_LEFT, false); PushButton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true); }},
                     {6, [] { PushButton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, false); PushButton(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true); }},
                     {7, [] { PushButton(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, false); PushButton(SDL_GAMEPAD_BUTTON_SOUTH, true); }},
                     {8, [] { PushButton(SDL_GAMEPAD_BUTTON_SOUTH, false); }}}, 11, kPassMs);
    const std::vector<ctl::UiKey> want = {ctl::UiKey::Right, ctl::UiKey::Left, ctl::UiKey::Right, ctl::UiKey::Left, ctl::UiKey::Return};
    Check(gUiKeys == want, "lobby: D-pad and shoulders go to the next and previous island, A enters one");
    Check(Count(game.log, "down") == 0 && keys.empty(), "and nothing else came out of them: no click, no camera key");

    // A on a control is a plain click.
    FakeWorld withButton = world;
    withButton.targets = Row3();
    ResetWorld();
    UseWorld(withButton);
    Recorder click;
    RunScript(click, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, 90, kRowY, 5); PushPadAdded(); }},
                      {3, [] { PushButton(SDL_GAMEPAD_BUTTON_SOUTH, true); }},
                      {5, [] { PushButton(SDL_GAMEPAD_BUTTON_SOUTH, false); }}}, 8, kPassMs);
    Check(gUiKeys.empty() && Mentions(click, onButton, "down 0"), "in the lobby with the pointer on a button, A clicks it");
    (void)free;

    // Up and down are still the zoom.
    ResetWorld();
    UseWorld(world);
    Recorder zoom;
    RunScript(zoom, {{1, [] { PushPadAdded(); }},
                     {3, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_UP, true); }},
                     {4, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_UP, false); }}}, 7, kPassMs);
    Check(gUiKeys.empty() && CountWheel(zoom) >= 1, "the D-pad up in the lobby is still the zoom");
}

// ---- keyboard and mouse: none of it ----

struct Quiet {
    std::vector<std::string> log;
    std::vector<KeyCall> keys;
    std::vector<ctl::UiKey> uiKeys;
    std::string overlay;
    int asked = 0;
};

Quiet RunPanelSession(bool layerOn, bool padAttached) {
    ResetWorld();
    ctl::gEnabled = layerOn;
    FakeWorld world;
    world.uiOpen = true;
    world.lobby = true;
    world.targets = Row3();
    world.panel = Row3();
    UseWorld(world);
    Recorder game;
    KeyboardAndMouseSession(game, padAttached);
    Quiet out;
    out.log = game.log;
    out.keys = keys;
    out.uiKeys = gUiKeys;
    out.overlay = Digest(tpw::touch::Overlay());
    out.asked = gAsked;
    return out;
}

void TestPanelNavigationOffForKeyboardAndMouse() {
    const Quiet off = RunPanelSession(false, false);
    const Quiet noPad = RunPanelSession(true, false);
    const Quiet idlePad = RunPanelSession(true, true);
    Check(off.log.size() >= 8, "the session reaches the game (positive control)");
    Check(off.log == noPad.log && off.log == idlePad.log, "panel, dialog and lobby open, keyboard and mouse only: identical with the layer off, on with no pad, on with an idle pad");
    Check(off.uiKeys.empty() && noPad.uiKeys.empty() && idlePad.uiKeys.empty(), "no key is sent to the interface");
    Check(off.keys.empty() && noPad.keys.empty() && idlePad.keys.empty(), "none to the game's key tables either");
    Check(off.overlay == noPad.overlay && off.overlay == idlePad.overlay && off.asked == 0 && noPad.asked == 0 && idlePad.asked == 0,
          "the display is the same and the game is never asked about its panels");

    // The positive control: the same world with a pad press DOES send the interface a key.
    ResetWorld();
    FakeWorld world;
    world.uiOpen = true;
    UseWorld(world);
    Recorder pad;
    RunScript(pad, {{1, [] { PushPadAdded(); }}, {3, [] { PushButton(SDL_GAMEPAD_BUTTON_EAST, true); }}, {4, [] { PushButton(SDL_GAMEPAD_BUTTON_EAST, false); }}}, 7, kPassMs);
    Check(gUiKeys.size() == 1, "positive control: a pad button does");

    // The keyboard and mouse took over: a pad press inside the dwell is the old button, not the panel's.
    ResetWorld();
    UseWorld(world);
    Recorder quick;
    RunScript(quick, {{1, [] { PushPadAdded(); }},
                      {3, [] { PushButton(SDL_GAMEPAD_BUTTON_EAST, true); }},
                      {4, [] { PushButton(SDL_GAMEPAD_BUTTON_EAST, false); }},
                      {6, [] { AdvanceMs(300); PushKey(SDLK_A, true); }},
                      {7, [] { PushButton(SDL_GAMEPAD_BUTTON_EAST, true); }},
                      {8, [] { PushButton(SDL_GAMEPAD_BUTTON_EAST, false); }}}, 10, kPassMs);
    Check(gUiKeys.size() == 1, "a pad press right after a real key (inside the dwell) is not the panel's: the keyboard and mouse still have the display");
}

}  // namespace

int main() {
    if (!SetUpWindow()) return 1;
    UseScriptedClock();   // every timing rule here runs on the script's clock, not the machine's

    TestSettle();
    TestLetGo();
    TestNever();
    TestKeyboardAndMouseIdentical();
    TestKeyboardAndMouseTakesOver();
    TestUnplugClears();
    TestIdentityLine();
    TestDpadStepsInAPanel();
    TestDpadInTheBarePark();
    TestBClosesAPanel();
    TestShouldersFlipTabs();
    TestLobby();
    TestPanelNavigationOffForKeyboardAndMouse();

    std::printf("controller snap run: %d passed, %d failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}
