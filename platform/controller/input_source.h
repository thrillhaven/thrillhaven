// Which kind of input the player is using now: a finger on the screen, the keyboard and mouse, or a controller. The touch chips,
// the hotkey strip and the touch hint card show only for a finger; the controller's button guide, the snapping pointer and its
// ring only for a controller. Header only, no SDL, so a host test can drive it with times.
//
// The rules (no flicker):
//  - A finger always wins at once: touch is what the player can see and reach, and a first tap must find the strip in place.
//  - A controller takes over only for real input (a button, or a stick or trigger past its dead zone, the caller's call), and
//    only when no finger has touched for kSourceDwellMs, so a thumb resting on the screen while the sticks are in use, or a
//    stick that drifts, cannot make the chips blink.
//  - The keyboard and mouse take over for a real key, a real mouse press or wheel step, or a real mouse move of at least
//    kMouseMovePoints within kMouseMoveWindowMs (a nudged desk or one pixel of jitter is not use). Their events count only while a
//    controller is connected: the caller does not tell the tracker about them otherwise, so a keyboard and mouse player's
//    machine is untouched.
//  - Steam's desktop layout can turn a pad's button into a key or a click as well: a keyboard or mouse event within kEchoMs of a
//    pad event is that echo, and changes nothing.
//  - After a switch between a controller and the keyboard and mouse, the other side needs kSwitchBackDwellMs before it can switch
//    back, so a trackpad used in the middle of pad play switches once, cleanly.
#pragma once

#include <cstdint>

namespace tpw::controller {

enum class InputSource { Touch, KeyboardMouse, Controller };

// What a keyboard or mouse event did to the source.
enum class RealInput {
    Ignored,    // it does not count: too small a move, or too soon after a switch
    Echo,       // it came within kSourceEchoMs of a pad event: Steam's desktop layout echoing the pad
    Switched,   // the keyboard and mouse are now the source
    Already,    // they already were: nothing changed
};

inline constexpr std::uint32_t kSourceDwellMs = 400;          // a finger, then a controller
inline constexpr std::uint32_t kSourceEchoMs = 60;            // a pad event, then a key or a mouse event
inline constexpr std::uint32_t kSwitchBackDwellMs = 250;      // controller <-> keyboard and mouse
inline constexpr float kMouseMovePoints = 12.0f;              // a real mouse move counts from this much...
inline constexpr std::uint32_t kMouseMoveWindowMs = 200;      // ...travelled within this long

class SourceTracker {
public:
    // Both return whether the source changed.
    bool NoteTouch(std::uint32_t nowMs) {
        lastTouchMs_ = nowMs;
        touched_ = true;
        return Set(InputSource::Touch, nowMs);
    }
    // Real pad input. Always recorded as a pad event (for the echo window), even when the source does not change.
    bool NoteController(std::uint32_t nowMs) {
        lastPadMs_ = nowMs;
        padSeen_ = true;
        if (touched_ && nowMs - lastTouchMs_ < kSourceDwellMs) return false;
        if (source_ == InputSource::KeyboardMouse && switchedKnown_ && nowMs - switchedMs_ < kSwitchBackDwellMs) return false;
        return Set(InputSource::Controller, nowMs);
    }
    // A real key down, a real mouse button down or a real wheel step.
    RealInput NoteKeyOrClick(std::uint32_t nowMs) { return Real(nowMs); }
    // A real mouse move of `points` window points (the length of its relative motion).
    RealInput NoteMouseMove(std::uint32_t nowMs, float points) {
        if (moveStartKnown_ && nowMs - moveStartMs_ > kMouseMoveWindowMs) moveSum_ = 0.0f;
        if (moveSum_ == 0.0f) moveStartMs_ = nowMs;
        moveStartKnown_ = true;
        moveSum_ += points;
        if (moveSum_ < kMouseMovePoints) return source_ == InputSource::KeyboardMouse ? RealInput::Already : RealInput::Ignored;
        moveSum_ = 0.0f;
        return Real(nowMs);
    }
    InputSource Current() const { return source_; }
    void Reset() { *this = SourceTracker{}; }

private:
    RealInput Real(std::uint32_t nowMs) {
        if (source_ == InputSource::KeyboardMouse) return RealInput::Already;
        if (padSeen_ && nowMs - lastPadMs_ < kSourceEchoMs) return RealInput::Echo;
        if (source_ == InputSource::Controller && switchedKnown_ && nowMs - switchedMs_ < kSwitchBackDwellMs) return RealInput::Ignored;
        Set(InputSource::KeyboardMouse, nowMs);
        return RealInput::Switched;
    }
    bool Set(InputSource next, std::uint32_t nowMs) {
        const bool changed = next != source_;
        if (changed && (next == InputSource::Controller || next == InputSource::KeyboardMouse)) {
            switchedMs_ = nowMs;
            switchedKnown_ = true;
        }
        source_ = next;
        return changed;
    }
    InputSource source_ = InputSource::Touch;
    std::uint32_t lastTouchMs_ = 0, lastPadMs_ = 0, switchedMs_ = 0, moveStartMs_ = 0;
    float moveSum_ = 0.0f;
    bool touched_ = false, padSeen_ = false, switchedKnown_ = false, moveStartKnown_ = false;
};

inline SourceTracker& Source() {
    static SourceTracker tracker;
    return tracker;
}
inline bool ControllerInUse() { return Source().Current() == InputSource::Controller; }

}  // namespace tpw::controller
