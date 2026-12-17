#include "gesture.h"
#include "gesture_thresholds.h"

#include <algorithm>
#include <cmath>

namespace tpw::touch {
namespace {
using Type = ActionType;
using namespace thresholds;
constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegreesPerRadian = 180 / kPi;
} // namespace

GestureRecognizer::Point GestureRecognizer::Delta(Point from, Point to) noexcept {
    return {to.x - from.x, to.y - from.y};
}

float GestureRecognizer::Length(Point vector) noexcept {
    return std::hypot(vector.x, vector.y);
}

GestureRecognizer::Point GestureRecognizer::Center() const noexcept {
    return {first_.position.x * .5f + second_.position.x * .5f,
            first_.position.y * .5f + second_.position.y * .5f};
}

GestureRecognizer::Finger* GestureRecognizer::Find(FingerId id) noexcept {
    if (first_.active && first_.id == id) return &first_;
    if (second_.active && second_.id == id) return &second_;
    return nullptr;
}

bool GestureRecognizer::Accept(TimeMs time) noexcept {
    if (time < lastTime_) return false;
    lastTime_ = time;
    return true;
}

bool GestureRecognizer::PopAction(Action& action) noexcept {
    if (size_ == 0) return false;
    action = queue_[head_];
    head_ = (head_ + 1) % queue_.size();
    --size_;
    return true;
}

void GestureRecognizer::Emit(Action action) noexcept {
    if (size_ == queue_.size()) {
        head_ = size_ = 0;
        Cancel();
        return;
    }
    queue_[(head_ + size_) % queue_.size()] = action;
    ++size_;
}

void GestureRecognizer::Cancel() noexcept {
    tapPending_ = pairStill_ = false;
    mode_ = (first_.active || second_.active) ? Mode::WaitingForLift : Mode::Idle;
    Emit({Type::GestureCancelled});
}

void GestureRecognizer::OnFingerDown(FingerId id, float x, float y, TimeMs time) noexcept {
    // A drag already delivered to the caller owns its contact until lift or cancel.
    if ((mode_ != Mode::Idle && mode_ != Mode::Pending && mode_ != Mode::LongPressed) ||
        Find(id) || !std::isfinite(x) || !std::isfinite(y) || !Accept(time)) return;

    const Point point{x, y};
    if (mode_ == Mode::Idle) {
        first_ = {true, id, point, point, time};
        mode_ = Mode::Pending;
        return;
    }

    pairStill_ = mode_ == Mode::Pending;
    second_ = {true, id, point, point, time};
    mode_ = Mode::Undecided;
    tapPending_ = false;
    pairDown_ = time;
    pairStart_ = pairCenter_ = Center();
    const Point axis = Delta(first_.position, second_.position);
    spanStart_ = stepSpan_ = Length(axis);
    angleValid_ = spanStart_ >= minSpanPoints;
    lastAngle_ = std::atan2(axis.y, axis.x) * kDegreesPerRadian;
    turn_ = reportedTurn_ = 0;
}

void GestureRecognizer::OnFingerMove(FingerId id, float x, float y, TimeMs time) noexcept {
    Finger* finger = Find(id);
    if (!finger || !std::isfinite(x) || !std::isfinite(y) || !Accept(time)) return;
    Move(*finger, {x, y}, time);
}

void GestureRecognizer::Move(Finger& finger, Point position, TimeMs time) noexcept {
    Point dxdy = Delta(finger.position, position);
    if (dxdy.x == 0 && dxdy.y == 0) return;
    finger.position = position;
    const Point travel = Delta(finger.start, position);
    if (mode_ == Mode::WaitingForLift) {
        if (Length(travel) > deadZonePoints) pairStill_ = false;
        return;
    }
    if (first_.active && second_.active) {
        MovePair(time);
        return;
    }

    if (mode_ == Mode::Pending || mode_ == Mode::LongPressed) {
        if (Length(travel) <= deadZonePoints) return;
        const bool held = time - finger.down >= holdDragMs;
        mode_ = held ? Mode::HoldDrag : Mode::Drag;
        tapPending_ = false;
        Emit({held ? Type::HoldDragBegin : Type::DragBegin, finger.start.x, finger.start.y});
        dxdy = travel;
    }
    if (mode_ == Mode::Drag || mode_ == Mode::HoldDrag)
        Emit({mode_ == Mode::Drag ? Type::DragMove : Type::HoldDragMove,
              position.x, position.y, dxdy.x, dxdy.y});
}

void GestureRecognizer::MovePair(TimeMs time) noexcept {
    const Point center = Center();
    const Point translation = Delta(pairStart_, center);
    const Point axis = Delta(first_.position, second_.position);
    const float span = Length(axis);
    const float angle = std::atan2(axis.y, axis.x) * kDegreesPerRadian;
    if (span >= minSpanPoints && angleValid_)
        turn_ += std::remainder(angle - lastAngle_, 360.0f);
    angleValid_ = span >= minSpanPoints;
    lastAngle_ = angle;

    // Contacts that start nearly coincident have no usable initial orientation or ratio.
    if (spanStart_ < minSpanPoints && angleValid_) {
        spanStart_ = stepSpan_ = span;
        turn_ = 0;
    }

    if (mode_ == Mode::Undecided) {
        const float pan = Length(translation);
        const bool held = pairStill_ && time - pairDown_ >= holdDragMs;
        pairStill_ = pairStill_ && Length(Delta(first_.start, first_.position)) <= deadZonePoints &&
                     Length(Delta(second_.start, second_.position)) <= deadZonePoints;

        // Compare displacement per contact in points, including the arc of rotation.
        // A dominant shape change can stay undecided while it approaches its threshold.
        const float pinch = spanStart_ >= minSpanPoints ? std::abs(span - spanStart_) * .5f : 0;
        const float twist = std::abs(turn_) / kDegreesPerRadian * spanStart_ * .5f;
        if (held && !pairStill_) {
            mode_ = Mode::TwoHoldDrag;
        } else if (pinch >= pan && pinch >= twist && pinch > 0) {
            if (std::abs(span - spanStart_) >= spanStart_ * pinchStepFraction) mode_ = Mode::Pinch;
        } else if (twist >= pan && twist > 0) {
            if (std::abs(turn_) >= twistStartDegrees) mode_ = Mode::Twist;
        } else if (pan > panStartPoints) {
            mode_ = Mode::Pan;
        }
        if (mode_ != Mode::Undecided) pairStill_ = false;
    }

    if (mode_ == Mode::Pan || mode_ == Mode::TwoHoldDrag) {
        const Point motion = Delta(pairCenter_, center);
        if (motion.x != 0 || motion.y != 0)
            Emit({mode_ == Mode::Pan ? Type::TwoFingerPan : Type::TwoFingerHoldDrag,
                  center.x, center.y, motion.x, motion.y});
        pairCenter_ = center;
    } else if (mode_ == Mode::Pinch) {
        // Clamp fully collapsed spans to keep the multiplicative steps finite.
        const float usableSpan = std::max(span, minSpanPoints);
        const float upper = stepSpan_ * (1 + pinchStepFraction);
        const float lower = stepSpan_ * (1 - pinchStepFraction);
        const int direction = usableSpan >= upper ? 1 : (usableSpan <= lower ? -1 : 0);
        if (direction == 0) return;
        const float factor = 1 + direction * pinchStepFraction;
        while (mode_ == Mode::Pinch) {
            const float nextSpan = stepSpan_ * factor;
            if (direction > 0 ? usableSpan < nextSpan : usableSpan > nextSpan) break;
            stepSpan_ = nextSpan;
            Emit({Type::PinchStep, center.x, center.y, 0, 0, direction, stepSpan_ / spanStart_});
        }
    } else if (mode_ == Mode::Twist && turn_ != reportedTurn_) {
        Action action{Type::Twist, center.x, center.y};
        action.degreesDelta = turn_ - reportedTurn_;
        reportedTurn_ = turn_;
        Emit(action);
    }
}

void GestureRecognizer::OnFingerUp(FingerId id, float x, float y, TimeMs time) noexcept {
    Finger* finger = Find(id);
    if (!finger || !std::isfinite(x) || !std::isfinite(y) || !Accept(time)) return;
    Move(*finger, {x, y}, time);
    finger->active = false;
    switch (mode_) {
    case Mode::Pending:
        if (time - finger->down < tapMaxMs) {
            const Point point = finger->start;
            const bool doubleTap = tapPending_ && time - lastTapTime_ <= doubleTapMs &&
                                   Length(Delta(lastTap_, point)) <= doubleTapRadiusPoints;
            tapPending_ = !doubleTap;
            lastTap_ = point;
            lastTapTime_ = time;
            Emit({doubleTap ? Type::DoubleTap : Type::Tap, point.x, point.y});
        } else {
            tapPending_ = false;
        }
        break;
    case Mode::Drag:
    case Mode::HoldDrag:
        Emit({mode_ == Mode::Drag ? Type::DragEnd : Type::HoldDragEnd, x, y});
        break;
    case Mode::WaitingForLift:
        if (pairStill_ && time - first_.down < twoFingerTapMaxMs)
            Emit({Type::TwoFingerTap, pairStart_.x, pairStart_.y});
        break;
    default:
        // Only an undecided, still pair can complete a tap on the remaining lift.
        pairStill_ = mode_ == Mode::Undecided && pairStill_;
        break;
    }
    mode_ = (first_.active || second_.active) ? Mode::WaitingForLift : Mode::Idle;
}

void GestureRecognizer::OnFingerCancel(FingerId id) noexcept {
    Finger* finger = Find(id);
    if (!finger) return;
    finger->active = false;
    if (mode_ != Mode::WaitingForLift || pairStill_) {
        Cancel();
    } else if (!first_.active && !second_.active) {
        mode_ = Mode::Idle;
    }
}

void GestureRecognizer::Poll(TimeMs time) noexcept {
    if (!Accept(time) || mode_ != Mode::Pending || time - first_.down < longPressMs) return;
    mode_ = Mode::LongPressed;
    tapPending_ = false;
    Emit({Type::LongPress, first_.start.x, first_.start.y});
}

} // namespace tpw::touch
