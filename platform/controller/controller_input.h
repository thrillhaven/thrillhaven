// The native controller layer: a gamepad (the Steam Deck's own controls, or any pad SDL knows) plays the game by injecting the
// same input the mouse and keyboard make: pointer moves, clicks and wheel steps through the run loop's mouse dispatch (as touch
// does), keys into the game's key tables (the touch strip's own path), and the camera's stick axes (touch's two-finger pan).
// It never touches the simulation, the clock or the random numbers, and with no gamepad present it does nothing at all.
//
// The mapping is data (controller_map.h); this file turns SDL's gamepad events into those actions.
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <deque>
#include <functional>
#include <set>
#include <string>

#include "controller_map.h"
#include "echo_guard.h"
#include "input_source.h"

namespace tpw::controller {

// How a key reaches the game: a tap (down then up), or the two halves for a key the game reads while it is held.
enum class KeyPhase { Tap, Down, Up };

// Whether the layer acts at all (the launcher's Settings: Controller), and the player's choices.
extern bool gEnabled;
extern Settings gSettings;

// What the layer needs from the game, set by the launcher (launcher/touch_ui_targets.cpp); a test sets its own. Empty ones are
// skipped.
extern std::function<void(const touch::KeyBinding&, KeyPhase)> gKey;   // a key into one of the game's key tables
extern std::function<bool()> gInPark;                                  // the park is in view (the guide shows there)
extern std::function<void()> gUpdateKeyboard;                          // open or close the on-screen keyboard as asked
extern std::function<void()> gGuideSeen;                               // the player dismissed the guide for good (saved)
extern bool gGuideAlreadySeen;                                         // launcher.ini said so at the start
// Replaces tpw::Log (tests). TPW_CONTROLLER_LOG=1 (environment) adds a line per input and per injection; connects and
// disconnects are always logged, once each.
extern std::function<void(const std::string&)> gLogSink;
extern bool gLogOn;

// Where the pointer is and how big the window is, as the run loop sees them this pass.
struct Frame {
    SDL_WindowID window = 0;
    float width = 0, height = 0;       // window points
    std::uint64_t nowNs = 0;           // SDL_GetTicksNS
    bool pointerKnown = false;         // the real pointer is inside the window: where the virtual one starts
    float pointerX = 0, pointerY = 0;
    touch::Insets safe;                // the window's safe area, for the guide's card
};
// The run loop's view of the game window now (the one with the keyboard, else the first), from SDL.
Frame CurrentFrame();

class ControllerInput {
public:
    using Dispatch = std::function<void(const SDL_Event&)>;

    void SetFrame(const Frame& frame) { frame_ = frame; }

    // Gamepad events (consumed: true), pads coming and going (noted, false: the run loop opens and closes them), and the real
    // mouse (a press that echoes a pad's is swallowed: true). Everything else: false.
    bool Handle(const SDL_Event& event, const Dispatch& dispatch);
    // Once a pass, after the events: the pointer's and the camera's sticks, held buttons, what is queued.
    void Poll(const Dispatch& dispatch);
    // Lets go of everything held: the window lost the focus, or the last pad went.
    void Release(const Dispatch& dispatch);

    int PadCount() const { return static_cast<int>(pads_.size()); }
    Vec2 Pointer() const { return pointer_; }
    bool GuideOpen() const { return guideOpen_; }

private:
    struct Held {
        bool down = false;
        bool holdFired = false;
        bool swallowed = false;     // the press only closed the guide
        std::uint32_t downMs = 0;
        Action started = Action::None;
    };
    void OnButton(int button, bool down, std::uint32_t nowMs);
    void OnTrigger(int axis, std::int16_t value, std::uint32_t nowMs);
    void Start(Action action, std::uint32_t nowMs);
    void End(Action action, std::uint32_t nowMs);
    void MouseHolder(int button, bool down, std::uint32_t nowMs);
    void QueueMotion();
    void QueueButton(int sdlButton, bool down);
    void QueueWheel(int step);
    void Deliver(const SDL_Event& event, const Dispatch& dispatch);
    void DeliverQueued(const Dispatch& dispatch);
    void NoteActive(std::uint32_t nowMs);
    void EnsurePointer();
    void UpdateGuide(std::uint32_t nowMs);
    void DismissGuide();
    EchoGuard& GuardFor(int sdlButton);
    static std::uint32_t MsOf(const SDL_Event& event, std::uint64_t fallbackNs);

    Frame frame_;
    std::set<SDL_JoystickID> pads_;
    std::set<SDL_JoystickID> ignored_;           // reported as keyboards or mice: never read
    Held buttons_[kPadButtonCount];
    std::int16_t axes_[kPadAxisCount] = {};
    TriggerGate gates_[2];
    Action triggerAction_[2] = {Action::None, Action::None};
    int holders_[2] = {0, 0};                    // controls holding the left and the right button
    EchoGuard guards_[2];
    bool turnHeld_[2] = {false, false};
    bool zoomHeld_[2] = {false, false};
    std::uint32_t nextZoomMs_[2] = {0, 0};
    Vec2 pointer_;
    bool pointerKnown_ = false;
    Vec2 delivered_;
    bool deliveredKnown_ = false;
    Vec2 queued_;                                // the last pointer place queued or delivered
    bool queuedKnown_ = false;
    std::deque<SDL_Event> pending_;
    std::uint64_t previousPollNs_ = 0;
    std::uint64_t nowNs_ = 0;
    bool guideOpen_ = false;
    bool guideAutoShown_ = false;
};

}  // namespace tpw::controller
