// Platform-neutral touch input. Coordinates and distances use caller-supplied points.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace tpw::touch {

using FingerId = std::int64_t;
using TimeMs = std::uint64_t;

enum class ActionType {
    Tap, DoubleTap, LongPress,
    DragBegin, DragMove, DragEnd,
    HoldDragBegin, HoldDragMove, HoldDragEnd,
    TwoFingerPan, PinchStep, Twist, TwoFingerTap, TwoFingerHoldDrag,
    GestureCancelled
};

struct Action {
    ActionType type{};
    float x = 0, y = 0;
    float dx = 0, dy = 0;
    int direction = 0;       // PinchStep: +1 expanding, -1 contracting.
    float scale = 1;         // PinchStep: span at the step relative to the initial span.
    float degreesDelta = 0;  // Twist: signed in the caller's coordinate system.
};

class GestureRecognizer {
public:
    // Timestamps share a monotonic clock. Finger-down never emits an action.
    void OnFingerDown(FingerId id, float x, float y, TimeMs timeMs) noexcept;
    void OnFingerMove(FingerId id, float x, float y, TimeMs timeMs) noexcept;
    void OnFingerUp(FingerId id, float x, float y, TimeMs timeMs) noexcept;
    void OnFingerCancel(FingerId id) noexcept;
    void Poll(TimeMs timeMs) noexcept;

    // Drain after each input/Poll. An overrun replaces queued actions with GestureCancelled.
    // A double tap emits Tap on the first lift and DoubleTap on the second.
    // TwoFingerHoldDrag reports centroid movement and stops at the first lift.
    bool PopAction(Action& action) noexcept;
    int ContactCount() const noexcept { return first_.active + second_.active; }

private:
    struct Point {
        float x = 0, y = 0;
    };
    struct Finger {
        bool active = false;
        FingerId id = 0;
        Point start, position;
        TimeMs down = 0;
    };
    enum class Mode {
        Idle, Pending, LongPressed, Drag, HoldDrag,
        Undecided, Pan, Pinch, Twist, TwoHoldDrag, WaitingForLift
    };

    static Point Delta(Point from, Point to) noexcept;
    static float Length(Point vector) noexcept;
    Point Center() const noexcept;
    Finger* Find(FingerId id) noexcept;
    bool Accept(TimeMs time) noexcept;
    void Move(Finger& finger, Point position, TimeMs time) noexcept;
    void MovePair(TimeMs time) noexcept;
    void Emit(Action action) noexcept;
    void Cancel() noexcept;

    Finger first_, second_;
    Mode mode_ = Mode::Idle;
    TimeMs lastTime_ = 0;
    bool tapPending_ = false;
    Point lastTap_;
    TimeMs lastTapTime_ = 0;

    bool pairStill_ = false;
    TimeMs pairDown_ = 0;
    Point pairStart_, pairCenter_;
    float spanStart_ = 0, stepSpan_ = 0;
    float lastAngle_ = 0, turn_ = 0, reportedTurn_ = 0;
    bool angleValid_ = false;

    static constexpr std::size_t kQueueCapacity = 64;
    std::array<Action, kQueueCapacity> queue_{};
    std::size_t head_ = 0, size_ = 0;
};

} // namespace tpw::touch
