// One pointer button pressed by both a gamepad and a real mouse a moment apart: the same press twice. Steam Input can turn a
// controller's button into a mouse click as well as a gamepad button (a layout that maps both), and the game must see one click,
// not two. Header only, no SDL: times are milliseconds.
//
// Whichever press comes second within kEchoMs of the first is the echo and is dropped, with its release. Two presses further
// apart than that are two presses. A person cannot press the same button twice that fast on two devices, so nothing real is lost.
#pragma once

#include <cstdint>

namespace tpw::controller {

inline constexpr std::uint32_t kEchoMs = 60;

class EchoGuard {
public:
    // The pad pressed. False: a real press of the button just came, this one is its echo (send nothing, and nothing for its release).
    bool PadDown(std::uint32_t nowMs) {
        if (realHeld_ && nowMs - realDownMs_ <= kEchoMs) {
            padSuppressed_ = true;
            return false;
        }
        padSuppressed_ = false;
        padDownMs_ = nowMs;
        padHas_ = true;
        return true;
    }
    // The pad let go. False: its press was dropped, so is this.
    bool PadUp() {
        const bool send = !padSuppressed_;
        padSuppressed_ = false;
        return send;
    }
    // A real press arrived. True: it echoes a pad press just made (swallow it).
    bool RealDown(std::uint32_t nowMs) {
        if (padHas_ && nowMs - padDownMs_ <= kEchoMs) {
            realSwallowed_ = true;
            return true;
        }
        realSwallowed_ = false;
        realDownMs_ = nowMs;
        realHeld_ = true;
        return false;
    }
    // A real release. True: swallow it (its press was).
    bool RealUp() {
        const bool swallow = realSwallowed_;
        realSwallowed_ = false;
        realHeld_ = false;
        return swallow;
    }
    void Reset() { *this = EchoGuard{}; }

private:
    std::uint32_t padDownMs_ = 0, realDownMs_ = 0;
    bool padHas_ = false, realHeld_ = false, padSuppressed_ = false, realSwallowed_ = false;
};

}  // namespace tpw::controller
