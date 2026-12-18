#pragma once

#include "chips.h"
#include "hotstrip.h"
#include "gesture.h"
#include <SDL3/SDL.h>
#include <deque>
#include <functional>
#include <string>

namespace tpw::touch {

// Game process only. Leave SDL's touch-to-mouse synthesis active in the launcher.
bool ConfigureGameTouch(bool enabled);
extern bool gEnabled;

// Set by the launcher (launcher/touch_ui_targets.cpp), which can read the game's window tree; empty without it.
// gTapSnap may move a tap's point (window points) onto the control beside it and answers whether it did (hit slop).
// gEachPass runs once a pass of the main loop while touch is on.
extern std::function<bool(float& x, float& y)> gTapSnap;
extern std::function<void()> gEachPass;
// How a placement is confirmed (the launcher's Touch confirm) and the game's answers it needs for that: whether a placement
// or paint tool is armed, and whether a window point is over the park itself rather than one of the game's panels.
extern ConfirmStyle gConfirmStyle;
extern std::function<bool()> gToolArmed;
extern std::function<bool(float x, float y)> gPointIsPark;   // empty: every point is the park

// The hotkey strip: whether it shows now (the park is in view), what a press of a strip button asks of the game (the binding after
// the duplicate filter), and what the player's tap on the hint card's Got it leaves behind (the launcher saves it).
extern std::function<bool()> gStripShown;
extern std::function<void(const KeyBinding&)> gStripKey;
extern std::function<void()> gHintDismissed;

// TPW_TOUCH_LOG=1 (environment, off when unset): one line a touch contact, a gesture the recogniser chose, a mouse event the touch
// layer drops or lets cancel, and each input it injects (mouse move, click, key). The check is one bool, so unset costs nothing.
// gLogState, when set (the launcher), adds the game's own state to the tap lines (UI active, key focus, key tables). gLogSink
// replaces tpw::Log (tests).
extern bool gLogOn;
extern std::function<std::string()> gLogState;
extern std::function<void(const std::string&)> gLogSink;
void LogTouch(const char* format, ...) __attribute__((format(printf, 1, 2)));
#define TPW_TOUCH_LOG(...) do { if (::tpw::touch::gLogOn) ::tpw::touch::LogTouch(__VA_ARGS__); } while (0)
const char* ActionName(ActionType type);

class TouchInput {
public:
    using Dispatch = std::function<void(const SDL_Event&)>;

    // Return true when the original event has been consumed.
    bool Handle(const SDL_Event& event, const Dispatch& dispatch);
    void Poll(const Dispatch& dispatch);
    void Cancel(const Dispatch& dispatch);

private:
    struct PendingEvent {
        SDL_Event pointer{};
        float panX = 0, panY = 0;
    };

    bool TouchOwnsPointer() const;
    void Drain(const Dispatch& dispatch);
    void Move(float x, float y);
    void Button(Uint8 button, bool down);
    void Leave();
    void HandleSingleTap(const Action& action, bool doubleTap);
    void RightClickAt(float x, float y);
    void ClickAt(float x, float y);
    void Preview(float x, float y);
    void EndPreview();
    void UpdateTool();
    int OverlayAt(float x, float y) const;   // 1 + strip button, 100 the hint's Got it, 101 the rest of the card, 0 none
    bool HandleOverlayTap(float x, float y);
    SDL_Window* TargetWindow() const;
    int ChipAt(float x, float y) const;   // 1 Confirm, 2 Cancel, 0 none (only while chips show)
    Insets SafeInsets() const;
    void Deliver(const SDL_Event& event, const Dispatch& dispatch);

    GestureRecognizer gesture_;
    std::deque<PendingEvent> pending_;
    TimeMs time_ = 0;
    Uint64 previousPollNs_ = 0;
    SDL_TouchID device_ = 0;
    SDL_WindowID window_ = 0;
    float width_ = 1, height_ = 1;
    float x_ = 0, y_ = 0;
    float deliveredX_ = 0, deliveredY_ = 0;
    Uint8 held_ = 0;
    bool pointer_ = false;
    bool deliveredPointer_ = false;
    // Confirm style: a tool is armed, the preview point a tap has set, and what the chips and double taps must not repeat.
    bool toolArmed_ = false;
    bool previewHeld_ = false;
    float previewX_ = 0, previewY_ = 0;
    bool chipsShown_ = false;
    bool lastTapWasChip_ = false;
    bool ignoreDrag_ = false;
    int pressedChip_ = 0;
    int pressedOverlay_ = 0;
    KeyFilter keyFilter_;
};

} // namespace tpw::touch
