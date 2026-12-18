// The native controller layer through the real run loop (UGamework::Run): gamepad events are pushed as SDL's own (and one
// test attaches a real SDL virtual gamepad), and what reaches the game is recorded the way touch_input_tests records touch:
// the pointer's moves, presses, wheel steps and keys, and the camera's stick axes. No game data, no game art.
#include "controller/controller_input.h"
#include "finger_sequence.h"
#include "handoff.h"
#include "mobile_hooks.h"
#include "platform.h"
#include "platform/interfacelib.h"
#include "platform/samsutils.h"
#include "touch/overlay.h"
#include "touch/touch_input.h"

#include <cstdio>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace ctl = tpw::controller;
SDL_Window* window = nullptr;
int passed = 0;
int failed = 0;

void Check(bool ok, const char* name) {
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
    ok ? ++passed : ++failed;
}

struct KeyCall {
    tpw::touch::KeyTable table;
    int key;
    ctl::KeyPhase phase;
    bool operator==(const KeyCall& other) const { return table == other.table && key == other.key && phase == other.phase; }
};

struct Recorder : SamsUtilities::UGamework {
    std::vector<std::string> log;
    std::vector<std::pair<float, float>> cameraAxes;
    int pass = 0;
    std::function<void(int)> onPass;
    Recorder() : UGamework(0) {}

    static std::string At(const SamsUtilities::UEvent& event) {
        const auto point = event.GetPosition();
        int32_t x = 0, y = 0;
        tpw::WindowOrigin(x, y);
        return std::to_string(point.x - x) + "," + std::to_string(point.y - y);
    }
    void HandleMouseMoved(const SamsUtilities::UEvent& event) override { log.push_back("move " + At(event)); }
    void HandleMouseDown(const SamsUtilities::UEvent& event, SamsUtilities::MouseButton button) override {
        log.push_back("down " + std::to_string(button) + " " + At(event));
    }
    void HandleMouseUp(const SamsUtilities::UEvent& event, SamsUtilities::MouseButton button) override {
        log.push_back("up " + std::to_string(button) + " " + At(event));
    }
    void HandleMouseWheel(const SamsUtilities::UEvent& event, int32_t delta) override {
        log.push_back("wheel " + std::to_string(delta) + " " + At(event));
    }
    bool Process() override {
        ++pass;
        float panX, panY;
        tpw::mobile::CameraAxes(panX, panY);
        cameraAxes.emplace_back(panX, panY);
        if (onPass) onPass(pass);
        return true;
    }
};

Recorder* active = nullptr;
void Run(Recorder& game, int passes = 10) {
    active = &game;
    tpw::config().maxFrames = tpw::CurrentPass() + passes - 1;
    game.Run();
    active = nullptr;
}

// ---- pushing SDL's own gamepad events ----

constexpr SDL_JoystickID kPad = 77;

void PushPadAdded(SDL_JoystickID id = kPad) {
    SDL_Event event{};
    event.type = SDL_EVENT_GAMEPAD_ADDED;
    event.gdevice.which = id;
    event.gdevice.timestamp = SDL_GetTicksNS();
    SDL_PushEvent(&event);
}
void PushPadRemoved(SDL_JoystickID id = kPad) {
    SDL_Event event{};
    event.type = SDL_EVENT_GAMEPAD_REMOVED;
    event.gdevice.which = id;
    event.gdevice.timestamp = SDL_GetTicksNS();
    SDL_PushEvent(&event);
}
void PushButton(SDL_GamepadButton button, bool down, SDL_JoystickID id = kPad) {
    SDL_Event event{};
    event.type = down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
    event.gbutton.which = id;
    event.gbutton.button = button;
    event.gbutton.down = down;
    event.gbutton.timestamp = SDL_GetTicksNS();
    SDL_PushEvent(&event);
}
void PushAxis(SDL_GamepadAxis axis, int value, SDL_JoystickID id = kPad) {
    SDL_Event event{};
    event.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
    event.gaxis.which = id;
    event.gaxis.axis = axis;
    event.gaxis.value = static_cast<Sint16>(value);
    event.gaxis.timestamp = SDL_GetTicksNS();
    SDL_PushEvent(&event);
}
void PushMouse(SDL_EventType type, SDL_MouseID id, float x, float y, float xrel = 0) {
    SDL_Event event{};
    event.type = type;
    event.common.timestamp = SDL_GetTicksNS();
    if (type == SDL_EVENT_MOUSE_MOTION) {
        event.motion.windowID = SDL_GetWindowID(window);
        event.motion.which = id;
        event.motion.x = x;
        event.motion.y = y;
        event.motion.xrel = xrel;
    } else {
        event.button.windowID = SDL_GetWindowID(window);
        event.button.which = id;
        event.button.button = SDL_BUTTON_LEFT;
        event.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        event.button.x = x;
        event.button.y = y;
    }
    SDL_PushEvent(&event);
}

// ---- what a run saw ----

std::vector<KeyCall> keys;
std::vector<std::string> logLines;
int guideSeenCalls = 0;

void ResetWorld() {
    keys.clear();
    logLines.clear();
    guideSeenCalls = 0;
    ctl::gEnabled = true;
    ctl::gSettings = ctl::Settings{};
    ctl::gGuideAlreadySeen = true;   // no guide unless a test wants it
    ctl::gKey = [](const tpw::touch::KeyBinding& binding, ctl::KeyPhase phase) { keys.push_back({binding.table, binding.key, phase}); };
    ctl::gInPark = [] { return true; };
    ctl::gUpdateKeyboard = nullptr;
    ctl::gGuideSeen = [] { ++guideSeenCalls; };
    ctl::gLogSink = [](const std::string& line) { logLines.push_back(line); };
    ctl::gLogOn = false;
    ctl::Source().Reset();
    tpw::touch::OverlayState& overlay = tpw::touch::Overlay();
    overlay = tpw::touch::OverlayState{};
    tpw::touch::gStripShown = nullptr;
    tpw::mobile::SetDesktopCameraAxes(0, 0);
}

std::string Kinds(const std::vector<std::string>& lines) {
    std::string out;
    for (const std::string& line : lines) {
        if (!out.empty()) out += ",";
        out += line.substr(0, line.find(' ') == std::string::npos ? line.size() : line.find(' '));
        if (line.rfind("down", 0) == 0 || line.rfind("up", 0) == 0) out += line.substr(line.find(' '), 2);   // "down 0"
    }
    return out;
}
std::string PointOf(const std::string& line) { return line.substr(line.rfind(' ') + 1); }
bool HasLog(const char* part) {
    for (const std::string& line : logLines)
        if (line.find(part) != std::string::npos) return true;
    return false;
}
int Count(const std::vector<std::string>& lines, const char* prefix) {
    int n = 0;
    for (const std::string& line : lines) n += line.rfind(prefix, 0) == 0 ? 1 : 0;
    return n;
}
bool Keyed(const KeyCall& want) {
    for (const KeyCall& call : keys)
        if (call == want) return true;
    return false;
}
using tpw::touch::KeyTable;

// A pass-by-pass script: events pushed in pass N reach the loop at the top of pass N + 1.
void RunScript(Recorder& game, std::initializer_list<std::pair<int, std::function<void()>>> script, int passes = 10, int delayMs = 0) {
    std::vector<std::pair<int, std::function<void()>>> steps(script);
    game.onPass = [steps, delayMs](int pass) {
        if (delayMs > 0) SDL_Delay(delayMs);
        for (const auto& step : steps)
            if (step.first == pass) step.second();
    };
    Run(game, passes);
}

// ---- tests ----

void TestZeroPads() {
    ResetWorld();
    Recorder game;
    Run(game, 12);
    Check(game.log.empty(), "no gamepad: nothing reaches the game");
    bool still = true;
    for (const auto& axes : game.cameraAxes) still = still && axes.first == 0.0f && axes.second == 0.0f;
    Check(still && keys.empty(), "no gamepad: the camera axes stay at rest and no key is sent");
    Check(!tpw::touch::Overlay().guideVisible && !ctl::ControllerInUse(), "no gamepad: no guide, touch is the display");
    Check(logLines.empty(), "no gamepad: nothing is logged");

    ResetWorld();
    ctl::gEnabled = false;
    Recorder off;
    PushPadAdded();
    PushButton(SDL_GAMEPAD_BUTTON_SOUTH, true);
    PushAxis(SDL_GAMEPAD_AXIS_RIGHTX, 32767);
    Run(off, 6);
    Check(off.log.empty() && keys.empty() && logLines.empty(), "Controller off: pad events do nothing here");
}

void TestClicks() {
    ResetWorld();
    {
        Recorder game;
        PushPadAdded();
        RunScript(game, {{1, [] { PushButton(SDL_GAMEPAD_BUTTON_SOUTH, true); }}, {3, [] { PushButton(SDL_GAMEPAD_BUTTON_SOUTH, false); }}});
        Check(Kinds(game.log) == "move,down 0,up 0", "A: the pointer arrives, then a left press, then its release");
        if (game.log.size() == 3) Check(PointOf(game.log[0]) == PointOf(game.log[1]) && PointOf(game.log[1]) == PointOf(game.log[2]),
                                       "A: the press and the release are where the pointer is");
        Check(HasLog("connected (1 connected)"), "a gamepad coming is logged once, with the count");
        Check(ctl::ControllerInUse(), "a button press puts the controller in use");
    }
    ResetWorld();
    {
        Recorder game;
        PushPadAdded();
        RunScript(game, {{1, [] { PushAxis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767); }}, {3, [] { PushAxis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0); }}});
        Check(Kinds(game.log) == "move,down 0,up 0", "RT clicks the left button");
    }
    ResetWorld();
    {
        Recorder game;
        PushPadAdded();
        RunScript(game, {{1, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 32767); }}, {3, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 0); }}});
        Check(Kinds(game.log) == "move,down 1,up 1", "LT clicks the right button");
    }
    ResetWorld();
    {
        ctl::gSettings.triggersClick = false;
        Recorder game;
        PushPadAdded();
        RunScript(game, {{1, [] { PushAxis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767); PushAxis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 32767); }}, {3, [] {
                             PushAxis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0);
                             PushAxis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 0);
                         }}});
        Check(game.log.empty(), "triggers off: neither trigger clicks");
    }
    ResetWorld();
    {   // A and RT together hold one press: the button goes down once and comes up with the last release.
        Recorder game;
        PushPadAdded();
        RunScript(game, {{1, [] { PushButton(SDL_GAMEPAD_BUTTON_SOUTH, true); PushAxis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767); }},
                         {3, [] { PushButton(SDL_GAMEPAD_BUTTON_SOUTH, false); }},
                         {5, [] { PushAxis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0); }}}, 12);
        Check(Count(game.log, "down") == 1 && Count(game.log, "up") == 1, "A and RT held together: one press, one release");
    }
    ResetWorld();
    {   // A slow pull that wobbles around the press level does not chatter.
        Recorder game;
        PushPadAdded();
        RunScript(game, {{1, [] { PushAxis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 17000); }}, {2, [] { PushAxis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 15000); }},
                         {3, [] { PushAxis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 17000); }}, {4, [] { PushAxis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0); }}}, 12);
        Check(Count(game.log, "down") == 1, "a trigger wobbling past the press level is one click");
    }
}

void TestKeys() {
    struct Row { SDL_GamepadButton button; KeyTable table; int key; const char* name; };
    const Row rows[] = {
        {SDL_GAMEPAD_BUTTON_EAST, KeyTable::Game, 27, "B is the game's Escape (cancel)"},
        {SDL_GAMEPAD_BUTTON_WEST, KeyTable::Shortcuts, 32, "X is the map"},
        {SDL_GAMEPAD_BUTTON_START, KeyTable::System, 80, "Start is pause"},
        {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, KeyTable::Game, 46, "LB rotates left"},
        {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, KeyTable::Game, 44, "RB rotates right"},
        {SDL_GAMEPAD_BUTTON_LEFT_STICK, KeyTable::Game, 27904, "pressing the left stick slows time"},
        {SDL_GAMEPAD_BUTTON_RIGHT_STICK, KeyTable::Game, 27392, "pressing the right stick speeds time"},
    };
    for (const Row& row : rows) {
        ResetWorld();
        Recorder game;
        PushPadAdded();
        const SDL_GamepadButton button = row.button;
        RunScript(game, {{1, [button] { PushButton(button, true); }}, {2, [button] { PushButton(button, false); }}}, 6);
        Check(keys.size() == 1 && keys[0] == KeyCall{row.table, row.key, ctl::KeyPhase::Tap}, row.name);
        Check(game.log.empty(), "a key button sends no mouse event");
    }
    ResetWorld();
    {   // Back: a tap is the menu (on the release), a hold is the guide and no menu.
        Recorder game;
        PushPadAdded();
        RunScript(game, {{1, [] { PushButton(SDL_GAMEPAD_BUTTON_BACK, true); }}, {2, [] { PushButton(SDL_GAMEPAD_BUTTON_BACK, false); }}}, 6);
        Check(keys.size() == 1 && keys[0] == KeyCall{KeyTable::Shortcuts, 27, ctl::KeyPhase::Tap}, "a Back tap is the menu");
    }
    ResetWorld();
    ctl::gSettings.slots[0] = ctl::Action::Cancel;
    ctl::gSettings.slots[1] = ctl::Action::LeftClick;
    {
        Recorder game;
        PushPadAdded();
        RunScript(game, {{1, [] { PushButton(SDL_GAMEPAD_BUTTON_SOUTH, true); }}, {2, [] { PushButton(SDL_GAMEPAD_BUTTON_SOUTH, false); }},
                         {3, [] { PushButton(SDL_GAMEPAD_BUTTON_EAST, true); }}, {5, [] { PushButton(SDL_GAMEPAD_BUTTON_EAST, false); }}}, 10);
        Check(keys.size() == 1 && keys[0] == KeyCall{KeyTable::Game, 27, ctl::KeyPhase::Tap}, "remapped: A is now Cancel");
        Check(Kinds(game.log) == "move,down 0,up 0", "remapped: B is now the click");
    }
}

void TestCameraAndZoom() {
    ResetWorld();
    {   // D-pad left and right hold the camera's turn keys.
        Recorder game;
        PushPadAdded();
        RunScript(game, {{1, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_LEFT, true); }}, {3, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_LEFT, false); }},
                         {4, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true); }}, {6, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, false); }}}, 9);
        Check(keys.size() == 4 && keys[0] == KeyCall{KeyTable::Camera, 0x2500, ctl::KeyPhase::Down} &&
                  keys[1] == KeyCall{KeyTable::Camera, 0x2500, ctl::KeyPhase::Up} && keys[2] == KeyCall{KeyTable::Camera, 0x2700, ctl::KeyPhase::Down} &&
                  keys[3] == KeyCall{KeyTable::Camera, 0x2700, ctl::KeyPhase::Up},
              "D-pad left and right hold the camera's arrow keys and let go");
    }
    ResetWorld();
    {   // A pad that goes while a key is held lets it go.
        Recorder game;
        PushPadAdded();
        RunScript(game, {{1, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_LEFT, true); }}, {3, [] { PushPadRemoved(); }}}, 7);
        Check(keys.size() == 2 && keys[1] == KeyCall{KeyTable::Camera, 0x2500, ctl::KeyPhase::Up}, "unplugging lets go of a held camera key");
        Check(HasLog("disconnected (0 left)"), "a gamepad going is logged with the count left");
    }
    ResetWorld();
    {   // D-pad up and down are wheel steps, repeating while held.
        Recorder game;
        PushPadAdded();
        RunScript(game, {{1, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_UP, true); }}, {2, [] { SDL_Delay(500); }},
                         {4, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_UP, false); PushButton(SDL_GAMEPAD_BUTTON_DPAD_DOWN, true); }},
                         {6, [] { PushButton(SDL_GAMEPAD_BUTTON_DPAD_DOWN, false); }}}, 10);
        int in = 0, out = 0;
        for (const std::string& line : game.log) {
            in += line.rfind("wheel 1 ", 0) == 0 ? 1 : 0;
            out += line.rfind("wheel -1 ", 0) == 0 ? 1 : 0;
        }
        Check(in >= 2 && out >= 1, "D-pad up zooms in and repeats while held; down zooms out");
    }
    ResetWorld();
    {   // The right stick pans through the camera's own stick axes, and stops when it is let go.
        Recorder game;
        PushPadAdded();
        RunScript(game, {{1, [] { PushAxis(SDL_GAMEPAD_AXIS_RIGHTX, 32767); }},
                         {2, [] { PushAxis(SDL_GAMEPAD_AXIS_RIGHTX, 0); PushAxis(SDL_GAMEPAD_AXIS_RIGHTY, -32768); }},
                         {4, [] { PushAxis(SDL_GAMEPAD_AXIS_RIGHTY, 0); }}}, 8);
        Check(game.cameraAxes.size() == 8, "one camera axes reading a pass");
        Check(game.cameraAxes[1].first > 0.9f && game.cameraAxes[1].second == 0.0f, "the right stick pushed right is the camera's x axis");
        Check(game.cameraAxes[3].first == 0.0f && game.cameraAxes[3].second < -0.9f, "pushed up it is the camera's y axis, negative as SDL's up is");
        Check(game.cameraAxes[6] == std::pair<float, float>{0.0f, 0.0f}, "centred, the camera axes are at rest");
        Check(game.log.empty(), "the right stick moves no pointer");
    }
    ResetWorld();
    {   // Inside the dead zone nothing pans.
        Recorder game;
        PushPadAdded();
        RunScript(game, {{1, [] { PushAxis(SDL_GAMEPAD_AXIS_RIGHTX, 3000); PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 3000); }}}, 6);
        bool rest = true;
        for (const auto& axes : game.cameraAxes) rest = rest && axes.first == 0.0f && axes.second == 0.0f;
        Check(rest && game.log.empty() && !ctl::ControllerInUse(), "a stick within the dead zone does nothing, not even take the display");
    }
}

void TestPointer() {
    ResetWorld();
    {
        Recorder game;
        PushPadAdded();
        RunScript(game, {{1, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767); }}, {7, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 0); }}}, 12, 16);
        Check(Count(game.log, "move") >= 3, "the left stick moves the pointer a step a pass");
        int last = -1;
        bool rising = true, level = true;
        std::string firstY;
        for (const std::string& line : game.log) {
            if (line.rfind("move", 0) != 0) continue;
            const std::string point = PointOf(line);
            const int x = std::stoi(point.substr(0, point.find(',')));
            if (x < last) rising = false;
            last = x;
            if (firstY.empty()) firstY = point.substr(point.find(',') + 1);
            else if (point.substr(point.find(',') + 1) != firstY) level = false;
        }
        Check(rising && level, "pushed right the pointer only goes right");
        const int moves = Count(game.log, "move");
        Check(moves <= 8, "and it stops when the stick is let go");
    }
    ResetWorld();
    {   // Speed: the same push for the same passes goes further at a higher setting.
        auto travel = [](int speed) {
            ResetWorld();
            ctl::gSettings.pointerSpeed = speed;
            Recorder game;
            PushPadAdded();
            RunScript(game, {{1, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767); }}}, 7, 16);
            int first = -1, last = -1;
            for (const std::string& line : game.log) {
                if (line.rfind("move", 0) != 0) continue;
                const std::string point = PointOf(line);
                last = std::stoi(point.substr(0, point.find(',')));
                if (first < 0) first = last;
            }
            return last - first;
        };
        const int slow = travel(1), fast = travel(10);
        Check(fast > slow && slow >= 0, "a higher pointer speed setting goes further");
    }
    ResetWorld();
    {   // A stick under the player's dead zone does not move the pointer; the same push over a smaller one does.
        auto moves = [](int zone) {
            ResetWorld();
            ctl::gSettings.deadZonePercent = zone;
            Recorder game;
            PushPadAdded();
            RunScript(game, {{1, [] { PushAxis(SDL_GAMEPAD_AXIS_LEFTX, 9830); }}}, 7, 16);   // 30% of the travel
            return Count(game.log, "move");
        };
        Check(moves(40) == 0 && moves(10) > 0, "the dead zone setting decides what a push does");
    }
    ResetWorld();
    {   // A real mouse moving: the virtual pointer follows it, so the next click lands where the mouse is.
        Recorder game;
        PushPadAdded();
        RunScript(game, {{1, [] { PushMouse(SDL_EVENT_MOUSE_MOTION, 1, 100, 60, 3); }}, {2, [] { PushButton(SDL_GAMEPAD_BUTTON_SOUTH, true); }},
                         {4, [] { PushButton(SDL_GAMEPAD_BUTTON_SOUTH, false); }}}, 8);
        Check(Kinds(game.log) == "move,down 0,up 0", "a real mouse move, then a pad click: no second move is made");
        if (game.log.size() == 3) Check(PointOf(game.log[0]) == PointOf(game.log[1]), "the pad clicks where the real pointer is");
    }
}

void TestEcho() {
    ResetWorld();
    {   // Steam Input mapping a button to a gamepad press and a mouse click: one click reaches the game.
        Recorder game;
        PushPadAdded();
        RunScript(game, {{1, [] {
                              PushMouse(SDL_EVENT_MOUSE_MOTION, 1, 100, 60, 3);
                              PushButton(SDL_GAMEPAD_BUTTON_SOUTH, true);
                              PushMouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 1, 100, 60);
                          }},
                         {3, [] {
                              PushButton(SDL_GAMEPAD_BUTTON_SOUTH, false);
                              PushMouse(SDL_EVENT_MOUSE_BUTTON_UP, 1, 100, 60);
                          }}}, 9);
        Check(Count(game.log, "down") == 1 && Count(game.log, "up") == 1, "a pad press and a mouse click of the same press: one click, no double input");
    }
    ResetWorld();
    {   // Two clicks far apart, one from each, are two clicks.
        Recorder game;
        PushPadAdded();
        RunScript(game, {{1, [] { PushButton(SDL_GAMEPAD_BUTTON_SOUTH, true); }}, {3, [] { PushButton(SDL_GAMEPAD_BUTTON_SOUTH, false); }},
                         {4, [] { SDL_Delay(200); }},
                         {5, [] { PushMouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 1, 100, 60); }}, {6, [] { PushMouse(SDL_EVENT_MOUSE_BUTTON_UP, 1, 100, 60); }}}, 10);
        Check(Count(game.log, "down") == 2 && Count(game.log, "up") == 2, "a pad click and a later real click are both clicks");
    }
}

void TestGuide() {
    ResetWorld();
    ctl::gGuideAlreadySeen = false;
    {
        Recorder game;
        PushPadAdded();
        bool shownAfterFirst = false, shownLines = false, goneAfterDismiss = false;
        RunScript(game, {{1, [] { PushButton(SDL_GAMEPAD_BUTTON_NORTH, true); }}, {2, [] { PushButton(SDL_GAMEPAD_BUTTON_NORTH, false); }},
                         {3, [&] {
                              shownAfterFirst = tpw::touch::Overlay().guideVisible;
                              shownLines = tpw::touch::Overlay().guideLines.size() >= 8 && tpw::touch::Overlay().guideLines[0] == "Controller" &&
                                           tpw::touch::Overlay().guide.card.Width() > 100;
                              PushButton(SDL_GAMEPAD_BUTTON_EAST, true);
                          }},
                         {4, [&] { PushButton(SDL_GAMEPAD_BUTTON_EAST, false); }},
                         {5, [&] { goneAfterDismiss = !tpw::touch::Overlay().guideVisible; PushButton(SDL_GAMEPAD_BUTTON_EAST, true); }},
                         {6, [] { PushButton(SDL_GAMEPAD_BUTTON_EAST, false); }}}, 9);
        Check(shownAfterFirst && shownLines, "the first time a controller is used in a park the guide shows, in words");
        Check(goneAfterDismiss && guideSeenCalls == 1, "any button dismisses it, once, and the launcher is told to keep that");
        Check(keys.size() == 1 && keys[0] == KeyCall{KeyTable::Game, 27, ctl::KeyPhase::Tap},
              "the dismissing press did nothing else; the next B is Cancel");
    }
    ResetWorld();
    {   // Held Back shows it again (after it was seen), and a touch hides it.
        Recorder game;
        PushPadAdded();
        bool shown = false, hidden = false;
        RunScript(game, {{1, [] { PushButton(SDL_GAMEPAD_BUTTON_BACK, true); }}, {2, [] { SDL_Delay(1300); }},
                         {4, [&] { shown = tpw::touch::Overlay().guideVisible; }},
                         {5, [] { PushButton(SDL_GAMEPAD_BUTTON_BACK, false); }}, {6, [&] {
                              tpw::test::PushFingerSequence(SDL_GetWindowID(window), SDL_GetTicksNS(), {{SDL_EVENT_FINGER_DOWN, 1, .5f, .5f, 0}});
                          }},
                         {8, [&] { hidden = !tpw::touch::Overlay().guideVisible; }}}, 10);
        Check(shown, "holding Back shows the guide again");
        Check(keys.empty(), "and the hold sends no menu key");
        Check(hidden, "a finger on the screen takes the guide away");
    }
}

void TestSourceSwitch() {
    ResetWorld();
    tpw::touch::gStripShown = [] { return true; };
    {
        Recorder game;
        PushPadAdded();
        bool stripBefore = false, stripWhileController = true, stripAfterTouch = false, stripStillTouch = false, stripAfterDwell = true;
        RunScript(game, {{1, [&] { stripBefore = tpw::touch::Overlay().stripVisible; PushButton(SDL_GAMEPAD_BUTTON_EAST, true); }},
                         {2, [] { PushButton(SDL_GAMEPAD_BUTTON_EAST, false); }},
                         {3, [&] {
                              stripWhileController = tpw::touch::Overlay().stripVisible;
                              tpw::test::PushFingerSequence(SDL_GetWindowID(window), SDL_GetTicksNS(), {{SDL_EVENT_FINGER_DOWN, 1, .25f, .25f, 0}, {SDL_EVENT_FINGER_UP, 1, .25f, .25f, 30}});
                          }},
                         {4, [&] { stripAfterTouch = tpw::touch::Overlay().stripVisible; PushButton(SDL_GAMEPAD_BUTTON_WEST, true); }},
                         {5, [&] { stripStillTouch = tpw::touch::Overlay().stripVisible; PushButton(SDL_GAMEPAD_BUTTON_WEST, false); SDL_Delay(450); PushButton(SDL_GAMEPAD_BUTTON_EAST, true); }},
                         {6, [&] { stripAfterDwell = tpw::touch::Overlay().stripVisible; PushButton(SDL_GAMEPAD_BUTTON_EAST, false); }}}, 9);
        Check(stripBefore, "before any controller input the touch strip shows");
        Check(!stripWhileController, "a controller in use hides the touch strip");
        Check(stripAfterTouch, "a finger brings it back at once");
        Check(stripStillTouch, "a button within the dwell of a touch does not hide it again (no flicker)");
        Check(!stripAfterDwell, "a button after the dwell does");
    }
    tpw::touch::gStripShown = nullptr;
}

void TestRealGamepadHotPlug() {
    ResetWorld();
    SDL_JoystickID id = 0;
    SDL_Joystick* joystick = nullptr;
    Recorder game;
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.name = "Test controller";
    RunScript(game, {{1, [&] {
                          id = SDL_AttachVirtualJoystick(&desc);
                          joystick = id != 0 ? SDL_OpenJoystick(id) : nullptr;
                      }},
                     {4, [&] { if (joystick) SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_SOUTH, true); }},
                     {6, [&] { if (joystick) SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_SOUTH, false); }},
                     {8, [&] {
                          if (joystick) SDL_CloseJoystick(joystick);
                          if (id) SDL_DetachVirtualJoystick(id);
                      }}}, 12, 4);
    Check(id != 0 && joystick != nullptr, "a virtual gamepad attaches while the game runs");
    Check(HasLog("connected (1 connected)"), "the hot-plugged pad is noticed and counted");
    Check(Kinds(game.log) == "move,down 0,up 0", "a real SDL gamepad's A press is a click");
    Check(HasLog("disconnected (0 left)"), "and unplugging it is noticed");
    ResetWorld();
    Recorder after;
    Run(after, 6);
    Check(after.log.empty() && keys.empty(), "the pad gone, nothing more happens");
}

}  // namespace

int main() {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    Check(tpw::touch::ConfigureGameTouch(true), "set the game hint before video initialization");
    tpw::SetGameWindowMadeHook([](SDL_Window* made) { window = made; });
    tpw::config().background = true;
    tpw::config().edition = "stp";
    tpw::config().fit = true;
    const Rect bounds{0, 0, 480, 640};
    const unsigned char title[] = {0};
    if (!NewCWindow(nullptr, &bounds, title, false, 0, nullptr, false, 0)) {
        std::fprintf(stderr, "Could not create a game window: %s\n", SDL_GetError());
        return 1;
    }
    Check(SDL_SetWindowSize(window, 400, 240) && SDL_SyncWindow(window), "set a 400x240 point window");
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    tpw::gPortPointerLeft = [] { };

    TestZeroPads();
    TestClicks();
    TestKeys();
    TestCameraAndZoom();
    TestPointer();
    TestEcho();
    TestGuide();
    TestSourceSwitch();
    TestRealGamepadHotPlug();

    std::printf("controller input: %d passed, %d failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}
