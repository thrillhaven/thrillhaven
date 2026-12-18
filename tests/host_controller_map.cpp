// The controller layer's data and arithmetic with no SDL and no game: the mapping table, the settings and their remap, the dead
// zone and the pointer's curve, the trigger gate, the input-source switch (touch chips and the controller's guide), the echo guard
// and the guide's words.
#include "controller_map.h"
#include "echo_guard.h"
#include "input_source.h"
#include "touch/hotstrip.h"
#include "touch/touch_strings.h"

#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>

namespace {
using namespace tpw::controller;
int checks = 0, failures = 0;
void Check(bool good, const char* message) {
    ++checks;
    if (!good) {
        ++failures;
        std::fprintf(stderr, "controller map: FAIL: %s\n", message);
    }
}
bool Near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps; }
std::int16_t Raw(float share) { return static_cast<std::int16_t>(share * 32767.0f); }

void TestTable() {
    std::set<int> seen;
    for (const ButtonEntry& entry : kButtons) {
        Check(seen.insert(entry.button).second, "a button is in the table once");
        Check(entry.button >= 0 && entry.button < kPadButtonCount, "a table button is a real SDL button number");
        Check(entry.tap != Action::None, "every table row does something");
    }
    // The four face buttons are the remappable ones, in A B X Y order, with the defaults the spec asks for.
    const ButtonEntry* byButton[kPadButtonCount] = {};
    for (const ButtonEntry& entry : kButtons) byButton[entry.button] = &entry;
    Check(byButton[kSouth] && byButton[kSouth]->slot == 0 && byButton[kSouth]->tap == Action::LeftClick, "A is Click, slot 0");
    Check(byButton[kEast] && byButton[kEast]->slot == 1 && byButton[kEast]->tap == Action::Cancel, "B is Cancel, slot 1");
    Check(byButton[kWest] && byButton[kWest]->slot == 2 && byButton[kWest]->tap == Action::Map, "X is Map, slot 2");
    Check(byButton[kNorth] && byButton[kNorth]->slot == 3 && byButton[kNorth]->tap == Action::Keyboard, "Y is the keyboard, slot 3");
    Check(byButton[kLeftShoulder] && byButton[kLeftShoulder]->tap == Action::RotateLeft, "LB rotates left");
    Check(byButton[kRightShoulder] && byButton[kRightShoulder]->tap == Action::RotateRight, "RB rotates right");
    Check(byButton[kStart] && byButton[kStart]->tap == Action::Pause, "Start pauses");
    Check(byButton[kBack] && byButton[kBack]->tap == Action::Menu && byButton[kBack]->hold == Action::Guide, "Back is the menu, held the guide");
    int holds = 0;
    for (const ButtonEntry& entry : kButtons) holds += entry.hold != Action::None ? 1 : 0;
    Check(holds == 1, "only Back has a hold action");
    Check(kTriggers[0].axis == kLeftTrigger && kTriggers[0].action == Action::RightClick, "LT is the right click");
    Check(kTriggers[1].axis == kRightTrigger && kTriggers[1].action == Action::LeftClick, "RT is the left click");
    Check(kSticks[0].use == StickUse::Pointer && kSticks[0].xAxis == kLeftX && kSticks[0].yAxis == kLeftY, "the left stick is the pointer");
    Check(kSticks[1].use == StickUse::CameraPan && kSticks[1].xAxis == kRightX && kSticks[1].yAxis == kRightY, "the right stick pans the camera");
}

void TestKeysAreTheStripsOwn() {
    using tpw::touch::BindingFor;
    using tpw::touch::KeyBinding;
    using tpw::touch::KeyTable;
    using tpw::touch::StripButton;
    auto same = [](const KeyBinding& a, const KeyBinding& b) { return a.table == b.table && a.key == b.key && a.modifiers == b.modifiers; };
    Check(same(Info(Action::Cancel).key, BindingFor(StripButton::Cancel)), "Cancel is the strip's Cancel key");
    Check(same(Info(Action::Map).key, BindingFor(StripButton::Map)), "Map is the strip's Map key");
    Check(same(Info(Action::Pause).key, BindingFor(StripButton::Pause)), "Pause is the strip's Pause key");
    Check(same(Info(Action::RotateLeft).key, BindingFor(StripButton::RotateLeft)), "Rotate left is the strip's key");
    Check(same(Info(Action::RotateRight).key, BindingFor(StripButton::RotateRight)), "Rotate right is the strip's key");
    Check(Info(Action::Menu).key.table == KeyTable::Shortcuts && Info(Action::Menu).key.key == 27, "Menu is the shortcuts table's Escape");
    Check(Info(Action::Cancel).key.table == KeyTable::Game, "Cancel is the game table's Escape, not the menu's");
    Check(Info(Action::TurnLeft).kind == Kind::HeldKey && Info(Action::TurnLeft).key.table == KeyTable::Camera, "turning the camera holds a camera key");
    for (const ActionInfo& info : {Info(Action::Cancel), Info(Action::Map), Info(Action::Menu), Info(Action::Pause), Info(Action::SlowerTime),
                                   Info(Action::FasterTime), Info(Action::RotateLeft), Info(Action::RotateRight)})
        Check(info.kind == Kind::Key && info.key.table != KeyTable::None && !tpw::touch::IsCameraLetter(info.key), "a key action names a table and is no W A S D");
    Check(Info(Action::LeftClick).mouseButton == 1 && Info(Action::RightClick).mouseButton == 3, "clicks are SDL's left and right buttons");
    Check(Info(Action::ZoomIn).wheel == 1 && Info(Action::ZoomOut).wheel == -1, "zoom in is a wheel step forward");
    Check(Info(Action::None).kind == Kind::None, "None does nothing");
}

void TestSettings() {
    std::map<std::string, std::string> ini;
    auto get = [&](const char* key) { auto it = ini.find(key); return it == ini.end() ? std::string() : it->second; };
    Settings s = LoadSettings(get);
    Check(s.enabled && s.pointerSpeed == kPointerSpeedDefault && s.deadZonePercent == kDeadZoneDefault && s.triggersClick,
          "an empty launcher.ini is the defaults, controller on");
    Check(s.slots[0] == Action::LeftClick && s.slots[1] == Action::Cancel && s.slots[2] == Action::Map && s.slots[3] == Action::Keyboard,
          "the defaults for A B X Y");
    ini[kEnabledKey] = "0";
    ini[kPointerSpeedKey] = "9";
    ini[kDeadZoneKey] = "30";
    ini[kTriggersKey] = "0";
    ini[kButtonKeys[0]] = "cancel";
    ini[kButtonKeys[1]] = "click";
    ini[kButtonKeys[3]] = "pause";
    s = LoadSettings(get);
    Check(!s.enabled && s.pointerSpeed == 9 && s.deadZonePercent == 30 && !s.triggersClick, "saved values are read");
    Check(s.slots[0] == Action::Cancel && s.slots[1] == Action::LeftClick && s.slots[2] == Action::Map && s.slots[3] == Action::Pause, "remapped buttons");
    ini[kPointerSpeedKey] = "0";
    ini[kDeadZoneKey] = "99";
    ini[kButtonKeys[2]] = "fly";
    s = LoadSettings(get);
    Check(s.pointerSpeed == kPointerSpeedDefault && s.deadZonePercent == kDeadZoneDefault, "out-of-range numbers fall back to the default");
    Check(s.slots[2] == Action::Map, "an unknown button value falls back to the default");
    ini[kPointerSpeedKey] = "fast";
    Check(LoadSettings(get).pointerSpeed == kPointerSpeedDefault, "text where a number goes falls back");
    Check(LoadSettings({}).enabled, "no reader is the defaults");
    // The snapping pointer: on and Medium when launcher.ini says nothing; the two keys round-trip; anything else is the default.
    ini.clear();
    s = LoadSettings(get);
    Check(s.snapToButtons && s.snapStrength == SnapStrength::Medium, "an empty launcher.ini: snap on, Medium");
    ini[kSnapKey] = "0";
    ini[kSnapStrengthKey] = "high";
    s = LoadSettings(get);
    Check(!s.snapToButtons && s.snapStrength == SnapStrength::High, "snap off and High are read");
    ini[kSnapKey] = "1";
    ini[kSnapStrengthKey] = "low";
    s = LoadSettings(get);
    Check(s.snapToButtons && s.snapStrength == SnapStrength::Low, "snap on and Low are read");
    ini[kSnapStrengthKey] = "ludicrous";
    Check(LoadSettings(get).snapStrength == SnapStrength::Medium, "an unknown strength is Medium");
    for (int i = 0; i < kSnapStrengthCount; ++i) {
        ini[kSnapStrengthKey] = kSnapStrengthValues[i];
        Check(LoadSettings(get).snapStrength == static_cast<SnapStrength>(i), "every strength value round-trips");
        Check(std::string(kSnapStrengthWords[i]).find("\xE2\x80") == std::string::npos && !std::string(kSnapStrengthWords[i]).empty(), "the strength words are plain");
    }

    // The words the Settings box offers and the values launcher.ini keeps are the same list.
    for (std::size_t i = 0; i < kButtonChoiceCount; ++i)
        Check(ActionOf(kButtonChoiceValues[i]) != Action::None && std::string(ValueOf(ActionOf(kButtonChoiceValues[i]))) == kButtonChoiceValues[i],
              "every Settings choice names a real action and round-trips");
    Check(ActionOf(kButtonChoiceValues[0]) == Settings{}.slots[0] && ActionOf(kButtonChoiceValues[1]) == Settings{}.slots[1] &&
              ActionOf(kButtonChoiceValues[2]) == Settings{}.slots[2] && ActionOf(kButtonChoiceValues[3]) == Settings{}.slots[3],
          "the first four choices are the defaults for A B X Y");
    Check(ActionOf("") == Action::None && ActionOf("rotate") == Action::None, "an unknown value is None");

    Settings custom;
    custom.slots[0] = Action::Menu;
    const ButtonEntry* a = nullptr;
    for (const ButtonEntry& entry : kButtons)
        if (entry.button == kSouth) a = &entry;
    Check(a && ButtonAction(custom, *a, false) == Action::Menu, "a remapped A does the new action");
    Check(a && ButtonAction(custom, *a, true) == Action::None, "A has no hold action");
    const ButtonEntry* lb = nullptr;
    for (const ButtonEntry& entry : kButtons)
        if (entry.button == kLeftShoulder) lb = &entry;
    Check(lb && ButtonAction(custom, *lb, false) == Action::RotateLeft, "a button that is not remappable keeps its action");
    custom.triggersClick = false;
    Check(TriggerAction(custom, kTriggers[1]) == Action::None, "triggers off: RT does nothing");
    custom.triggersClick = true;
    Check(TriggerAction(custom, kTriggers[1]) == Action::LeftClick, "triggers on: RT clicks");
}

void TestSticks() {
    Check(StickVector(0, 0, 15).x == 0 && StickVector(0, 0, 15).y == 0, "a centred stick is nothing");
    Check(StickVector(Raw(0.10f), 0, 15).x == 0, "a push inside the dead zone is nothing");
    Check(StickVector(Raw(0.10f), Raw(0.10f), 15).x == 0, "the dead zone is a circle: a diagonal of 0.14 is still inside");
    const Vec2 edge = StickVector(Raw(0.151f), 0, 15);
    Check(edge.x > 0 && edge.x < 0.01f, "just past the edge starts from nothing (no jump)");
    const Vec2 full = StickVector(32767, 0, 15);
    Check(Near(full.x, 1.0f) && Near(full.y, 0.0f), "full travel is 1");
    const Vec2 left = StickVector(-32768, 0, 15);
    Check(Near(left.x, -1.0f), "full travel the other way is -1 (SDL's -32768 included)");
    const Vec2 diag = StickVector(Raw(0.7f), Raw(0.7f), 15);
    Check(Near(diag.x, diag.y) && std::sqrt(diag.x * diag.x + diag.y * diag.y) <= 1.0001f, "the direction is kept and the length never passes 1");
    const Vec2 wide = StickVector(Raw(0.2f), 0, 30);
    Check(wide.x == 0, "a wider dead zone swallows the same push");
    Check(StickVector(Raw(0.5f), 0, 40).x < StickVector(Raw(0.5f), 0, 10).x, "a wider dead zone leaves less of the same push");

    float last = -1;
    bool rising = true;
    for (int i = 0; i <= 20; ++i) {
        const float c = PointerCurve(i / 20.0f);
        if (c < last) rising = false;
        last = c;
    }
    Check(rising && Near(PointerCurve(0), 0) && Near(PointerCurve(1), 1), "the curve rises from 0 to 1");
    Check(PointerCurve(0.5f) < 0.5f, "the curve is fine near the middle (a half push is under half speed)");
    Check(Near(PointerCurve(2.0f), 1) && Near(PointerCurve(-1.0f), 0), "the curve clamps");

    Check(PointerPointsPerSecond(1, 1280) < PointerPointsPerSecond(5, 1280) && PointerPointsPerSecond(5, 1280) < PointerPointsPerSecond(10, 1280),
          "a higher speed setting is faster");
    Check(PointerPointsPerSecond(0, 1280) == PointerPointsPerSecond(1, 1280) && PointerPointsPerSecond(99, 1280) == PointerPointsPerSecond(10, 1280),
          "the speed setting clamps");
    Check(PointerPointsPerSecond(5, 2560) == 2 * PointerPointsPerSecond(5, 1280), "the speed scales with the window");

    // Full push right for a second at speed 5 in a 1280 window.
    Vec2 at{100, 100};
    at = StepPointer(at, {1, 0}, 1.0f, 5, 1280, 800);
    Check(Near(at.x, 100 + PointerPointsPerSecond(5, 1280), 0.01f) && at.y == 100, "full push moves the pointer at the full rate");
    at = StepPointer({100, 100}, {0.5f, 0}, 1.0f, 5, 1280, 800);
    Check(Near(at.x, 100 + PointerPointsPerSecond(5, 1280) * PointerCurve(0.5f), 0.01f), "half push moves it by the curve");
    at = StepPointer({1270, 790}, {1, 1}, 10.0f, 10, 1280, 800);
    Check(at.x == 1279 && at.y == 799, "the pointer stops at the window's last pixel");
    at = StepPointer({5, 5}, {-1, -1}, 10.0f, 10, 1280, 800);
    Check(at.x == 0 && at.y == 0, "and at the first");
    at = StepPointer({50, 60}, {0, 0}, 1.0f, 5, 1280, 800);
    Check(at.x == 50 && at.y == 60, "no push, no move");
    at = StepPointer({50, 60}, {1, 0}, 0.0f, 5, 1280, 800);
    Check(at.x == 50, "no time, no move");
    const Vec2 diagonalStep = StepPointer({0, 0}, {0.7071f, 0.7071f}, 1.0f, 5, 4000, 4000);
    Check(Near(diagonalStep.x, diagonalStep.y, 0.01f) && Near(std::sqrt(diagonalStep.x * diagonalStep.x * 2), PointerPointsPerSecond(5, 4000), 1.0f),
          "a diagonal is no faster than a straight push");

    const Vec2 pan = CameraPan({1, 0});
    Check(Near(pan.x, 1) && pan.y == 0, "a full camera push is 1");
    Check(CameraPan({0, 0}).x == 0, "no push, no pan");
    Check(std::fabs(CameraPan({0.5f, 0}).x) < 0.5f && CameraPan({0.5f, 0}).x > 0, "a half push pans less than half");
    Check(CameraPan({-0.6f, 0.0f}).x < 0, "the pan keeps the push's sign");

    Check(Near(TriggerLevel(0), 0) && Near(TriggerLevel(32767), 1) && Near(TriggerLevel(-5), 0), "a trigger's level is 0 to 1");
    TriggerGate gate;
    Check(!gate.Update(Raw(0.2f)) && !gate.Update(Raw(0.45f)), "a light pull is not a press");
    Check(gate.Update(Raw(0.55f)), "past half it presses");
    Check(gate.Update(Raw(0.4f)) && gate.Update(Raw(0.31f)), "easing off to the release level keeps it pressed (no chatter)");
    Check(!gate.Update(Raw(0.25f)), "under the release level it lets go");
    Check(!gate.Update(Raw(0.45f)), "and needs the press level again");
    gate.Update(Raw(0.9f));
    gate.Reset();
    Check(!gate.Pressed(), "reset lets go");
}

void TestSource() {
    SourceTracker tracker;
    Check(tracker.Current() == InputSource::Touch, "with nothing used, touch shows");
    Check(tracker.NoteController(1000) && tracker.Current() == InputSource::Controller, "a controller takes over when no finger has touched");
    Check(!tracker.NoteController(1010), "more controller input changes nothing");
    Check(tracker.NoteTouch(2000) && tracker.Current() == InputSource::Touch, "a finger takes it back at once");
    Check(!tracker.NoteController(2100) && tracker.Current() == InputSource::Touch, "a stick within the dwell of a touch does not take it");
    Check(!tracker.NoteController(2000 + kSourceDwellMs - 1), "still inside the dwell");
    Check(tracker.NoteController(2000 + kSourceDwellMs) && tracker.Current() == InputSource::Controller, "after the dwell the controller can");
    // A thumb resting on the screen (touch events every 50 ms) while a stick is in use: the controller never wins, so no flicker.
    SourceTracker rest;
    int flips = 0;
    for (std::uint32_t t = 0; t < 5000; t += 25) {
        if (t % 50 == 0 && rest.NoteTouch(t)) ++flips;
        if (rest.NoteController(t + 10)) ++flips;
    }
    Check(flips == 0 && rest.Current() == InputSource::Touch, "a resting finger and a stick in use together never flip the display");
    // A controller used while no finger touches: one flip, however long it goes on.
    SourceTracker steady;
    flips = 0;
    for (std::uint32_t t = 0; t < 5000; t += 16)
        if (steady.NoteController(t)) ++flips;
    Check(flips == 1, "steady controller use is one change");
    steady.Reset();
    Check(steady.Current() == InputSource::Touch, "reset goes back to touch");
    Source().Reset();
    Check(!ControllerInUse(), "the shared tracker starts on touch");
    Source().NoteController(100);
    Check(ControllerInUse(), "ControllerInUse follows the shared tracker");
    Source().Reset();
}

void TestEcho() {
    EchoGuard guard;
    // Pad first, its echo from a real mouse a moment later.
    Check(guard.PadDown(1000), "a pad press goes through");
    Check(guard.RealDown(1020), "the real mouse press 20 ms later is its echo: swallowed");
    Check(guard.RealUp(), "and so is its release");
    Check(guard.PadUp(), "the pad's own release goes through");
    // Real first, the pad's echo after.
    Check(!guard.RealDown(5000), "a real press goes through");
    Check(!guard.PadDown(5030), "the pad's press 30 ms later is an echo: dropped");
    Check(!guard.PadUp(), "and so is its release");
    Check(!guard.RealUp(), "the real release goes through");
    // Far apart: two presses.
    guard.Reset();
    Check(guard.PadDown(10000), "a pad press");
    Check(!guard.RealDown(10000 + kEchoMs + 1), "a real press a moment past the window is a second press");
    Check(!guard.RealUp(), "its release goes through");
    Check(guard.PadUp(), "the pad's release goes through");
    // A held pad button then a real press a second later.
    guard.Reset();
    guard.PadDown(0);
    Check(!guard.RealDown(1000), "a real click while the pad button is still held a second on is no echo");
    guard.Reset();
    Check(guard.PadDown(0) && guard.PadUp() && guard.PadDown(500) && guard.PadUp(), "pad presses on their own never drop");
    Check(!guard.RealDown(900) && !guard.RealUp() && !guard.RealDown(1500) && !guard.RealUp(), "real presses on their own never drop");
}

void TestWords() {
    Settings settings;
    std::vector<std::string> lines = GuideLines(settings);
    Check(lines.size() >= 8 && lines[0] == "Controller", "the guide has a title and a line for each control group");
    bool clean = true;
    for (const std::string& line : lines) {
        if (line.empty() || line.find("cp.") != std::string::npos || line.find("ct.") != std::string::npos) clean = false;
        if (line.find("\xE2\x80\x94") != std::string::npos || line.find("\xE2\x80\x93") != std::string::npos) clean = false;   // no em or en dash
    }
    Check(clean, "no line is empty, shows a raw id or has a dash");
    auto has = [&](const std::string& part) {
        for (const std::string& line : GuideLines(settings))
            if (line.find(part) != std::string::npos) return true;
        return false;
    };
    Check(has("A: Click") && has("B: Cancel") && has("X: Map") && has("Y: Keyboard"), "the guide names the four buttons by their actions");
    Check(has("RT: Click") && has("LT: Right click"), "and the triggers");
    settings.slots[0] = Action::Menu;
    settings.slots[3] = Action::Pause;
    settings.triggersClick = false;
    Check(has("A: Menu") && has("Y: Pause"), "a remap shows in the guide");
    Check(!has("RT:") && !has("LT:"), "triggers off: the guide does not promise them");
    Check(has("Hold Back"), "the guide says how to see it again");
    for (std::size_t i = 0; i < sizeof(kButtonChoiceWords) / sizeof(kButtonChoiceWords[0]); ++i)
        Check(std::string(kButtonChoiceWords[i]).size() > 0 && std::string(kButtonChoiceWords[i]).find('_') == std::string::npos, "the Settings words are plain");
    for (const Action action : {Action::LeftClick, Action::RightClick, Action::Cancel, Action::Map, Action::Menu, Action::Pause, Action::Keyboard,
                                Action::RotateLeft, Action::RotateRight, Action::ZoomIn, Action::ZoomOut, Action::TurnLeft, Action::TurnRight,
                                Action::SlowerTime, Action::FasterTime, Action::Guide})
        Check(!tpw::touch::Text(Info(action).wordId).empty(), "every action has a word");
    Check(LooksLikeKeyboardOrMouse("Steam Deck Keyboard") && LooksLikeKeyboardOrMouse("USB Optical MOUSE") && !LooksLikeKeyboardOrMouse("Steam Deck") &&
              !LooksLikeKeyboardOrMouse("Xbox Wireless Controller"),
          "devices that are keyboards or mice are told apart from pads");
}

}  // namespace

int main() {
    TestTable();
    TestKeysAreTheStripsOwn();
    TestSettings();
    TestSticks();
    TestSource();
    TestEcho();
    TestWords();
    std::printf("controller map: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
