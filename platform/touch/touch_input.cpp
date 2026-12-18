#include "touch_input.h"
#include "mobile_hooks.h"
#include "overlay.h"

#include <algorithm>
#include <cmath>

namespace tpw::touch {

namespace {
constexpr float kPanGain = 0.5f;
constexpr float kDoubleTapReach = 24.0f;   // a double tap this near the preview places it (the recogniser's own reach)
} // namespace

bool gEnabled = false;
std::function<bool(float& x, float& y)> gTapSnap;
std::function<void()> gEachPass;
ConfirmStyle gConfirmStyle = ConfirmStyle::Both;
std::function<bool()> gToolArmed;
std::function<bool(float x, float y)> gPointIsPark;
std::function<bool()> gStripShown;
std::function<void(const KeyBinding&)> gStripKey;
std::function<void()> gHintDismissed;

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
    UpdateTool();   // the game's tool as it is now, before this finger is read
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
    if (event.type == SDL_EVENT_FINGER_DOWN && before == 0) pressedChip_ = ChipAt(x, y);
    else if (event.type != SDL_EVENT_FINGER_MOTION) pressedChip_ = 0;
    Overlay().pressed = chipsShown_ ? pressedChip_ : 0;
    if (event.type == SDL_EVENT_FINGER_DOWN && before == 0) pressedOverlay_ = OverlayAt(x, y);
    else if (event.type != SDL_EVENT_FINGER_MOTION) pressedOverlay_ = 0;
    Overlay().pressedStrip = pressedOverlay_ >= 1 && pressedOverlay_ <= kStripButtonCount ? pressedOverlay_ - 1 : -1;
    Overlay().hintOkPressed = pressedOverlay_ == 100;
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
    UpdateTool();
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
    ignoreDrag_ = false;
    lastTapWasChip_ = false;
    pressedChip_ = 0;
    pressedOverlay_ = 0;
    Overlay().pressed = 0;
    Overlay().pressedStrip = -1;
    Overlay().hintOkPressed = false;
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
    if (!pointer_ || previewHeld_) return;   // a preview keeps the pointer in the park so the game's ghost stays under it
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
            HandleSingleTap(action, action.type == ActionType::DoubleTap);
            break;
        case ActionType::TwoFingerTap:
            lastTapWasChip_ = false;
            RightClickAt(action.x, action.y);
            break;
        case ActionType::DragBegin:
        case ActionType::HoldDragBegin:
            lastTapWasChip_ = false;
            // A finger that starts on a chip never drags the park.
            ignoreDrag_ = ChipAt(action.x, action.y) != 0 || OverlayAt(action.x, action.y) != 0;
            if (ignoreDrag_) break;
            Move(action.x, action.y);
            Button(SDL_BUTTON_LEFT, true);
            break;
        case ActionType::DragMove:
        case ActionType::HoldDragMove:
        case ActionType::LongPress:
            if (ignoreDrag_ && action.type != ActionType::LongPress) break;
            Move(action.x, action.y);
            break;
        case ActionType::DragEnd:
        case ActionType::HoldDragEnd:
            if (ignoreDrag_) {
                ignoreDrag_ = false;
                break;
            }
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


// ---- confirm style: previews, chips and the taps that must not repeat ----

// The window a finger last touched, else the one with the keyboard, else the first: the strip shows before any finger has come.
SDL_Window* TouchInput::TargetWindow() const {
    if (SDL_Window* window = SDL_GetWindowFromID(window_)) return window;
    if (SDL_Window* window = SDL_GetKeyboardFocus()) return window;
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    SDL_Window* first = windows != nullptr && count > 0 ? windows[0] : nullptr;
    SDL_free(windows);
    return first;
}

Insets TouchInput::SafeInsets() const {
    Insets insets;
    SDL_Window* window = TargetWindow();
    SDL_Rect safe{};
    int width = 0, height = 0;
    if (window != nullptr && SDL_GetWindowSafeArea(window, &safe) && SDL_GetWindowSize(window, &width, &height) &&
        safe.w > 0 && safe.h > 0) {
        insets.left = static_cast<float>(safe.x);
        insets.top = static_cast<float>(safe.y);
        insets.right = static_cast<float>(std::max(0, width - safe.x - safe.w));
        insets.bottom = static_cast<float>(std::max(0, height - safe.y - safe.h));
    }
    return insets;
}

int TouchInput::ChipAt(float x, float y) const {
    if (!chipsShown_) return 0;
    const OverlayState& overlay = Overlay();
    if (overlay.chips.confirm.Contains(x, y)) return 1;
    if (overlay.chips.cancel.Contains(x, y)) return 2;
    return 0;
}

void TouchInput::UpdateTool() {
    const bool armed = gToolArmed && gToolArmed();
    if (armed != toolArmed_) {
        toolArmed_ = armed;
        EndPreview();   // a tool coming or going starts the preview over
    }
    const bool show = armed && previewHeld_ && gConfirmStyle != ConfirmStyle::Gestures && width_ > 1 && height_ > 1;
    OverlayState& overlay = Overlay();
    if (show) overlay.chips = PlaceChips(previewX_, previewY_, width_, height_, SafeInsets(), overlay.rtl);
    chipsShown_ = show;
    overlay.chipsVisible = show;
    if (!show) overlay.pressed = 0;

    // The strip and the hint card, laid out on the window as it is now.
    int wide = 0, high = 0;
    SDL_Window* window = TargetWindow();
    const bool sized = window != nullptr && SDL_GetWindowSize(window, &wide, &high) && wide > 0 && high > 0;
    overlay.stripVisible = sized && gStripShown && gStripShown();
    if (overlay.stripVisible) overlay.strip = PlaceStrip(static_cast<float>(wide), static_cast<float>(high), SafeInsets(), overlay.rtl);
    else overlay.pressedStrip = -1;
    if (overlay.hintVisible && sized) overlay.hint = PlaceHint(static_cast<float>(wide), static_cast<float>(high), SafeInsets());
    else overlay.hintVisible = false;
}

int TouchInput::OverlayAt(float x, float y) const {
    const OverlayState& overlay = Overlay();
    if (overlay.hintVisible) {
        if (overlay.hint.ok.Contains(x, y)) return 100;
        if (overlay.hint.card.Contains(x, y)) return 101;
    }
    if (overlay.stripVisible) {
        const int button = StripButtonAt(overlay.strip, x, y);
        if (button >= 0) return 1 + button;
    }
    return 0;
}

// A tap on the hint card or the strip is the overlay's own: no click reaches the park under it.
bool TouchInput::HandleOverlayTap(float x, float y) {
    const int hit = OverlayAt(x, y);
    if (hit == 0) return false;
    lastTapWasChip_ = true;   // a double tap's second tap belongs to the same control
    OverlayState& overlay = Overlay();
    if (hit == 100) {
        overlay.hintVisible = false;
        overlay.hintOkPressed = false;
        if (gHintDismissed) gHintDismissed();
        return true;
    }
    if (hit == 101) return true;
    const StripButton button = static_cast<StripButton>(hit - 1);
    if (button == StripButton::Keyboard) {
        overlay.keyboardAsked = !overlay.keyboardAsked;
        return true;
    }
    if (button == StripButton::Cancel) EndPreview();   // the placement preview goes with the key
    const KeyBinding binding = BindingFor(button);
    if (gStripKey && keyFilter_.Accept(binding, static_cast<std::uint32_t>(time_))) gStripKey(binding);
    return true;
}

void TouchInput::EndPreview() {
    if (!previewHeld_) return;
    previewHeld_ = false;
    chipsShown_ = false;
    Overlay().chipsVisible = false;
    if (gesture_.ContactCount() == 0) Leave();
}

void TouchInput::Preview(float x, float y) {
    Move(x, y);   // the game's ghost follows the pointer; no button
    previewHeld_ = true;
    previewX_ = x;
    previewY_ = y;
}

void TouchInput::ClickAt(float x, float y) {
    Move(x, y);
    Button(SDL_BUTTON_LEFT, true);
    Button(SDL_BUTTON_LEFT, false);
}

void TouchInput::RightClickAt(float x, float y) {
    Move(x, y);
    Button(SDL_BUTTON_RIGHT, true);
    Button(SDL_BUTTON_RIGHT, false);
}

void TouchInput::HandleSingleTap(const Action& action, bool doubleTap) {
    // The second tap of a double tap that began on a chip belongs to the chip: whatever it did is done.
    if (doubleTap && lastTapWasChip_) {
        lastTapWasChip_ = false;
        return;
    }
    lastTapWasChip_ = false;
    float x = action.x, y = action.y;
    if (const int chip = ChipAt(x, y)) {
        lastTapWasChip_ = true;
        if (chip == 1) ClickAt(previewX_, previewY_);        // Place
        else RightClickAt(previewX_, previewY_);              // Cancel: the game's own right click
        return;
    }
    if (HandleOverlayTap(x, y)) return;
    // With a placement or paint tool armed, a tap on the park previews; a tap on one of the game's panels is a click as ever.
    const bool onPark = !gPointIsPark || gPointIsPark(x, y);
    if (toolArmed_ && onPark) {
        const bool nearPreview = previewHeld_ && std::hypot(x - previewX_, y - previewY_) <= kDoubleTapReach;
        if (doubleTap && nearPreview && gConfirmStyle != ConfirmStyle::Chips) {
            ClickAt(previewX_, previewY_);   // the double tap places what the first tap previewed
            return;
        }
        Preview(x, y);
        return;
    }
    if (gTapSnap) gTapSnap(x, y);
    ClickAt(x, y);
}

} // namespace tpw::touch
