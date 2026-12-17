#pragma once

#include "gesture.h"
#include <SDL3/SDL.h>
#include <functional>

namespace tpw::touch {

// Game process only. Leave SDL's touch-to-mouse synthesis active in the launcher.
bool ConfigureGameTouch(bool enabled);
extern bool gEnabled;

class TouchInput {
public:
    using Dispatch = std::function<void(const SDL_Event&)>;

    // Return true when the original event has been consumed.
    bool Handle(const SDL_Event& event, const Dispatch& dispatch);
    void Poll(const Dispatch& dispatch);
    void Cancel(const Dispatch& dispatch);

private:
    void Drain(const Dispatch& dispatch);
    void Move(float x, float y, const Dispatch& dispatch);
    void Button(Uint8 button, bool down, const Dispatch& dispatch);
    void Leave(const Dispatch& dispatch);

    GestureRecognizer gesture_;
    TimeMs time_ = 0;
    SDL_TouchID device_ = 0;
    SDL_WindowID window_ = 0;
    float x_ = 0, y_ = 0;
    Uint8 held_ = 0;
    bool pointer_ = false;
};

} // namespace tpw::touch
