// Test-only SDL finger scripts. Coordinates are SDL's normalized window coordinates.
#pragma once

#include <SDL3/SDL.h>
#include <initializer_list>

namespace tpw::test {

struct FingerStep {
    SDL_EventType type;
    SDL_FingerID finger;
    float x, y;
    Uint64 ms;
};

inline bool PushFingerSequence(SDL_WindowID window, Uint64 baseNs, std::initializer_list<FingerStep> steps) {
    for (const auto& step : steps) {
        SDL_Event event{};
        event.type = step.type;
        event.tfinger.timestamp = baseNs + SDL_MS_TO_NS(step.ms);
        event.tfinger.touchID = 1;
        event.tfinger.fingerID = step.finger;
        event.tfinger.windowID = window;
        event.tfinger.x = step.x;
        event.tfinger.y = step.y;
        if (!SDL_PushEvent(&event)) return false;
    }
    return true;
}

} // namespace tpw::test
