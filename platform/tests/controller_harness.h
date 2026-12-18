// What the controller layer's run-loop tests share: a game that records what reaches it (the pointer's moves, presses, wheel steps),
// SDL's own gamepad, mouse and key events pushed the way the hardware sends them, and the state a test starts from. Included by
// controller_input_tests.cpp and controller_snap_run_tests.cpp, each with its own copy of the state.
#pragma once

#include "controller/controller_input.h"
#include "handoff.h"
#include "mobile_hooks.h"
#include "platform.h"
#include "platform/interfacelib.h"
#include "platform/samsutils.h"
#include "touch/overlay.h"
#ifdef TPW_TOUCH_INPUT
#include "touch/touch_input.h"
#endif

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

// A test can run on a scripted clock: time then moves only when the script says (AdvanceMs), so the 60 ms echo window and the 250 ms
// dwell never depend on how fast or loaded the machine is.
bool gScriptedClock = false;
std::uint64_t gFakeNs = 0;
std::uint64_t NowNs() { return gScriptedClock ? gFakeNs : SDL_GetTicksNS(); }
[[maybe_unused]] void AdvanceMs(std::uint64_t ms) {
    if (gScriptedClock) gFakeNs += ms * SDL_NS_PER_MS;
    else SDL_Delay(static_cast<Uint32>(ms));
}
[[maybe_unused]] void UseScriptedClock() {
    gScriptedClock = true;
    gFakeNs = 1000ull * SDL_NS_PER_SECOND;
    ctl::gClockNs = [] { return gFakeNs; };
}

constexpr SDL_JoystickID kPad = 77;

void PushPadAdded(SDL_JoystickID id = kPad) {
    SDL_Event event{};
    event.type = SDL_EVENT_GAMEPAD_ADDED;
    event.gdevice.which = id;
    event.gdevice.timestamp = NowNs();
    SDL_PushEvent(&event);
}
void PushPadRemoved(SDL_JoystickID id = kPad) {
    SDL_Event event{};
    event.type = SDL_EVENT_GAMEPAD_REMOVED;
    event.gdevice.which = id;
    event.gdevice.timestamp = NowNs();
    SDL_PushEvent(&event);
}
void PushButton(SDL_GamepadButton button, bool down, SDL_JoystickID id = kPad) {
    SDL_Event event{};
    event.type = down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
    event.gbutton.which = id;
    event.gbutton.button = button;
    event.gbutton.down = down;
    event.gbutton.timestamp = NowNs();
    SDL_PushEvent(&event);
}
void PushAxis(SDL_GamepadAxis axis, int value, SDL_JoystickID id = kPad) {
    SDL_Event event{};
    event.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
    event.gaxis.which = id;
    event.gaxis.axis = axis;
    event.gaxis.value = static_cast<Sint16>(value);
    event.gaxis.timestamp = NowNs();
    SDL_PushEvent(&event);
}
void PushMouse(SDL_EventType type, SDL_MouseID id, float x, float y, float xrel = 0) {
    SDL_Event event{};
    event.type = type;
    event.common.timestamp = NowNs();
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
    ctl::gSnapWorld = nullptr;
    ctl::gUiKey = nullptr;
    if (gScriptedClock) UseScriptedClock();
    ctl::gLogOn = false;
    ctl::Source().Reset();
    tpw::touch::OverlayState& overlay = tpw::touch::Overlay();
    overlay = tpw::touch::OverlayState{};
#ifdef TPW_TOUCH_INPUT
    tpw::touch::gStripShown = nullptr;
#endif
    tpw::mobile::SetDesktopCameraAxes(0, 0);
}

[[maybe_unused]] std::string Kinds(const std::vector<std::string>& lines) {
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
[[maybe_unused]] int Count(const std::vector<std::string>& lines, const char* prefix) {
    int n = 0;
    for (const std::string& line : lines) n += line.rfind(prefix, 0) == 0 ? 1 : 0;
    return n;
}
[[maybe_unused]] bool Keyed(const KeyCall& want) {
    for (const KeyCall& call : keys)
        if (call == want) return true;
    return false;
}
using tpw::touch::KeyTable;

// A pass-by-pass script: events pushed in pass N reach the loop at the top of pass N + 1.
void RunScript(Recorder& game, std::initializer_list<std::pair<int, std::function<void()>>> script, int passes = 10, int delayMs = 0) {
    std::vector<std::pair<int, std::function<void()>>> steps(script);
    game.onPass = [steps, delayMs](int pass) {
        if (delayMs > 0) AdvanceMs(static_cast<std::uint64_t>(delayMs));
        for (const auto& step : steps)
            if (step.first == pass) step.second();
    };
    Run(game, passes);
}

[[maybe_unused]] void PushKey(SDL_Keycode key, bool down) {
    SDL_Event event{};
    event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.timestamp = NowNs();
    event.key.windowID = SDL_GetWindowID(window);
    event.key.key = key;
    event.key.down = down;
    SDL_PushEvent(&event);
}
[[maybe_unused]] void PushWheel(float y) {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_WHEEL;
    event.common.timestamp = NowNs();
    event.wheel.windowID = SDL_GetWindowID(window);
    event.wheel.y = y;
    event.wheel.which = 1;
    SDL_PushEvent(&event);
}

// The game window every test runs in: 400 x 240 points, in the background, SDL's hints as the layer wants them.
bool SetUpWindow() {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
#ifdef TPW_TOUCH_INPUT
    Check(tpw::touch::ConfigureGameTouch(true), "set the game hint before video initialization");
#endif
    tpw::SetGameWindowMadeHook([](SDL_Window* made) { window = made; });
    tpw::config().background = true;
    tpw::config().edition = "stp";
    tpw::config().fit = true;
    const Rect bounds{0, 0, 480, 640};
    const unsigned char title[] = {0};
    if (!NewCWindow(nullptr, &bounds, title, false, 0, nullptr, false, 0)) {
        std::fprintf(stderr, "Could not create a game window: %s\n", SDL_GetError());
        return false;
    }
    Check(SDL_SetWindowSize(window, 400, 240) && SDL_SyncWindow(window), "set a 400x240 point window");
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    tpw::gPortPointerLeft = [] { };
    return true;
}

}  // namespace
