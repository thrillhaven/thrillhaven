// touch_ui_targets.cpp: hit slop and the 44 point target checker, over the game's window tree.
#include "touch_ui_targets.h"

#include "game_ui_tree.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>

#include "Game.h"
#include "InterfaceWindow.h"
#include "LLCellSystem.h"
#include "Mouse.h"
#include "keyboard.h"
#include "UI_Base.h"
#include "platform.h"
#include "controller/controller_input.h"
#include "touch/touch_input.h"
#include "touch/overlay.h"
#include "ui_controls.h"
#include "TPMain.h"
#include "ui_main.h"

namespace tpw {
void GameToMouse(double gameX, double gameY, double& x, double& y);   // platform/window.cpp
}

namespace tpw::touch {

namespace {

// For the checker's report: how many windows of each kind the walk met (index: kind).
int gWindowsSeen[16];

bool Pressable(int kind) { return IsPressableKind(kind); }

void Walk(InterfaceWindow* window, int owner, std::vector<FoundTarget>& out) { WalkGameWindows(window, owner, out, gWindowsSeen); }

bool SnapTap(float& x, float& y) {
    if (gUIRootWindow == nullptr || gUIActive == 0 || gUICaptureDevice != nullptr) return false;
    int16_t unitX = 0, unitY = 0;
    if (!PointsToUnits(x, y, unitX, unitY)) return false;
    InterfaceWindow* under = gUIRootWindow->PointIn(unitX, unitY);
    InterfaceWindow* owner = OwnerOf(under);
    if (owner == nullptr || Pressable(under->WhatAmI())) return false;   // the bare park, or already on a control
    std::vector<FoundTarget> found;
    Walk(owner, OwnerNumber(owner), found);
    std::vector<Target> targets;
    targets.reserve(found.size());
    for (const FoundTarget& item : found) targets.push_back({item.box, item.owner, item.id});
    const SlopResult result = ResolveSlop(targets, OwnerNumber(owner), x, y);
    if (!result.snapped) return false;
    x = result.x;
    y = result.y;
    return true;
}

// A test run's log of the tool state (TPW_TOUCH_TOOL_LOG=FILE, never set for a player): a line each time it changes.
void LogToolState() {
    static const char* const path = std::getenv("TPW_TOUCH_TOOL_LOG");
    if (path == nullptr || *path == '\0') return;
    static int pass = 0;
    static int lastMouse = -2, lastCell = -2, lastPark = -1, lastArmed = -1;
    ++pass;
    const bool park = InPark();
    const int mouse = park && gMouseMode != nullptr ? gMouseMode->GetMode() : -1;
    const int cell = park ? LLCC_SystemGetMode() : -1;
    const int armed = ToolArmed() ? 1 : 0;
    if (mouse == lastMouse && cell == lastCell && (park ? 1 : 0) == lastPark && armed == lastArmed) return;
    lastMouse = mouse;
    lastCell = cell;
    lastPark = park ? 1 : 0;
    lastArmed = armed;
    if (FILE* file = std::fopen(path, "a")) {
        std::fprintf(file, "pass %d: park %d mouse mode %d cell mode %d armed %d\n", pass, lastPark, mouse, cell, armed);
        std::fclose(file);
    }
}

// ---- test-only finger taps (TPW_TOUCH_TEST_TAPS="PASS,X,Y;PASS,X,Y", never set for a player): real SDL finger events, so a
// run without a touch screen goes through the same path a finger does. X and Y are game pixels; a tap is a finger down at
// PASS and up three passes later.

struct TestTap {
    int pass = 0;
    float gameX = 0, gameY = 0;
};

std::vector<TestTap> ParseTestTaps(const char* text) {
    std::vector<TestTap> taps;
    std::string all = text != nullptr ? text : "";
    size_t begin = 0;
    while (begin < all.size()) {
        size_t end = all.find(';', begin);
        if (end == std::string::npos) end = all.size();
        TestTap tap;
        if (std::sscanf(all.substr(begin, end - begin).c_str(), "%d,%f,%f", &tap.pass, &tap.gameX, &tap.gameY) == 3) taps.push_back(tap);
        begin = end + 1;
    }
    return taps;
}

void PushFinger(SDL_EventType type, SDL_FingerID id, float gameX, float gameY) {
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    if (windows == nullptr || count < 1) return;
    SDL_Window* window = windows[0];
    SDL_free(windows);
    int width = 0, height = 0;
    SDL_GetWindowSize(window, &width, &height);
    double x = 0, y = 0;
    GameToMouse(gameX, gameY, x, y);
    SDL_Event event{};
    event.type = type;
    event.tfinger.timestamp = SDL_GetTicksNS();
    event.tfinger.touchID = 7;   // not SDL_MOUSE_TOUCHID: a finger of a touch screen that is not there
    event.tfinger.fingerID = id;
    event.tfinger.x = static_cast<float>(x / std::max(width, 1));
    event.tfinger.y = static_cast<float>(y / std::max(height, 1));
    event.tfinger.windowID = SDL_GetWindowID(window);
    SDL_PushEvent(&event);
}

void InjectTestTaps() {
    static const std::vector<TestTap> taps = ParseTestTaps(std::getenv("TPW_TOUCH_TEST_TAPS"));
    if (taps.empty()) return;
    static int pass = 0;
    ++pass;
    for (size_t i = 0; i < taps.size(); ++i) {
        if (pass == taps[i].pass) PushFinger(SDL_EVENT_FINGER_DOWN, 100 + static_cast<SDL_FingerID>(i), taps[i].gameX, taps[i].gameY);
        if (pass == taps[i].pass + 3) PushFinger(SDL_EVENT_FINGER_UP, 100 + static_cast<SDL_FingerID>(i), taps[i].gameX, taps[i].gameY);
    }
}

// ---- the 44 point checker (a test run: TPW_TOUCH_TARGET_REPORT=FILE, never set for a player) ----

constexpr float kTargetPoints = 44.0f;

void ReportTargets() {
    static const char* const path = std::getenv("TPW_TOUCH_TARGET_REPORT");
    if (path == nullptr || *path == '\0') return;
    static int pass = 0;
    static uint64_t lastSignature = 0;
    ++pass;
    const char* every = std::getenv("TPW_TOUCH_TARGET_REPORT_EVERY");
    const int interval = every != nullptr && std::atoi(every) > 0 ? std::atoi(every) : 120;
    if (pass % interval != 0 || gUIRootWindow == nullptr) return;
    std::vector<FoundTarget> found;
    std::fill(std::begin(gWindowsSeen), std::end(gWindowsSeen), 0);
    const char* displayHeight = std::getenv("TPW_TOUCH_TARGET_REPORT_DISPLAY_HEIGHT");
    SetReferencePointsPerPixel(displayHeight != nullptr && std::atof(displayHeight) > 0.0 && gScreenHeight > 0
                                   ? std::atof(displayHeight) / static_cast<double>(gScreenHeight) : 0.0);
    Walk(gUIRootWindow, 0, found);
    SetReferencePointsPerPixel(0.0);
    uint64_t signature = 1469598103934665603ull;
    for (int count : gWindowsSeen) {
        signature ^= static_cast<uint64_t>(count + 7);
        signature *= 1099511628211ull;
    }
    for (const FoundTarget& t : found)
        for (int value : {static_cast<int>(t.box.left), static_cast<int>(t.box.top), static_cast<int>(t.box.right), t.kind}) {
            signature ^= static_cast<uint64_t>(value + 1000003);
            signature *= 1099511628211ull;
        }
    if (signature == lastSignature) return;   // the same screen as the last report
    lastSignature = signature;
    FILE* file = std::fopen(path, "a");
    if (file == nullptr) return;
    double pointsPerPixel = 0, ignore = 0, one = 0;
    if (displayHeight != nullptr && gScreenHeight > 0 && std::atof(displayHeight) > 0.0) {
        pointsPerPixel = std::atof(displayHeight) / static_cast<double>(gScreenHeight);
    } else {
        GameToMouse(1, 0, one, ignore);
        GameToMouse(0, 0, pointsPerPixel, ignore);
        pointsPerPixel = one - pointsPerPixel;
    }
    int small = 0;
    for (const FoundTarget& t : found)
        if (std::min(t.box.Width(), t.box.Height()) < kTargetPoints) ++small;
    // The round trip the hit slop relies on: the centre of each control, as a window point, read back through the
    // game's own pointer conversion and PointIn, lands on that control (or one inside it) when nothing covers it.
    int roundTripOk = 0, roundTripCovered = 0;
    {
        std::vector<FoundTarget> real;
        Walk(gUIRootWindow, 0, real);
        for (const FoundTarget& t : real) {
            int16_t unitX = 0, unitY = 0;
            if (!PointsToUnits(t.box.CentreX(), t.box.CentreY(), unitX, unitY)) continue;
            const InterfaceWindow* hit = gUIRootWindow->PointIn(unitX, unitY);
            const InterfaceWindow* up = hit;
            while (up != nullptr && up != t.window) up = up->mParent;
            if (up != nullptr) ++roundTripOk;
            else ++roundTripCovered;
        }
    }
    std::fprintf(file, "pass %d: %zu controls, %d under %.0f points (interface %.0f%%, %.3f points per game pixel)\n", pass,
                 found.size(), small, static_cast<double>(kTargetPoints), static_cast<double>(UI_InterfaceSize()) * 100.0, pointsPerPixel);
    std::fprintf(file, "  round trip: %d control centres land on their control, %d on something else (covered or off-screen)\n",
                 roundTripOk, roundTripCovered);
    std::fprintf(file, "  windows by kind:");
    for (int kind = 0; kind < 16; ++kind)
        if (gWindowsSeen[kind] != 0) std::fprintf(file, " %d:%d", kind, gWindowsSeen[kind]);
    std::fprintf(file, "\n");
    for (const FoundTarget& t : found) {
        const float shortSide = std::min(t.box.Width(), t.box.Height());
        std::fprintf(file, "  kind %d id %d %.0fx%.0f at %.0f,%.0f%s\n", t.kind, t.id, static_cast<double>(t.box.Width()),
                     static_cast<double>(t.box.Height()), static_cast<double>(t.box.left), static_cast<double>(t.box.top),
                     shortSide < kTargetPoints ? " SMALL" : "");
    }
    std::fclose(file);
}

}  // namespace

// ---- the hotkey strip, the hint card and the on-screen keyboard ----

namespace {
bool gHintSeen = true;   // no hint card until the launcher says it has not been dismissed

// The strip's key: a tap, into the same tables the controller's keys reach.
void SendStripKey(const KeyBinding& binding) {
    TPW_TOUCH_LOG("inject key table=%d code=%d", static_cast<int>(binding.table), binding.key);
    SendGameKey(binding, controller::KeyPhase::Tap);
}

// TPW_TOUCH_LOG's picture of the game at a tap: whether its UI takes pointer input, who has the pointer and the keys.
std::string LogGameState() {
    char text[320];
    std::snprintf(text, sizeof text,
                  "ui_active=%d pointer_out=%d park=%d mouse_mode=%d tool_armed=%d pointer_in=%s capture=%s key_window=%s "
                  "tables(game=%d shortcuts=%d system=%d) sdl_key_focus=%d",
                  static_cast<int>(gUIActive), gUIPointerOut ? 1 : 0, InPark() ? 1 : 0, gMouseMode != nullptr ? gMouseMode->GetMode() : -1,
                  ToolArmed() ? 1 : 0, gUIPointerIn == nullptr ? "none" : (gUIPointerIn == gGameWindow ? "park" : "panel"),
                  gUICaptureDevice == nullptr ? "none" : (gUICaptureDevice == gGameWindow ? "park" : "panel"),
                  gUIKeyboardWindow == nullptr ? "none" : (gUIKeyboardWindow == gGameWindow ? "park" : "panel"),
                  gKeyTableGame != nullptr ? gKeyTableGame->mEnabled : -1,
                  gKeyTableShortcuts != nullptr ? gKeyTableShortcuts->mEnabled : -1, gKeyTable != nullptr ? gKeyTable->mEnabled : -1,
                  SDL_GetKeyboardFocus() != nullptr ? 1 : 0);
    return text;
}

}  // namespace

void UseHotkeyStrip(bool hintSeen, std::function<void()> saveHintSeen) {
    gHintSeen = hintSeen;
    gStripShown = &InPark;
    gStripKey = &SendStripKey;
    gHintDismissed = [saveHintSeen = std::move(saveHintSeen)] {
        gHintSeen = true;
        if (saveHintSeen) saveHintSeen();
    };
    gEachPass = [previous = gEachPass] {
        if (previous) previous();
        Overlay().hintVisible = !gHintSeen && InPark();
        UpdateTextInput();
    };
}

void UseGameWindowTargets() {
    gLogState = &LogGameState;
    gTapSnap = &SnapTap;
    gToolArmed = &ToolArmed;
    gPointIsPark = &PointIsPark;
    gEachPass = [] {
        InjectTestTaps();
        ReportTargets();
        LogToolState();
    };
}

}  // namespace tpw::touch
