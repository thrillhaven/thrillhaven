#include "touch_input.h"

#include <algorithm>

namespace tpw::touch {

bool gEnabled = false;

bool ConfigureGameTouch(bool enabled) {
    gEnabled = enabled;
    return !enabled || SDL_SetHintWithPriority(SDL_HINT_TOUCH_MOUSE_EVENTS, "0", SDL_HINT_OVERRIDE);
}

bool TouchInput::Handle(const SDL_Event& event, const Dispatch& dispatch) {
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
        if (event.motion.which == SDL_TOUCH_MOUSEID) return true;
        pointer_ = false;
        return false;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (event.button.which == SDL_TOUCH_MOUSEID) return true;
        pointer_ = false;
        return false;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        return event.button.which == SDL_TOUCH_MOUSEID;
    case SDL_EVENT_MOUSE_WHEEL:
        if (event.wheel.which == SDL_TOUCH_MOUSEID) return true;
        pointer_ = false;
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
    if (window == nullptr || !SDL_GetWindowSize(window, &width, &height)) return true;
    window_ = id;
    device_ = finger.touchID;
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
    if (held_ == SDL_BUTTON_RIGHT && before == 2 && remaining == 1)
        Button(SDL_BUTTON_RIGHT, false, dispatch);
    if (remaining == 0 || (before == 2 && remaining == 1)) Leave(dispatch);
    return true;
}

void TouchInput::Poll(const Dispatch& dispatch) {
    time_ = std::max(time_, SDL_GetTicks());
    gesture_.Poll(time_);
    Drain(dispatch);
}

void TouchInput::Cancel(const Dispatch& dispatch) {
    if (held_ != 0) Button(held_, false, dispatch);
    Leave(dispatch);
    gesture_ = GestureRecognizer{};
}

void TouchInput::Move(float x, float y, const Dispatch& dispatch) {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.windowID = window_;
    event.motion.x = x;
    event.motion.y = y;
    x_ = x;
    y_ = y;
    pointer_ = true;
    dispatch(event);
}

void TouchInput::Button(Uint8 button, bool down, const Dispatch& dispatch) {
    SDL_Event event{};
    event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.windowID = window_;
    event.button.button = button;
    event.button.down = down;
    event.button.clicks = 1;
    event.button.x = x_;
    event.button.y = y_;
    held_ = down ? button : 0;
    dispatch(event);
}

void TouchInput::Leave(const Dispatch& dispatch) {
    if (!pointer_) return;
    SDL_Event event{};
    event.type = SDL_EVENT_WINDOW_MOUSE_LEAVE;
    event.window.windowID = window_;
    pointer_ = false;
    dispatch(event);
}

void TouchInput::Drain(const Dispatch& dispatch) {
    Action action;
    while (gesture_.PopAction(action)) {
        switch (action.type) {
        case ActionType::Tap:
        case ActionType::DoubleTap:
        case ActionType::TwoFingerTap: {
            const Uint8 button = action.type == ActionType::TwoFingerTap ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
            Move(action.x, action.y, dispatch);
            Button(button, true, dispatch);
            Button(button, false, dispatch);
            break;
        }
        case ActionType::DragBegin:
        case ActionType::HoldDragBegin:
            Move(action.x, action.y, dispatch);
            Button(SDL_BUTTON_LEFT, true, dispatch);
            break;
        case ActionType::DragMove:
        case ActionType::HoldDragMove:
        case ActionType::LongPress:
            Move(action.x, action.y, dispatch);
            break;
        case ActionType::DragEnd:
        case ActionType::HoldDragEnd:
            Button(SDL_BUTTON_LEFT, false, dispatch);
            break;
        case ActionType::TwoFingerPan:
        case ActionType::TwoFingerHoldDrag:
            if (held_ == 0) {
                Move(action.x - action.dx, action.y - action.dy, dispatch);
                Button(SDL_BUTTON_RIGHT, true, dispatch);
            }
            Move(action.x, action.y, dispatch);
            break;
        case ActionType::PinchStep: {
            // The game's wheel path targets the window under the pointer.
            if (!pointer_ || x_ != action.x || y_ != action.y) Move(action.x, action.y, dispatch);
            SDL_Event event{};
            event.type = SDL_EVENT_MOUSE_WHEEL;
            event.wheel.windowID = window_;
            event.wheel.mouse_x = action.x;
            event.wheel.mouse_y = action.y;
            event.wheel.y = static_cast<float>(action.direction);
            event.wheel.integer_y = action.direction;
            dispatch(event);
            break;
        }
        case ActionType::Twist:
            break;
        case ActionType::GestureCancelled:
            if (held_ != 0) Button(held_, false, dispatch);
            Leave(dispatch);
            break;
        }
    }
}

} // namespace tpw::touch
