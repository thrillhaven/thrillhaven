#include "touch_input.h"
#include "mobile_hooks.h"

#include <algorithm>

namespace tpw::touch {

namespace {
constexpr float kPanGain = 0.5f;
} // namespace

bool gEnabled = false;
std::function<bool(float& x, float& y)> gTapSnap;
std::function<void()> gEachPass;

bool ConfigureGameTouch(bool enabled) {
    gEnabled = enabled;
    return !enabled || SDL_SetHintWithPriority(SDL_HINT_TOUCH_MOUSE_EVENTS, "0", SDL_HINT_OVERRIDE);
}

bool TouchInput::Handle(const SDL_Event& event, const Dispatch& dispatch) {
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
        if (event.motion.which == SDL_TOUCH_MOUSEID) return true;
        Cancel(dispatch);
        return false;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (event.button.which == SDL_TOUCH_MOUSEID) return true;
        Cancel(dispatch);
        return false;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        return event.button.which == SDL_TOUCH_MOUSEID;
    case SDL_EVENT_MOUSE_WHEEL:
        if (event.wheel.which == SDL_TOUCH_MOUSEID) return true;
        Cancel(dispatch);
        return false;
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        break;
    default:
        return false;
    }

    const SDL_TouchFingerEvent& finger = event.tfinger;
    if (finger.touchID == SDL_MOUSE_TOUCHID) return true;
    if (gesture_.ContactCount() == 0 && event.type != SDL_EVENT_FINGER_DOWN) return true;
    if (gesture_.ContactCount() != 0 && (finger.touchID != device_ ||
        (finger.windowID != 0 && finger.windowID != window_))) return true;

    // SDL's mouse path expects window points, including on a high-density display.
    // The common mouse dispatcher then applies the game's fit and letterbox.
    const SDL_WindowID id = finger.windowID != 0 ? finger.windowID : window_;
    SDL_Window* window = SDL_GetWindowFromID(id);
    int width = 0, height = 0;
    if (window == nullptr || !SDL_GetWindowSize(window, &width, &height) || width <= 0 || height <= 0) return true;
    window_ = id;
    device_ = finger.touchID;
    width_ = static_cast<float>(width);
    height_ = static_cast<float>(height);
    const float x = finger.x * width, y = finger.y * height;
    time_ = std::max(time_, SDL_NS_TO_MS(finger.timestamp));
    const int before = gesture_.ContactCount();
    switch (event.type) {
    case SDL_EVENT_FINGER_DOWN: gesture_.OnFingerDown(finger.fingerID, x, y, time_); break;
    case SDL_EVENT_FINGER_MOTION: gesture_.OnFingerMove(finger.fingerID, x, y, time_); break;
    case SDL_EVENT_FINGER_UP: gesture_.OnFingerUp(finger.fingerID, x, y, time_); break;
    case SDL_EVENT_FINGER_CANCELED: gesture_.OnFingerCancel(finger.fingerID); break;
    }
    Drain(dispatch);
    const int remaining = gesture_.ContactCount();
    if (remaining == 0 || (before == 2 && remaining == 1)) Leave();
    return true;
}

void TouchInput::Poll(const Dispatch& dispatch) {
    if (gEachPass) gEachPass();
    time_ = std::max(time_, SDL_GetTicks());
    gesture_.Poll(time_);
    Drain(dispatch);
    bool delivered = false, panned = false;
    float panX = 0, panY = 0;
    while (!pending_.empty()) {
        const PendingEvent& item = pending_.front();
        const SDL_Event& event = item.pointer;
        if (event.type == 0) {
            if (delivered) break;
            panX += item.panX;
            panY += item.panY;
            panned = true;
        } else {
            if (panned) break;
            // The park updates its pointed cell in Process(). Let a pass run after
            // the hover before pressing, and between a press or final move and release.
            if (delivered && (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                              event.type == SDL_EVENT_MOUSE_BUTTON_UP)) break;
            Deliver(event, dispatch);
            delivered = true;
        }
        pending_.pop_front();
    }
    const Uint64 now = SDL_GetTicksNS();
    const Uint64 elapsed = previousPollNs_ == 0 ? SDL_NS_PER_SECOND / 60 : now - previousPollNs_;
    previousPollNs_ = now;
    // Drag the world with the fingers. Convert window fractions to the camera
    // input's rate so a faster presentation loop does not weaken the gesture.
    const float seconds = static_cast<float>(std::max<Uint64>(elapsed, 1)) / SDL_NS_PER_SECOND;
    tpw::mobile::SetDesktopCameraAxes(std::clamp(-panX * kPanGain / seconds, -1.0f, 1.0f),
                                     std::clamp(-panY * kPanGain / seconds, -1.0f, 1.0f));
}

void TouchInput::Cancel(const Dispatch& dispatch) {
    pending_.clear();
    if (held_ != 0) {
        x_ = deliveredX_;
        y_ = deliveredY_;
        Button(held_, false);
    }
    pointer_ = deliveredPointer_;
    Leave();
    for (const PendingEvent& item : pending_) Deliver(item.pointer, dispatch);
    pending_.clear();
    gesture_ = GestureRecognizer{};
    tpw::mobile::SetDesktopCameraAxes(0.0f, 0.0f);
}

void TouchInput::Deliver(const SDL_Event& event, const Dispatch& dispatch) {
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
        deliveredX_ = event.motion.x;
        deliveredY_ = event.motion.y;
        deliveredPointer_ = true;
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: held_ = event.button.button; break;
    case SDL_EVENT_MOUSE_BUTTON_UP: held_ = 0; break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE: deliveredPointer_ = false; break;
    }
    dispatch(event);
}

void TouchInput::Move(float x, float y) {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.windowID = window_;
    event.motion.x = x;
    event.motion.y = y;
    x_ = x;
    y_ = y;
    pointer_ = true;
    pending_.push_back({event});
}

void TouchInput::Button(Uint8 button, bool down) {
    SDL_Event event{};
    event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.windowID = window_;
    event.button.button = button;
    event.button.down = down;
    event.button.clicks = 1;
    event.button.x = x_;
    event.button.y = y_;
    pending_.push_back({event});
}

void TouchInput::Leave() {
    if (!pointer_) return;
    SDL_Event event{};
    event.type = SDL_EVENT_WINDOW_MOUSE_LEAVE;
    event.window.windowID = window_;
    pointer_ = false;
    pending_.push_back({event});
}

void TouchInput::Drain(const Dispatch& dispatch) {
    Action action;
    while (gesture_.PopAction(action)) {
        switch (action.type) {
        case ActionType::Tap:
        case ActionType::DoubleTap:
        case ActionType::TwoFingerTap: {
            const Uint8 button = action.type == ActionType::TwoFingerTap ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
            float x = action.x, y = action.y;
            if (button == SDL_BUTTON_LEFT && gTapSnap) gTapSnap(x, y);
            Move(x, y);
            Button(button, true);
            Button(button, false);
            break;
        }
        case ActionType::DragBegin:
        case ActionType::HoldDragBegin:
            Move(action.x, action.y);
            Button(SDL_BUTTON_LEFT, true);
            break;
        case ActionType::DragMove:
        case ActionType::HoldDragMove:
        case ActionType::LongPress:
            Move(action.x, action.y);
            break;
        case ActionType::DragEnd:
        case ActionType::HoldDragEnd:
            Button(SDL_BUTTON_LEFT, false);
            break;
        case ActionType::TwoFingerPan:
        case ActionType::TwoFingerHoldDrag:
            Leave();
            pending_.push_back({{}, action.dx / width_, action.dy / height_});
            break;
        case ActionType::PinchStep: {
            // The game's wheel path targets the window under the pointer.
            if (!pointer_ || x_ != action.x || y_ != action.y) Move(action.x, action.y);
            SDL_Event event{};
            event.type = SDL_EVENT_MOUSE_WHEEL;
            event.wheel.windowID = window_;
            event.wheel.mouse_x = action.x;
            event.wheel.mouse_y = action.y;
            event.wheel.y = static_cast<float>(action.direction);
            event.wheel.integer_y = action.direction;
            pending_.push_back({event});
            break;
        }
        case ActionType::Twist:
            break;
        case ActionType::GestureCancelled:
            Cancel(dispatch);
            break;
        }
        if (pending_.size() > 256) {
            Cancel(dispatch);
            return;
        }
    }
}

} // namespace tpw::touch
