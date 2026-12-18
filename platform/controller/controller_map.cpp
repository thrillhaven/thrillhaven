#include "controller_map.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

#include "touch/touch_strings.h"

namespace tpw::controller {

namespace {

// Every action's row: how it is sent, and the kit's string id of its name. The key codes are the entries of
// overrides/src/game/keyboard.cpp (the same ones the touch strip sends): the game table's "abort requesters" 27, "turn
// clockwise" 44 and "counterclockwise" 46, "slow down time" 27904 and "speed up time" 27392; the shortcuts table's "menu" 27
// and "map" 32; the system table's "pause" 80; the camera table's left and right arrows 0x2500 and 0x2700.
constexpr ActionInfo kActions[] = {
    {Action::None, Kind::None, {}, 0, 0, ""},
    {Action::LeftClick, Kind::MouseButton, {}, 1, 0, "cp.act.click"},
    {Action::RightClick, Kind::MouseButton, {}, 3, 0, "cp.act.rightClick"},
    {Action::Cancel, Kind::Key, {touch::KeyTable::Game, 27, 0}, 0, 0, "cp.act.cancel"},
    {Action::Map, Kind::Key, {touch::KeyTable::Shortcuts, 32, 0}, 0, 0, "cp.act.map"},
    {Action::Menu, Kind::Key, {touch::KeyTable::Shortcuts, 27, 0}, 0, 0, "cp.act.menu"},
    {Action::Pause, Kind::Key, {touch::KeyTable::System, 80, 0}, 0, 0, "cp.act.pause"},
    {Action::Keyboard, Kind::KeyboardToggle, {}, 0, 0, "cp.act.keyboard"},
    {Action::RotateLeft, Kind::Key, {touch::KeyTable::Game, 46, 0}, 0, 0, "cp.act.rotate"},
    {Action::RotateRight, Kind::Key, {touch::KeyTable::Game, 44, 0}, 0, 0, "cp.act.rotate"},
    {Action::ZoomIn, Kind::WheelStep, {}, 0, 1, "cp.act.zoomIn"},
    {Action::ZoomOut, Kind::WheelStep, {}, 0, -1, "cp.act.zoomOut"},
    {Action::TurnLeft, Kind::HeldKey, {touch::KeyTable::Camera, 0x2500, 0}, 0, 0, "cp.act.turn"},
    {Action::TurnRight, Kind::HeldKey, {touch::KeyTable::Camera, 0x2700, 0}, 0, 0, "cp.act.turn"},
    {Action::SlowerTime, Kind::Key, {touch::KeyTable::Game, 27904, 0}, 0, 0, "cp.act.slower"},
    {Action::FasterTime, Kind::Key, {touch::KeyTable::Game, 27392, 0}, 0, 0, "cp.act.faster"},
    {Action::Guide, Kind::GuideToggle, {}, 0, 0, "cp.act.guide"},
};

int Int(const std::string& text, int fallback, int low, int high) {
    if (text.empty()) return fallback;
    char* end = nullptr;
    const long value = std::strtol(text.c_str(), &end, 10);
    if (end == text.c_str() || *end != '\0' || value < low || value > high) return fallback;
    return static_cast<int>(value);
}

std::string Lower(std::string_view text) {
    std::string out(text);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

const char* PadName(int axisOrButton, bool isAxis) {
    if (isAxis) return axisOrButton == kLeftTrigger ? "LT" : "RT";
    return "";
}

}  // namespace

const ActionInfo& Info(Action action) {
    for (const ActionInfo& info : kActions)
        if (info.action == action) return info;
    return kActions[0];
}

const char* ValueOf(Action action) {
    switch (action) {
    case Action::LeftClick: return "click";
    case Action::Cancel: return "cancel";
    case Action::Map: return "map";
    case Action::Keyboard: return "keyboard";
    case Action::Menu: return "menu";
    case Action::Pause: return "pause";
    default: return "";
    }
}

Action ActionOf(std::string_view value) {
    for (Action action : {Action::LeftClick, Action::Cancel, Action::Map, Action::Keyboard, Action::Menu, Action::Pause})
        if (value == ValueOf(action)) return action;
    return Action::None;
}

Settings LoadSettings(const std::function<std::string(const char* key)>& get) {
    Settings settings;
    if (!get) return settings;
    settings.enabled = get(kEnabledKey) != "0";
    settings.pointerSpeed = Int(get(kPointerSpeedKey), kPointerSpeedDefault, kPointerSpeedMin, kPointerSpeedMax);
    settings.deadZonePercent = Int(get(kDeadZoneKey), kDeadZoneDefault, kDeadZoneMin, kDeadZoneMax);
    settings.triggersClick = get(kTriggersKey) != "0";
    for (int slot = 0; slot < 4; ++slot) {
        const Action chosen = ActionOf(get(kButtonKeys[slot]));
        if (chosen != Action::None) settings.slots[slot] = chosen;
    }
    settings.snapToButtons = get(kSnapKey) != "0";
    const std::string strength = get(kSnapStrengthKey);
    for (int i = 0; i < kSnapStrengthCount; ++i)
        if (strength == kSnapStrengthValues[i]) settings.snapStrength = static_cast<SnapStrength>(i);
    return settings;
}

Action ButtonAction(const Settings& settings, const ButtonEntry& entry, bool hold) {
    if (hold) return entry.hold;
    if (entry.slot >= 0 && entry.slot < 4) return settings.slots[entry.slot];
    return entry.tap;
}

Action TriggerAction(const Settings& settings, const TriggerEntry& entry) {
    return settings.triggersClick ? entry.action : Action::None;
}

Vec2 StickVector(std::int16_t x, std::int16_t y, int deadZonePercent) {
    const float fx = std::max(-1.0f, static_cast<float>(x) / 32767.0f);
    const float fy = std::max(-1.0f, static_cast<float>(y) / 32767.0f);
    const float length = std::sqrt(fx * fx + fy * fy);
    const float zone = static_cast<float>(std::clamp(deadZonePercent, 0, 90)) / 100.0f;
    if (length <= zone || length <= 0.0f) return {};
    const float rise = std::min((length - zone) / (1.0f - zone), 1.0f);
    return {fx / length * rise, fy / length * rise};
}

float PointerCurve(float magnitude) {
    const float m = std::clamp(magnitude, 0.0f, 1.0f);
    return m * (0.25f + 0.75f * m);   // a push of half the travel moves at 3/8 of full speed
}

float PointerPointsPerSecond(int speedSetting, float windowWidth) {
    const int s = std::clamp(speedSetting, kPointerSpeedMin, kPointerSpeedMax);
    return windowWidth * (0.18f + 0.075f * static_cast<float>(s - 1));
}

Vec2 StepPointer(Vec2 at, Vec2 push, float seconds, int speedSetting, float windowWidth, float windowHeight) {
    const float magnitude = std::sqrt(push.x * push.x + push.y * push.y);
    if (magnitude <= 0.0f || seconds <= 0.0f) return at;
    const float rate = PointerPointsPerSecond(speedSetting, windowWidth) * PointerCurve(magnitude) / magnitude;
    at.x = std::clamp(at.x + push.x * rate * seconds, 0.0f, std::max(0.0f, windowWidth - 1.0f));
    at.y = std::clamp(at.y + push.y * rate * seconds, 0.0f, std::max(0.0f, windowHeight - 1.0f));
    return at;
}

float TriggerLevel(std::int16_t raw) { return std::clamp(static_cast<float>(raw) / 32767.0f, 0.0f, 1.0f); }

Vec2 CameraPan(Vec2 push) {
    const float magnitude = std::sqrt(push.x * push.x + push.y * push.y);
    if (magnitude <= 0.0f) return {};
    const float scale = PointerCurve(magnitude) / magnitude;
    return {push.x * scale, push.y * scale};
}

bool TriggerGate::Update(std::int16_t raw) {
    const float level = TriggerLevel(raw);
    if (!pressed_ && level >= kTriggerPress) pressed_ = true;
    else if (pressed_ && level < kTriggerRelease) pressed_ = false;
    return pressed_;
}

std::vector<std::string> GuideLines(const Settings& settings) {
    using touch::Text;
    auto word = [](Action action) { return Text(Info(action).wordId); };
    std::vector<std::string> lines;
    lines.push_back(Text("cp.title"));
    lines.push_back(Text("cp.stick.left") + ": " + Text("cp.stick.pointer") + "     " + Text("cp.stick.right") + ": " +
                    Text("cp.stick.camera"));
    lines.push_back(std::string(kButtonNames[0]) + ": " + word(settings.slots[0]) + "     " + kButtonNames[1] + ": " +
                    word(settings.slots[1]));
    lines.push_back(std::string(kButtonNames[2]) + ": " + word(settings.slots[2]) + "     " + kButtonNames[3] + ": " +
                    word(settings.slots[3]));
    if (settings.triggersClick) {
        // The right trigger first, as the player's finger meets it.
        std::string line;
        for (int i = static_cast<int>(sizeof kTriggers / sizeof kTriggers[0]) - 1; i >= 0; --i) {
            if (!line.empty()) line += "     ";
            line += std::string(PadName(kTriggers[i].axis, true)) + ": " + word(TriggerAction(settings, kTriggers[i]));
        }
        lines.push_back(line);
    }
    lines.push_back(Text("cp.shoulders") + ": " + word(Action::RotateLeft));
    lines.push_back(Text("cp.dpad") + ": " + word(Action::ZoomIn) + ", " + word(Action::TurnLeft));
    lines.push_back(Text("cp.start") + ": " + word(Action::Pause) + "     " + Text("cp.back") + ": " + word(Action::Menu));
    lines.push_back(Text("cp.hold"));
    return lines;
}

bool LooksLikeKeyboardOrMouse(std::string_view deviceName) {
    const std::string name = Lower(deviceName);
    return name.find("keyboard") != std::string::npos || name.find("mouse") != std::string::npos;
}

}  // namespace tpw::controller
