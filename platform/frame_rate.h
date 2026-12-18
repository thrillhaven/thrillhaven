// frame_rate.h: the frame rate settings' rules, free of SDL and OpenGL so that the launcher's Settings box, the window and
// the tests all use the same ones (launcher.ini's frame_rate_limit, show_frame_rate and smooth_motion).
//
// The game's own clock is not touched by any of this: the simulation keeps its steps (LbTime.h kPortFrameStepTime), and
// these settings only decide how often the finished picture is shown (platform/window.cpp SwapBuffers).
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>

namespace tpw::framerate {

// launcher.ini's keys. frame_rate_limit: absent, "0" or "display" is Display rate; "maximum" is no limit; a number of
// kLowest or more is that many frames a second. show_frame_rate and smooth_motion: "1" is on, anything else off.
inline constexpr const char* kLimitKey = "frame_rate_limit";
inline constexpr const char* kShowKey = "show_frame_rate";
inline constexpr const char* kSmoothKey = "smooth_motion";
inline constexpr int kLowest = 30;

enum class LimitKind { Display, Maximum, Fixed };

struct Limit {
    LimitKind kind = LimitKind::Display;
    int fps = 0;   // Fixed only
    bool operator==(const Limit& other) const { return kind == other.kind && fps == other.fps; }
};

// The Settings box's choices, in the order they are listed.
inline constexpr int kChoiceCount = 7;
inline constexpr int kChoiceFps[kChoiceCount] = {0, 0, 90, 60, 45, 40, 30};   // 0: not a number (Display rate, Maximum)
inline Limit ChoiceLimit(int index) {
    if (index == 1) return {LimitKind::Maximum, 0};
    if (index >= 2 && index < kChoiceCount) return {LimitKind::Fixed, kChoiceFps[index]};
    return {};
}

// A launcher.ini value as a limit. Anything that is not one of the forms above (a sign, words, a number below kLowest or
// of five digits) is Display rate, which is also what the game does with no setting.
inline Limit ParseLimit(const std::string& value) {
    if (value == "maximum") return {LimitKind::Maximum, 0};
    if (value.empty() || value.size() > 4) return {};
    for (char c : value)
        if (c < '0' || c > '9') return {};
    const int rate = std::stoi(value);
    return rate >= kLowest ? Limit{LimitKind::Fixed, rate} : Limit{};
}

inline std::string LimitValue(const Limit& limit) {
    if (limit.kind == LimitKind::Maximum) return "maximum";
    if (limit.kind == LimitKind::Fixed) return std::to_string(limit.fps);
    return "display";
}

// Which choice of the list shows a limit. A number the list does not have (launcher.ini was edited by hand) shows as the
// nearest listed number; nothing is written until the player picks one.
inline int ChoiceIndex(const Limit& limit) {
    if (limit.kind == LimitKind::Display) return 0;
    if (limit.kind == LimitKind::Maximum) return 1;
    int best = 2;
    for (int i = 2; i < kChoiceCount; ++i) {
        const int d = kChoiceFps[i] > limit.fps ? kChoiceFps[i] - limit.fps : limit.fps - kChoiceFps[i];
        const int bestD = kChoiceFps[best] > limit.fps ? kChoiceFps[best] - limit.fps : limit.fps - kChoiceFps[best];
        if (d < bestD) best = i;
    }
    return best;
}

// What the limit is when launcher.ini has no frame_rate_limit at all: Display rate, unless the launcher found a better start
// for this screen (platform/feel_defaults.h; launcher/main.cpp sets it once, before the Settings box or the game reads the
// key). A saved value, "display" and "maximum" included, always wins over it.
inline Limit gDefaultLimit;
inline Limit ResolveLimit(const std::string& saved, const Limit& unsaved) { return saved.empty() ? unsaved : ParseLimit(saved); }
inline Limit EffectiveLimit(const std::string& saved) { return ResolveLimit(saved, gDefaultLimit); }

inline bool ParseSwitch(const std::string& value) { return value == "1"; }

// One frame's pacing for a limit of `frameNs` a frame (a limit'th of a second). `next` is the turn the last call set (0:
// none yet), `now` the clock; all in nanoseconds. The turns keep to a fixed grid, so the frames average the rate exactly;
// a frame more than a turn late starts the grid again from now rather than rushing to catch up.
struct Pace {
    uint64_t waitNs;     // how long to wait before showing this frame
    uint64_t nextTurn;   // the turn to pass to the following call
};
inline Pace PaceFrame(uint64_t now, uint64_t next, uint64_t frameNs) {
    if (next == 0 || now > next + frameNs) return {0, now + frameNs};
    return {now < next ? next - now : 0, next + frameNs};
}

// The counter's numbers: presented frames over windows of at least half a second, so the figure holds still long enough
// to read. Count-based, so it follows whatever rate the display or the limit gives, fixed or variable.
class Counter {
public:
    // Called once for each frame shown, with a monotonic clock in nanoseconds. True when the figures were renewed.
    bool Tick(uint64_t nowNs) {
        if (start_ == 0) {
            start_ = nowNs;
            frames_ = 0;
            return false;
        }
        ++frames_;
        const uint64_t elapsed = nowNs - start_;
        if (elapsed < kWindowNs) return false;
        fps_ = static_cast<double>(frames_) * 1e9 / static_cast<double>(elapsed);
        ms_ = static_cast<double>(elapsed) / static_cast<double>(frames_) / 1e6;
        start_ = nowNs;
        frames_ = 0;
        return true;
    }
    double Fps() const { return fps_; }
    double Ms() const { return ms_; }
    // "60 FPS  16.7 MS"; "-- FPS" before the first window has passed.
    std::string Text() const {
        if (fps_ <= 0.0) return "-- FPS";
        char text[48];
        std::snprintf(text, sizeof(text), "%.0f FPS  %.1f MS", fps_, ms_);
        return text;
    }

private:
    static constexpr uint64_t kWindowNs = 500000000ull;
    uint64_t start_ = 0;
    uint64_t frames_ = 0;
    double fps_ = 0.0;
    double ms_ = 0.0;
};

}  // namespace tpw::framerate
