// Which kind of input the player is using now: a finger on the screen, or a controller. The touch chips, the hotkey strip and
// the touch hint card show only for a finger; the controller's button guide only for a controller. Header only, no SDL, so a
// host test can drive it with times.
//
// The rules (no flicker):
//  - A finger always wins at once: touch is what the player can see and reach, and a first tap must find the strip in place.
//  - A controller takes over only for real input (a button, or a stick or trigger past its dead zone, the caller's call), and
//    only when no finger has touched for kSourceDwellMs, so a thumb resting on the screen while the sticks are in use, or a
//    stick that drifts, cannot make the chips blink.
//  - Nothing else changes the source: a real mouse moving leaves it alone, and with no controller ever used it stays Touch.
#pragma once

#include <cstdint>

namespace tpw::controller {

enum class InputSource { Touch, Controller };

inline constexpr std::uint32_t kSourceDwellMs = 400;

class SourceTracker {
public:
    // Both return whether the source changed.
    bool NoteTouch(std::uint32_t nowMs) {
        lastTouchMs_ = nowMs;
        touched_ = true;
        return Set(InputSource::Touch);
    }
    bool NoteController(std::uint32_t nowMs) {
        if (touched_ && nowMs - lastTouchMs_ < kSourceDwellMs) return false;
        return Set(InputSource::Controller);
    }
    InputSource Current() const { return source_; }
    void Reset() { *this = SourceTracker{}; }

private:
    bool Set(InputSource next) {
        const bool changed = next != source_;
        source_ = next;
        return changed;
    }
    InputSource source_ = InputSource::Touch;
    std::uint32_t lastTouchMs_ = 0;
    bool touched_ = false;
};

inline SourceTracker& Source() {
    static SourceTracker tracker;
    return tracker;
}
inline bool ControllerInUse() { return Source().Current() == InputSource::Controller; }

}  // namespace tpw::controller
