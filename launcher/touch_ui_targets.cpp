// touch_ui_targets.cpp: hit slop and the 44 point target checker, over the game's window tree.
#include "touch_ui_targets.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "InterfaceWindow.h"
#include "UI_Base.h"
#include "platform.h"
#include "touch/touch_input.h"
#include "ui_controls.h"
#include "ui_main.h"

namespace tpw {
void GameToMouse(double gameX, double gameY, double& x, double& y);   // platform/window.cpp
}

namespace tpw::touch {

namespace {

bool Pressable(int kind) {
    switch (kind) {
    case kUIKindButton: case kUIKindScrollBar: case kUIKindListBox: case kUIKindEditBox:
    case kUIKindListControl: case kUIKindCheckButtons: case kUIKindKnob: case kUIKindVaryBox:
        return true;
    default:
        return false;
    }
}

// InterfaceWindow::PointIn's own test for a window that takes part at all.
bool Takes(InterfaceWindow* window) {
    const uint32_t attributes = window->mAttributes;
    return (attributes & 2) == 0 && window->mDestroying == 0 && ((attributes & 1) != 0 || (attributes & 0xf0000000) != 0);
}

bool UnitsToPoints(double unitX, double unitY, double& x, double& y) {
    if (gUIRealScreenWidth <= 0 || gUIRealScreenHeight <= 0) return false;
    GameToMouse(unitX * gUIRealScreenWidth / 2048.0, unitY * gUIRealScreenHeight / 1536.0, x, y);
    return true;
}

bool PointsToUnits(float x, float y, int16_t& unitX, int16_t& unitY) {
    if (gUIRealScreenWidth <= 0 || gUIRealScreenHeight <= 0) return false;
    double gameX = 0, gameY = 0;
    MouseToGame(x, y, gameX, gameY);
    // ThemeParkWorld::GetUIMousePos: the game's pixel scaled to 2048 x 1536 units.
    unitX = static_cast<int16_t>(static_cast<int32_t>(static_cast<uint32_t>(gameX) << 11) / gUIRealScreenWidth);
    unitY = static_cast<int16_t>(static_cast<int32_t>(static_cast<uint32_t>(gameY) * 0x600u) / gUIRealScreenHeight);
    return true;
}

void Walk(InterfaceWindow* window, int owner, std::vector<FoundTarget>& out) {
    if (window == nullptr || !Takes(window)) return;
    const int kind = window->WhatAmI();
    if (Pressable(kind)) {
        double left, top, right, bottom;
        if (UnitsToPoints(window->mRect.mLeft, window->mRect.mTop, left, top) &&
            UnitsToPoints(window->mRect.mRight + 1, window->mRect.mBottom + 1, right, bottom) && right > left && bottom > top) {
            FoundTarget found;
            found.box = {static_cast<float>(left), static_cast<float>(top), static_cast<float>(right), static_cast<float>(bottom)};
            found.owner = owner;
            found.id = window->mId;
            found.kind = kind;
            out.push_back(found);
        }
    }
    for (InterfaceWindow* child = window->mChild; child != nullptr; child = child->mNext) Walk(child, owner, out);
}

// The window that owns what is under the point: the child of the park view (or of the root) it is in. kNoOwner for the
// bare park view, where a tap is a click on the world.
InterfaceWindow* OwnerOf(InterfaceWindow* under) {
    if (under == nullptr || under == gUIRootWindow || under == gGameWindow) return nullptr;
    InterfaceWindow* owner = under;
    while (owner->mParent != nullptr && owner->mParent != gGameWindow && owner->mParent != gUIRootWindow) owner = owner->mParent;
    return owner;
}

int OwnerNumber(const InterfaceWindow* owner) {
    return owner == nullptr ? kNoOwner : static_cast<int>(reinterpret_cast<uintptr_t>(owner) >> 4 & 0x3fffffff);
}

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
    Walk(gUIRootWindow, 0, found);
    uint64_t signature = 1469598103934665603ull;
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
    GameToMouse(0, 0, ignore, ignore);
    GameToMouse(1, 0, one, ignore);
    GameToMouse(0, 0, pointsPerPixel, ignore);
    pointsPerPixel = one - pointsPerPixel;
    int small = 0;
    for (const FoundTarget& t : found)
        if (std::min(t.box.Width(), t.box.Height()) < kTargetPoints) ++small;
    std::fprintf(file, "pass %d: %zu controls, %d under %.0f points (interface %.0f%%, %.3f points per game pixel)\n", pass,
                 found.size(), small, static_cast<double>(kTargetPoints), static_cast<double>(UI_InterfaceSize()) * 100.0, pointsPerPixel);
    for (const FoundTarget& t : found) {
        const float shortSide = std::min(t.box.Width(), t.box.Height());
        std::fprintf(file, "  kind %d id %d %.0fx%.0f at %.0f,%.0f%s\n", t.kind, t.id, static_cast<double>(t.box.Width()),
                     static_cast<double>(t.box.Height()), static_cast<double>(t.box.left), static_cast<double>(t.box.top),
                     shortSide < kTargetPoints ? " SMALL" : "");
    }
    std::fclose(file);
}

}  // namespace

std::vector<FoundTarget> CollectGameTargets() {
    std::vector<FoundTarget> found;
    if (gUIRootWindow != nullptr) Walk(gUIRootWindow, 0, found);
    return found;
}

void UseGameWindowTargets() {
    gTapSnap = &SnapTap;
    gEachPass = &ReportTargets;
}

}  // namespace tpw::touch
