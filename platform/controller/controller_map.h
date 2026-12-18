// What each control of a gamepad does, as data, and the arithmetic of the sticks and triggers. No SDL here: the buttons and
// axes are SDL's standard layout as plain numbers (controller_input.cpp checks them against SDL's own), so a host test can
// feed levels in and read decisions out.
//
// THE MAPPING IS ONE TABLE: kButtons, kTriggers and kSticks below. A different layout is a different table, nothing else.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "controller_keys.h"
#include "touch/hotstrip.h"

namespace tpw::controller {

// SDL's standard gamepad layout (SDL_GamepadButton and SDL_GamepadAxis), by number.
enum PadButton : int {
    kSouth = 0, kEast = 1, kWest = 2, kNorth = 3, kBack = 4, kGuide = 5, kStart = 6, kLeftStick = 7, kRightStick = 8,
    kLeftShoulder = 9, kRightShoulder = 10, kDpadUp = 11, kDpadDown = 12, kDpadLeft = 13, kDpadRight = 14, kPadButtonCount = 15
};
enum PadAxis : int {
    kLeftX = 0, kLeftY = 1, kRightX = 2, kRightY = 3, kLeftTrigger = 4, kRightTrigger = 5, kPadAxisCount = 6
};

// What a control can do. Every one goes through an input path the game already has: a mouse event, a key in one of the
// game's key tables (touch's strip sends the same keys), or the camera's own stick axes.
enum class Action {
    None,
    LeftClick, RightClick,        // the pointer's buttons (held while the control is held: a drag)
    Cancel,                       // the game's own Escape: abort a placement or a requester
    Map, Menu, Pause,             // the map, the main menu, pause
    Keyboard,                     // the on-screen keyboard (as the touch strip's Keyboard button)
    RotateLeft, RotateRight,      // turn the object being placed
    ZoomIn, ZoomOut,              // the wheel's step, repeating while held
    TurnLeft, TurnRight,          // turn the camera (the camera table's arrow keys, held)
    SlowerTime, FasterTime,       // the game's time keys
    Guide                         // show the button guide
};

enum class Kind { None, MouseButton, Key, HeldKey, WheelStep, KeyboardToggle, GuideToggle };

struct ActionInfo {
    Action action;
    Kind kind;
    touch::KeyBinding key;   // Key, HeldKey
    int mouseButton;         // MouseButton: SDL's number (1 left, 3 right)
    int wheel;               // WheelStep: +1 in, -1 out
    const char* wordId;      // the kit's string id of its name (controller_map.cpp, touch_strings)
};
const ActionInfo& Info(Action action);

// One button's row. `tap` is what a press does; with a `hold`, the press waits: released within kHoldMs it does `tap` (on the
// release), held that long it does `hold` once and the release does nothing. `slot` is 0..3 for A, B, X, Y (set in Settings),
// else -1.
struct ButtonEntry {
    int button;
    Action tap;
    Action hold;
    int slot;
};
inline constexpr std::uint32_t kHoldMs = 1200;

inline constexpr ButtonEntry kButtons[] = {
    {kSouth, Action::LeftClick, Action::None, 0},        // A: confirm, click
    {kEast, Action::Cancel, Action::None, 1},            // B: cancel
    {kWest, Action::Map, Action::None, 2},               // X: map
    {kNorth, Action::Keyboard, Action::None, 3},         // Y: on-screen keyboard
    {kLeftShoulder, Action::RotateLeft, Action::None, -1},
    {kRightShoulder, Action::RotateRight, Action::None, -1},
    {kStart, Action::Pause, Action::None, -1},
    {kBack, Action::Menu, Action::Guide, -1},            // Back: the menu; held, the button guide
    {kDpadUp, Action::ZoomIn, Action::None, -1},
    {kDpadDown, Action::ZoomOut, Action::None, -1},
    {kDpadLeft, Action::TurnLeft, Action::None, -1},
    {kDpadRight, Action::TurnRight, Action::None, -1},
    {kLeftStick, Action::SlowerTime, Action::None, -1},  // pressing the left stick
    {kRightStick, Action::FasterTime, Action::None, -1}, // pressing the right stick
};

// A trigger is a button that comes in levels: pressed at kTriggerPress of its travel, released at kTriggerRelease.
struct TriggerEntry {
    int axis;
    Action action;
};
inline constexpr TriggerEntry kTriggers[] = {
    {kLeftTrigger, Action::RightClick},
    {kRightTrigger, Action::LeftClick},
};
inline constexpr float kTriggerPress = 0.5f, kTriggerRelease = 0.3f;

enum class StickUse { Pointer, CameraPan };
struct StickEntry {
    int xAxis, yAxis;
    StickUse use;
};
inline constexpr StickEntry kSticks[] = {
    {kLeftX, kLeftY, StickUse::Pointer},
    {kRightX, kRightY, StickUse::CameraPan},
};

// The player's choices (launcher.ini, the Settings box's Controller section).
struct Settings {
    bool enabled = true;
    int pointerSpeed = kPointerSpeedDefault;   // kPointerSpeedMin..kPointerSpeedMax
    int deadZonePercent = kDeadZoneDefault;    // kDeadZoneMin..kDeadZoneMax
    bool triggersClick = true;
    Action slots[4] = {Action::LeftClick, Action::Cancel, Action::Map, Action::Keyboard};   // A, B, X, Y
    bool snapToButtons = true;                          // the pointer settles on buttons (only ever while a controller is in use)
    SnapStrength snapStrength = kSnapStrengthDefault;
};

// Reads the settings through `get` (launcher.ini's value for a key, empty when absent). Anything out of range or unknown falls
// back to the default; nothing throws.
Settings LoadSettings(const std::function<std::string(const char* key)>& get);

// The action a button (or its hold) does under the player's settings.
Action ButtonAction(const Settings& settings, const ButtonEntry& entry, bool hold);
// The action a trigger does: None when the player turned the triggers off.
Action TriggerAction(const Settings& settings, const TriggerEntry& entry);

// The settings value of an action ("click", ...), and the action of a value; None for anything else.
const char* ValueOf(Action action);
Action ActionOf(std::string_view value);

// ---- the sticks and triggers ----

struct Vec2 {
    float x = 0, y = 0;
};

// A stick's push as a vector of length 0..1: nothing inside the (circular) dead zone, then rising from 0 at its edge to 1 at
// full travel, in the stick's own direction. x and y are SDL's -32768..32767 (down and right positive).
Vec2 StickVector(std::int16_t x, std::int16_t y, int deadZonePercent);
// The acceleration curve: slow and fine near the middle, quick at the edge (magnitude 0..1 to 0..1).
float PointerCurve(float magnitude);
// Window points per second at full push, for a speed setting and a window width.
float PointerPointsPerSecond(int speedSetting, float windowWidth);
// The pointer after `seconds` of a push, kept inside the window (0..width-1, 0..height-1).
Vec2 StepPointer(Vec2 at, Vec2 push, float seconds, int speedSetting, float windowWidth, float windowHeight);
// A trigger's level, 0..1, from SDL's 0..32767.
float TriggerLevel(std::int16_t raw);
// The camera's stick axes (tpw::mobile::CameraAxes): the push with the same curve, each -1..1.
Vec2 CameraPan(Vec2 push);

// A trigger as a button: true while pressed (past kTriggerPress, until it falls under kTriggerRelease).
class TriggerGate {
public:
    bool Update(std::int16_t raw);
    bool Pressed() const { return pressed_; }
    void Reset() { pressed_ = false; }

private:
    bool pressed_ = false;
};

// ---- words ----

// The button guide's lines, in words, for the player's own settings (the title first). Read through touch_strings so a
// translation is a table.
std::vector<std::string> GuideLines(const Settings& settings);

// A device whose name says it is a keyboard or a mouse (some virtual devices are reported as gamepads): never read as a pad.
bool LooksLikeKeyboardOrMouse(std::string_view deviceName);

}  // namespace tpw::controller
