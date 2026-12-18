#include "controller_input.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

#include "mobile_hooks.h"
#include "platform.h"
#include "touch/overlay.h"

namespace tpw::controller {

// The layer's numbers are SDL's standard layout, written down without SDL in controller_map.h: they must agree.
static_assert(kSouth == SDL_GAMEPAD_BUTTON_SOUTH && kEast == SDL_GAMEPAD_BUTTON_EAST && kWest == SDL_GAMEPAD_BUTTON_WEST &&
              kNorth == SDL_GAMEPAD_BUTTON_NORTH && kBack == SDL_GAMEPAD_BUTTON_BACK && kGuide == SDL_GAMEPAD_BUTTON_GUIDE &&
              kStart == SDL_GAMEPAD_BUTTON_START && kLeftStick == SDL_GAMEPAD_BUTTON_LEFT_STICK &&
              kRightStick == SDL_GAMEPAD_BUTTON_RIGHT_STICK && kLeftShoulder == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER &&
              kRightShoulder == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER && kDpadUp == SDL_GAMEPAD_BUTTON_DPAD_UP &&
              kDpadDown == SDL_GAMEPAD_BUTTON_DPAD_DOWN && kDpadLeft == SDL_GAMEPAD_BUTTON_DPAD_LEFT &&
              kDpadRight == SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
              "the controller map's buttons are SDL's");
static_assert(kLeftX == SDL_GAMEPAD_AXIS_LEFTX && kLeftY == SDL_GAMEPAD_AXIS_LEFTY && kRightX == SDL_GAMEPAD_AXIS_RIGHTX &&
              kRightY == SDL_GAMEPAD_AXIS_RIGHTY && kLeftTrigger == SDL_GAMEPAD_AXIS_LEFT_TRIGGER &&
              kRightTrigger == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER && kPadAxisCount == SDL_GAMEPAD_AXIS_COUNT,
              "the controller map's axes are SDL's");

bool gEnabled = false;
Settings gSettings;
std::function<void(const touch::KeyBinding&, KeyPhase)> gKey;
std::function<bool()> gInPark;
std::function<void()> gUpdateKeyboard;
std::function<void()> gGuideSeen;
bool gGuideAlreadySeen = false;
std::function<void(const std::string&)> gLogSink;

namespace {
bool LogRequested() {
    const char* value = std::getenv("TPW_CONTROLLER_LOG");
    return value != nullptr && value[0] != '\0' && !(value[0] == '0' && value[1] == '\0');
}

void Say(const char* format, ...) __attribute__((format(printf, 1, 2)));
void Say(const char* format, ...) {
    char line[300];
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof line, format, args);
    va_end(args);
    if (gLogSink) gLogSink(std::string("controller: ") + line);
    else tpw::Log("controller: %s", line);
}

constexpr std::uint32_t kZoomFirstRepeatMs = 350, kZoomRepeatMs = 130;
constexpr std::size_t kMaxQueued = 256;

int Index(int sdlButton) { return sdlButton == SDL_BUTTON_RIGHT ? 1 : 0; }
}  // namespace

bool gLogOn = LogRequested();
#define CONTROLLER_LOG(...) do { if (::tpw::controller::gLogOn) Say(__VA_ARGS__); } while (0)

Frame CurrentFrame() {
    Frame frame;
    frame.nowNs = SDL_GetTicksNS();
    SDL_Window* window = SDL_GetKeyboardFocus();
    if (window == nullptr) {
        int count = 0;
        SDL_Window** windows = SDL_GetWindows(&count);
        if (windows != nullptr && count > 0) window = windows[0];
        SDL_free(windows);
    }
    if (window == nullptr) return frame;
    int wide = 0, high = 0;
    if (!SDL_GetWindowSize(window, &wide, &high)) return frame;
    frame.window = SDL_GetWindowID(window);
    frame.width = static_cast<float>(wide);
    frame.height = static_cast<float>(high);
    SDL_Rect safe{};
    if (SDL_GetWindowSafeArea(window, &safe) && safe.w > 0 && safe.h > 0) {
        frame.safe.left = static_cast<float>(safe.x);
        frame.safe.top = static_cast<float>(safe.y);
        frame.safe.right = static_cast<float>(std::max(0, wide - safe.x - safe.w));
        frame.safe.bottom = static_cast<float>(std::max(0, high - safe.y - safe.h));
    }
    if (SDL_GetMouseFocus() == window) {
        SDL_GetMouseState(&frame.pointerX, &frame.pointerY);
        frame.pointerKnown = true;
    }
    return frame;
}

std::uint32_t ControllerInput::MsOf(const SDL_Event& event, std::uint64_t fallbackNs) {
    const std::uint64_t ns = event.common.timestamp != 0 ? event.common.timestamp : fallbackNs;
    return static_cast<std::uint32_t>(ns / SDL_NS_PER_MS);
}

EchoGuard& ControllerInput::GuardFor(int sdlButton) { return guards_[Index(sdlButton)]; }

// ---- events ----

bool ControllerInput::Handle(const SDL_Event& event, const Dispatch& dispatch) {
    if (!gEnabled) return false;
    switch (event.type) {
    case SDL_EVENT_GAMEPAD_ADDED: {
        const SDL_JoystickID id = event.gdevice.which;
        const char* name = SDL_GetGamepadNameForID(id);
        if (name != nullptr && LooksLikeKeyboardOrMouse(name)) {
            ignored_.insert(id);
            Say("%s is reported as a gamepad but is a keyboard or mouse: ignored", name);
            return false;
        }
        pads_.insert(id);
        Say("%s connected (%d connected)%s", name != nullptr ? name : "a gamepad", static_cast<int>(pads_.size()),
            name != nullptr && std::string(name).find("Steam") != std::string::npos ? ", Steam Input's own" : "");
        return false;
    }
    case SDL_EVENT_GAMEPAD_REMOVED: {
        const SDL_JoystickID id = event.gdevice.which;
        ignored_.erase(id);
        if (pads_.erase(id) != 0) {
            Say("a gamepad disconnected (%d left)", static_cast<int>(pads_.size()));
            if (pads_.empty()) Release(dispatch);
        }
        return false;
    }
    case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
        if (ignored_.count(event.gaxis.which) != 0) return true;
        const int axis = event.gaxis.axis;
        if (axis < 0 || axis >= kPadAxisCount) return true;
        axes_[axis] = event.gaxis.value;
        const std::uint32_t ms = MsOf(event, nowNs_);
        if (axis == kLeftTrigger || axis == kRightTrigger) {
            OnTrigger(axis, event.gaxis.value, ms);
        } else {
            const int zone = gSettings.deadZonePercent;
            const Vec2 push = StickVector(axes_[axis < kRightX ? kLeftX : kRightX], axes_[axis < kRightX ? kLeftY : kRightY], zone);
            if (push.x != 0.0f || push.y != 0.0f) NoteActive(ms);
        }
        return true;
    }
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        if (ignored_.count(event.gbutton.which) != 0) return true;
        OnButton(event.gbutton.button, event.gbutton.down, MsOf(event, nowNs_));
        return true;
    case SDL_EVENT_MOUSE_MOTION:
        // A real mouse (Steam Input's trackpad, a USB mouse) moving: the virtual pointer follows it, so the next stick push
        // starts where the player's pointer is, not where the stick last left it.
        if (event.motion.which != SDL_TOUCH_MOUSEID && (event.motion.xrel != 0.0f || event.motion.yrel != 0.0f)) {
            pointer_ = {event.motion.x, event.motion.y};
            pointerKnown_ = true;
            delivered_ = queued_ = pointer_;
            deliveredKnown_ = queuedKnown_ = true;
        }
        return false;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        if (event.button.which == SDL_TOUCH_MOUSEID) return false;
        if (event.button.button != SDL_BUTTON_LEFT && event.button.button != SDL_BUTTON_RIGHT) return false;
        EchoGuard& guard = GuardFor(event.button.button);
        const std::uint32_t ms = MsOf(event, nowNs_);
        const bool swallow = event.button.down ? guard.RealDown(ms) : guard.RealUp();
        if (swallow) CONTROLLER_LOG("a real mouse button %d %s dropped: it echoes the pad's", event.button.button,
                                    event.button.down ? "press" : "release");
        return swallow;
    }
    default:
        return false;
    }
}

void ControllerInput::NoteActive(std::uint32_t nowMs) {
    if (Source().NoteController(nowMs)) Say("in use: chips and strip hide");
}

void ControllerInput::EnsurePointer() {
    if (pointerKnown_) return;
    pointer_ = frame_.pointerKnown ? Vec2{frame_.pointerX, frame_.pointerY} : Vec2{frame_.width * 0.5f, frame_.height * 0.5f};
    pointerKnown_ = true;
}

void ControllerInput::OnTrigger(int axis, std::int16_t value, std::uint32_t nowMs) {
    for (int i = 0; i < 2; ++i) {
        const TriggerEntry& entry = kTriggers[i];
        if (entry.axis != axis) continue;
        const bool before = gates_[i].Pressed();
        const bool after = gates_[i].Update(value);
        if (before == after) return;
        if (after) {
            NoteActive(nowMs);
            if (guideOpen_) {
                DismissGuide();
                triggerAction_[i] = Action::None;
                return;
            }
            triggerAction_[i] = TriggerAction(gSettings, entry);
            Start(triggerAction_[i], nowMs);
        } else {
            End(triggerAction_[i], nowMs);
            triggerAction_[i] = Action::None;
        }
        return;
    }
}

void ControllerInput::OnButton(int button, bool down, std::uint32_t nowMs) {
    if (button < 0 || button >= kPadButtonCount) return;
    const ButtonEntry* entry = nullptr;
    for (const ButtonEntry& candidate : kButtons)
        if (candidate.button == button) entry = &candidate;
    if (entry == nullptr) return;
    Held& held = buttons_[button];
    CONTROLLER_LOG("button %d %s", button, down ? "down" : "up");
    if (down) {
        if (held.down) return;
        NoteActive(nowMs);
        held = Held{};
        held.down = true;
        held.downMs = nowMs;
        if (guideOpen_) {   // any button closes the guide, and does nothing else
            DismissGuide();
            held.swallowed = true;
            return;
        }
        if (entry->hold == Action::None) {
            held.started = ButtonAction(gSettings, *entry, false);
            Start(held.started, nowMs);
        }
        return;
    }
    if (!held.down) return;
    held.down = false;
    if (held.swallowed) return;
    if (entry->hold != Action::None) {
        if (held.holdFired) return;
        const Action tap = ButtonAction(gSettings, *entry, false);
        Start(tap, nowMs);
        End(tap, nowMs);
        return;
    }
    End(held.started, nowMs);
    held.started = Action::None;
}

// ---- actions ----

void ControllerInput::Start(Action action, std::uint32_t nowMs) {
    const ActionInfo& info = Info(action);
    switch (info.kind) {
    case Kind::None: break;
    case Kind::MouseButton: MouseHolder(info.mouseButton, true, nowMs); break;
    case Kind::Key:
        CONTROLLER_LOG("key table %d code %d", static_cast<int>(info.key.table), info.key.key);
        if (gKey) gKey(info.key, KeyPhase::Tap);
        break;
    case Kind::HeldKey: {
        const int side = action == Action::TurnRight ? 1 : 0;
        if (!turnHeld_[side]) {
            turnHeld_[side] = true;
            if (gKey) gKey(info.key, KeyPhase::Down);
        }
        break;
    }
    case Kind::WheelStep: {
        const int side = info.wheel > 0 ? 0 : 1;
        zoomHeld_[side] = true;
        nextZoomMs_[side] = nowMs + kZoomFirstRepeatMs;
        QueueWheel(info.wheel);
        break;
    }
    case Kind::KeyboardToggle: {
        touch::OverlayState& overlay = touch::Overlay();
        overlay.keyboardAsked = !overlay.keyboardAsked;
        break;
    }
    case Kind::GuideToggle:
        guideOpen_ = !guideOpen_;
        if (!guideOpen_) DismissGuide();
        break;
    }
}

void ControllerInput::End(Action action, std::uint32_t nowMs) {
    const ActionInfo& info = Info(action);
    switch (info.kind) {
    case Kind::MouseButton: MouseHolder(info.mouseButton, false, nowMs); break;
    case Kind::HeldKey: {
        const int side = action == Action::TurnRight ? 1 : 0;
        if (turnHeld_[side]) {
            turnHeld_[side] = false;
            if (gKey) gKey(info.key, KeyPhase::Up);
        }
        break;
    }
    case Kind::WheelStep: zoomHeld_[info.wheel > 0 ? 0 : 1] = false; break;
    default: break;
    }
}

// Two controls can hold the same pointer button (A and the right trigger both click): it goes down with the first and up with
// the last.
void ControllerInput::MouseHolder(int button, bool down, std::uint32_t nowMs) {
    const int side = Index(button);
    if (down) {
        if (holders_[side]++ != 0) return;
        if (!GuardFor(button).PadDown(nowMs)) {
            CONTROLLER_LOG("pad press of button %d dropped: a real mouse press just came", button);
            return;
        }
        EnsurePointer();
        QueueMotion();
        QueueButton(button, true);
    } else {
        if (holders_[side] == 0) return;
        if (--holders_[side] != 0) return;
        if (GuardFor(button).PadUp()) QueueButton(button, false);
    }
}

// ---- injection ----

void ControllerInput::QueueMotion() {
    if (queuedKnown_ && queued_.x == pointer_.x && queued_.y == pointer_.y) return;
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.windowID = frame_.window;
    event.motion.x = pointer_.x;
    event.motion.y = pointer_.y;
    // Coalesce: a motion queued behind another motion replaces it (only where the pointer ended matters).
    if (!pending_.empty() && pending_.back().type == SDL_EVENT_MOUSE_MOTION) pending_.back() = event;
    else pending_.push_back(event);
    queued_ = pointer_;
    queuedKnown_ = true;
}

void ControllerInput::QueueButton(int sdlButton, bool down) {
    SDL_Event event{};
    event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.windowID = frame_.window;
    event.button.button = static_cast<Uint8>(sdlButton);
    event.button.down = down;
    event.button.clicks = 1;
    event.button.x = pointer_.x;
    event.button.y = pointer_.y;
    pending_.push_back(event);
}

void ControllerInput::QueueWheel(int step) {
    EnsurePointer();
    QueueMotion();   // the game's wheel path targets the window under the pointer
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_WHEEL;
    event.wheel.windowID = frame_.window;
    event.wheel.mouse_x = pointer_.x;
    event.wheel.mouse_y = pointer_.y;
    event.wheel.y = static_cast<float>(step);
    event.wheel.integer_y = step;
    pending_.push_back(event);
}

void ControllerInput::Deliver(const SDL_Event& event, const Dispatch& dispatch) {
    if (event.type == SDL_EVENT_MOUSE_MOTION) {
        delivered_ = {event.motion.x, event.motion.y};
        deliveredKnown_ = true;
    }
    CONTROLLER_LOG("inject type %u at (%.1f,%.1f)", static_cast<unsigned>(event.type),
                   event.type == SDL_EVENT_MOUSE_MOTION ? event.motion.x : event.type == SDL_EVENT_MOUSE_WHEEL ? event.wheel.mouse_x : event.button.x,
                   event.type == SDL_EVENT_MOUSE_MOTION ? event.motion.y : event.type == SDL_EVENT_MOUSE_WHEEL ? event.wheel.mouse_y : event.button.y);
    dispatch(event);
}

// The park updates its pointed cell in Process(): a pass must run between the pointer's arrival and a press, and between a press
// and its release (the touch layer's rule, for the same reason).
void ControllerInput::DeliverQueued(const Dispatch& dispatch) {
    if (pending_.size() > kMaxQueued) pending_.clear();   // nothing ran for a long while: the old moves are stale
    bool delivered = false;
    while (!pending_.empty()) {
        const SDL_Event& event = pending_.front();
        if (delivered && (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP)) break;
        Deliver(event, dispatch);
        delivered = true;
        pending_.pop_front();
    }
}

void ControllerInput::Poll(const Dispatch& dispatch) {
    if (!gEnabled) return;
    nowNs_ = frame_.nowNs;
    touch::OverlayState& overlay = touch::Overlay();
    const bool idle = pads_.empty() && pending_.empty() && !guideOpen_;
    if (idle) {
        if (overlay.guideVisible) overlay.guideVisible = false;
        previousPollNs_ = 0;
        return;
    }
    const std::uint32_t nowMs = static_cast<std::uint32_t>(nowNs_ / SDL_NS_PER_MS);
    const float seconds = previousPollNs_ == 0 || nowNs_ <= previousPollNs_
                              ? 1.0f / 60.0f
                              : std::min(static_cast<float>(nowNs_ - previousPollNs_) / static_cast<float>(SDL_NS_PER_SECOND), 0.1f);
    previousPollNs_ = nowNs_;

    // A button held long enough does its hold action once.
    for (const ButtonEntry& entry : kButtons) {
        Held& held = buttons_[entry.button];
        if (entry.hold == Action::None || !held.down || held.holdFired || held.swallowed) continue;
        if (nowMs - held.downMs < kHoldMs) continue;
        held.holdFired = true;
        Start(entry.hold, nowMs);
    }
    // The wheel keys repeat while held.
    for (int side = 0; side < 2; ++side) {
        if (!zoomHeld_[side] || static_cast<std::int32_t>(nowMs - nextZoomMs_[side]) < 0) continue;
        nextZoomMs_[side] = nowMs + kZoomRepeatMs;
        QueueWheel(side == 0 ? 1 : -1);
    }
    // The left stick moves the pointer.
    if (frame_.width > 1.0f && frame_.height > 1.0f) {
        for (const StickEntry& stick : kSticks) {
            if (stick.use != StickUse::Pointer) continue;
            const Vec2 push = StickVector(axes_[stick.xAxis], axes_[stick.yAxis], gSettings.deadZonePercent);
            if (push.x == 0.0f && push.y == 0.0f) continue;
            EnsurePointer();
            const Vec2 next = StepPointer(pointer_, push, seconds, gSettings.pointerSpeed, frame_.width, frame_.height);
            if (next.x != pointer_.x || next.y != pointer_.y) {
                pointer_ = next;
                QueueMotion();
            }
        }
    }
    // The right stick scrolls the camera as the camera keys do, added to what a two-finger touch pan set this pass.
    for (const StickEntry& stick : kSticks) {
        if (stick.use != StickUse::CameraPan) continue;
        const Vec2 pan = CameraPan(StickVector(axes_[stick.xAxis], axes_[stick.yAxis], gSettings.deadZonePercent));
        if (pan.x == 0.0f && pan.y == 0.0f) continue;
        float x = 0, y = 0;
        tpw::mobile::CameraAxes(x, y);
        tpw::mobile::SetDesktopCameraAxes(std::clamp(x + pan.x, -1.0f, 1.0f), std::clamp(y + pan.y, -1.0f, 1.0f));
    }
    DeliverQueued(dispatch);
    if (gUpdateKeyboard) gUpdateKeyboard();
    UpdateGuide(nowMs);
}

// ---- the button guide ----

void ControllerInput::UpdateGuide(std::uint32_t) {
    touch::OverlayState& overlay = touch::Overlay();
    const bool inUse = ControllerInUse();
    if (!guideOpen_ && inUse && !gGuideAlreadySeen && !guideAutoShown_ && gInPark && gInPark()) {
        guideOpen_ = true;   // the first time a controller is used in a park
        guideAutoShown_ = true;
    }
    const bool show = guideOpen_ && inUse && frame_.width > 0 && frame_.height > 0;
    if (show) {
        overlay.guideLines = GuideLines(gSettings);
        overlay.guide = touch::PlaceCard(frame_.width, frame_.height, frame_.safe, 420.0f, 380.0f);
    }
    overlay.guideVisible = show;
}

void ControllerInput::DismissGuide() {
    guideOpen_ = false;
    touch::Overlay().guideVisible = false;
    if (gGuideAlreadySeen) return;
    gGuideAlreadySeen = true;
    if (gGuideSeen) gGuideSeen();
}

// ---- letting go ----

void ControllerInput::Release(const Dispatch& dispatch) {
    pending_.clear();
    for (int side = 0; side < 2; ++side) {
        if (holders_[side] != 0) {
            holders_[side] = 0;
            const int button = side == 0 ? SDL_BUTTON_LEFT : SDL_BUTTON_RIGHT;
            if (GuardFor(button).PadUp()) {
                SDL_Event event{};
                event.type = SDL_EVENT_MOUSE_BUTTON_UP;
                event.button.windowID = frame_.window;
                event.button.button = static_cast<Uint8>(button);
                event.button.clicks = 1;
                event.button.x = pointer_.x;
                event.button.y = pointer_.y;
                if (dispatch) Deliver(event, dispatch);
            }
        }
        zoomHeld_[side] = false;
        if (turnHeld_[side]) {
            turnHeld_[side] = false;
            if (gKey) gKey(Info(side == 0 ? Action::TurnLeft : Action::TurnRight).key, KeyPhase::Up);
        }
    }
    for (Held& held : buttons_) held = Held{};
    for (std::int16_t& level : axes_) level = 0;
    for (TriggerGate& gate : gates_) gate.Reset();
    triggerAction_[0] = triggerAction_[1] = Action::None;
    queuedKnown_ = false;
    previousPollNs_ = 0;
    touch::Overlay().guideVisible = false;
}

}  // namespace tpw::controller
