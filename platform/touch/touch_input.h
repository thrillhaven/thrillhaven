#pragma once

#include "gesture.h"
#include <SDL3/SDL.h>
#include <deque>
#include <functional>

namespace tpw::touch {

// Game process only. Leave SDL's touch-to-mouse synthesis active in the launcher.
bool ConfigureGameTouch(bool enabled);
extern bool gEnabled;

// Set by the launcher (launcher/touch_ui_targets.cpp), which can read the game's window tree; empty without it.
// gTapSnap may move a tap's point (window points) onto the control beside it and answers whether it did (hit slop).
// gEachPass runs once a pass of the main loop while touch is on.
extern std::function<bool(float& x, float& y)> gTapSnap;
extern std::function<void()> gEachPass;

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

    void Drain(const Dispatch& dispatch);
    void Move(float x, float y);
    void Button(Uint8 button, bool down);
    void Leave();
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
};

} // namespace tpw::touch
