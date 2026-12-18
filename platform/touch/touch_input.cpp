#include "touch_input.h"
#include "controller/input_source.h"
#include "mobile_hooks.h"
#include "overlay.h"
#include "platform.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

namespace tpw::touch {

namespace {
bool LogRequested() {
    const char* value = std::getenv("TPW_TOUCH_LOG");
    return value != nullptr && value[0] != '\0' && !(value[0] == '0' && value[1] == '\0');
}

// A window point as the game's pixel, the way a click is placed.
void GamePoint(float x, float y, int& gameX, int& gameY) {
    double mapX = x, mapY = y;
    tpw::MouseToGame(x, y, mapX, mapY);
    gameX = static_cast<int>(mapX);
    gameY = static_cast<int>(mapY);
}

const char* EventName(Uint32 type) {
    switch (type) {
    case SDL_EVENT_FINGER_DOWN: return "finger-down";
    case SDL_EVENT_FINGER_MOTION: return "finger-move";
    case SDL_EVENT_FINGER_UP: return "finger-up";
    case SDL_EVENT_FINGER_CANCELED: return "finger-cancel";
    case SDL_EVENT_MOUSE_MOTION: return "mouse-move";
    case SDL_EVENT_MOUSE_BUTTON_DOWN: return "mouse-down";
    case SDL_EVENT_MOUSE_BUTTON_UP: return "mouse-up";
    case SDL_EVENT_MOUSE_WHEEL: return "mouse-wheel";
    case SDL_EVENT_WINDOW_MOUSE_LEAVE: return "pointer-leave";
    default: return "event";
    }
}

constexpr float kPanGain = 0.5f;
constexpr float kDoubleTapReach = 24.0f;   // a double tap this near the preview places it (the recogniser's own reach)
} // namespace

bool gLogOn = LogRequested();
std::function<std::string()> gLogState;
std::function<void(const std::string&)> gLogSink;

void LogTouch(const char* format, ...) {
    char line[320];
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof line, format, args);
    va_end(args);
    char full[360];
    std::snprintf(full, sizeof full, "touch [pass %d]: %s", static_cast<int>(tpw::CurrentPass()), line);
    if (gLogSink) gLogSink(full);
    else tpw::Log("%s", full);
}

const char* ActionName(ActionType type) {
    switch (type) {
    case ActionType::Tap: return "Tap";
    case ActionType::DoubleTap: return "DoubleTap";
    case ActionType::LongPress: return "LongPress";
    case ActionType::DragBegin: return "DragBegin";
    case ActionType::DragMove: return "DragMove";
    case ActionType::DragEnd: return "DragEnd";
    case ActionType::HoldDragBegin: return "HoldDragBegin";
    case ActionType::HoldDragMove: return "HoldDragMove";
    case ActionType::HoldDragEnd: return "HoldDragEnd";
    case ActionType::TwoFingerPan: return "TwoFingerPan";
    case ActionType::PinchStep: return "PinchStep";
    case ActionType::Twist: return "Twist";
    case ActionType::TwoFingerTap: return "TwoFingerTap";
    case ActionType::TwoFingerHoldDrag: return "TwoFingerHoldDrag";
    case ActionType::GestureCancelled: return "GestureCancelled";
    }
    return "?";
}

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
        if (event.motion.which == SDL_TOUCH_MOUSEID) {
            TPW_TOUCH_LOG("mouse-move from SDL's own touch synthesis dropped");
            return true;
        }
        // A real mouse move that moves nothing is SDL's own sync (a pointer entering the window, a warp, a driver repeating its
        // last place), not a person at a mouse. While a finger owns the pointer it must neither drop the click the finger made
        // nor pull the game's pointer to the mouse's place: the finger's press would then land under the wrong control.
        if (event.motion.xrel == 0.0f && event.motion.yrel == 0.0f && TouchOwnsPointer()) {
            TPW_TOUCH_LOG("real mouse-move id=%u at (%.1f,%.1f) moved nothing: ignored while a finger has the pointer",
                          static_cast<unsigned>(event.motion.which), event.motion.x, event.motion.y);
            return true;
        }
        TPW_TOUCH_LOG("real mouse-move id=%u at (%.1f,%.1f) rel=(%.1f,%.1f) cancels touch (contacts=%d queued=%zu)",
                      static_cast<unsigned>(event.motion.which), event.motion.x, event.motion.y, event.motion.xrel,
                      event.motion.yrel, gesture_.ContactCount(), pending_.size());
        Cancel(dispatch);
        return false;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (event.button.which == SDL_TOUCH_MOUSEID) {
            TPW_TOUCH_LOG("mouse-down from SDL's own touch synthesis dropped");
            return true;
        }
        TPW_TOUCH_LOG("real mouse-down id=%u button=%d cancels touch (contacts=%d queued=%zu)",
                      static_cast<unsigned>(event.button.which), event.button.button, gesture_.ContactCount(), pending_.size());
        Cancel(dispatch);
        return false;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (event.button.which == SDL_TOUCH_MOUSEID) TPW_TOUCH_LOG("mouse-up from SDL's own touch synthesis dropped");
        return event.button.which == SDL_TOUCH_MOUSEID;
    case SDL_EVENT_MOUSE_WHEEL:
        if (event.wheel.which == SDL_TOUCH_MOUSEID) {
            TPW_TOUCH_LOG("mouse-wheel from SDL's own touch synthesis dropped");
            return true;
        }
        TPW_TOUCH_LOG("real mouse-wheel id=%u cancels touch (contacts=%d queued=%zu)",
                      static_cast<unsigned>(event.wheel.which), gesture_.ContactCount(), pending_.size());
        Cancel(dispatch);
        return false;
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        break;
    case SDL_EVENT_WINDOW_MOUSE_ENTER:
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        // Not touch's: the game gets them as ever. Logged, since a pointer or focus change between a finger's move and press is what
        // would send the press to no window.
        TPW_TOUCH_LOG("window event %s (contacts=%d queued=%zu)",
                      event.type == SDL_EVENT_WINDOW_MOUSE_ENTER ? "pointer-enter" : event.type == SDL_EVENT_WINDOW_MOUSE_LEAVE ? "pointer-leave"
                      : event.type == SDL_EVENT_WINDOW_FOCUS_GAINED ? "focus-gained" : "focus-lost",
                      gesture_.ContactCount(), pending_.size());
        return false;
    default:
        return false;
    }

    const SDL_TouchFingerEvent& finger = event.tfinger;
    if (finger.touchID == SDL_MOUSE_TOUCHID) {
        TPW_TOUCH_LOG("%s from SDL's mouse-as-touch device dropped", EventName(event.type));
        return true;
    }
    // A finger always takes the display back from a controller, before anything below reads what is shown: the first tap after a
    // controller was in use must find the strip and the chips in place (platform/controller/input_source.h).
    if (controller::Source().NoteTouch(SDL_GetTicks())) TPW_TOUCH_LOG("a finger: touch controls show again");
    UpdateTool();   // the game's tool as it is now, before this finger is read
    if (gesture_.ContactCount() == 0 && event.type != SDL_EVENT_FINGER_DOWN) {
        TPW_TOUCH_LOG("%s id=%lld ignored: no contact is down", EventName(event.type), static_cast<long long>(finger.fingerID));
        return true;
    }
    if (gesture_.ContactCount() != 0 && (finger.touchID != device_ ||
        (finger.windowID != 0 && finger.windowID != window_))) {
        TPW_TOUCH_LOG("%s id=%lld ignored: another device or window than the contact's", EventName(event.type),
                      static_cast<long long>(finger.fingerID));
        return true;
    }

    // SDL's mouse path expects window points, including on a high-density display.
    // The common mouse dispatcher then applies the game's fit and letterbox.
    const SDL_WindowID id = finger.windowID != 0 ? finger.windowID : window_;
    SDL_Window* window = SDL_GetWindowFromID(id);
    int width = 0, height = 0;
    if (window == nullptr || !SDL_GetWindowSize(window, &width, &height) || width <= 0 || height <= 0) {
        TPW_TOUCH_LOG("%s id=%lld ignored: window %u has no size", EventName(event.type), static_cast<long long>(finger.fingerID),
                      static_cast<unsigned>(id));
        return true;
    }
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
    if (gLogOn && (event.type != SDL_EVENT_FINGER_MOTION || before != 0)) {
        int gameX = 0, gameY = 0;
        GamePoint(x, y, gameX, gameY);
        TPW_TOUCH_LOG("%s id=%lld norm=(%.3f,%.3f) window=(%.1f,%.1f) of %dx%d game=(%d,%d) contacts=%d chip=%d overlay=%d t=%llu",
                      EventName(event.type), static_cast<long long>(finger.fingerID), finger.x, finger.y, x, y, width, height,
                      gameX, gameY, before, pressedChip_, pressedOverlay_, static_cast<unsigned long long>(time_));
    }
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

// A finger is down, a click it made is still queued, or the game still has the pointer where a finger put it.
bool TouchInput::TouchOwnsPointer() const {
    return gesture_.ContactCount() != 0 || !pending_.empty() || deliveredPointer_ || previewHeld_ || held_ != 0;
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
    if (gLogOn) {
        int gameX = 0, gameY = 0;
        switch (event.type) {
        case SDL_EVENT_MOUSE_MOTION:
            GamePoint(event.motion.x, event.motion.y, gameX, gameY);
            TPW_TOUCH_LOG("inject mouse-move window=(%.1f,%.1f) game=(%d,%d)", event.motion.x, event.motion.y, gameX, gameY);
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            GamePoint(event.button.x, event.button.y, gameX, gameY);
            TPW_TOUCH_LOG("inject %s button=%d window=(%.1f,%.1f) game=(%d,%d)", EventName(event.type), event.button.button,
                          event.button.x, event.button.y, gameX, gameY);
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            TPW_TOUCH_LOG("inject mouse-wheel step=%d at window=(%.1f,%.1f)", static_cast<int>(event.wheel.integer_y),
                          event.wheel.mouse_x, event.wheel.mouse_y);
            break;
        case SDL_EVENT_WINDOW_MOUSE_LEAVE: TPW_TOUCH_LOG("inject pointer-leave"); break;
        default: break;
        }
    }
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
        if (gLogOn && action.type != ActionType::DragMove && action.type != ActionType::HoldDragMove) {
            int gameX = 0, gameY = 0;
            GamePoint(action.x, action.y, gameX, gameY);
            TPW_TOUCH_LOG("action %s window=(%.1f,%.1f) game=(%d,%d) chip=%d overlay=%d tool=%d", ActionName(action.type),
                          action.x, action.y, gameX, gameY, ChipAt(action.x, action.y), OverlayAt(action.x, action.y),
                          toolArmed_ ? 1 : 0);
        }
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
    // While a controller is in use the chips, the strip and the hint card stay hidden (a finger brings them back at once).
    const bool yield = controller::ControllerInUse();
    const bool show = armed && previewHeld_ && !yield && gConfirmStyle != ConfirmStyle::Gestures && width_ > 1 && height_ > 1;
    OverlayState& overlay = Overlay();
    if (show) overlay.chips = PlaceChips(previewX_, previewY_, width_, height_, SafeInsets(), overlay.rtl);
    chipsShown_ = show;
    overlay.chipsVisible = show;
    if (!show) overlay.pressed = 0;

    // The strip and the hint card, laid out on the window as it is now.
    int wide = 0, high = 0;
    SDL_Window* window = TargetWindow();
    const bool sized = window != nullptr && SDL_GetWindowSize(window, &wide, &high) && wide > 0 && high > 0;
    overlay.stripVisible = sized && !yield && gStripShown && gStripShown();
    if (overlay.stripVisible) overlay.strip = PlaceStrip(static_cast<float>(wide), static_cast<float>(high), SafeInsets(), overlay.rtl);
    else overlay.pressedStrip = -1;
    if (overlay.hintVisible && sized && !yield) overlay.hint = PlaceHint(static_cast<float>(wide), static_cast<float>(high), SafeInsets());
    else overlay.hintVisible = false;
    if (yield) overlay.pressedStrip = -1;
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
    const bool accepted = gStripKey && keyFilter_.Accept(binding, static_cast<std::uint32_t>(time_));
    TPW_TOUCH_LOG("strip button %d: key table=%d code=%d %s", hit - 1, static_cast<int>(binding.table), binding.key,
                  accepted ? "sent" : (gStripKey ? "dropped as a repeat" : "dropped: no key sink"));
    if (accepted) gStripKey(binding);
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
    if (gLogOn && gLogState) TPW_TOUCH_LOG("tap state: %s", gLogState().c_str());
    if (const int chip = ChipAt(x, y)) {
        lastTapWasChip_ = true;
        TPW_TOUCH_LOG("tap is the %s chip", chip == 1 ? "Place" : "Cancel");
        if (chip == 1) ClickAt(previewX_, previewY_);        // Place
        else RightClickAt(previewX_, previewY_);              // Cancel: the game's own right click
        return;
    }
    if (HandleOverlayTap(x, y)) return;
    // With a placement or paint tool armed, a tap on the park previews; a tap on one of the game's panels is a click as ever.
    const bool onPark = !gPointIsPark || gPointIsPark(x, y);
    if (toolArmed_ && onPark) {
        TPW_TOUCH_LOG("tap previews: a tool is armed and the point is the park (no click is sent)");
        const bool nearPreview = previewHeld_ && std::hypot(x - previewX_, y - previewY_) <= kDoubleTapReach;
        if (doubleTap && nearPreview && gConfirmStyle != ConfirmStyle::Chips) {
            ClickAt(previewX_, previewY_);   // the double tap places what the first tap previewed
            return;
        }
        Preview(x, y);
        return;
    }
    if (gTapSnap && gTapSnap(x, y)) TPW_TOUCH_LOG("tap snapped to the control beside it: window=(%.1f,%.1f)", x, y);
    TPW_TOUCH_LOG("tap is a click at window=(%.1f,%.1f)%s", x, y, onPark ? " (park)" : " (a panel)");
    ClickAt(x, y);
}

} // namespace tpw::touch
