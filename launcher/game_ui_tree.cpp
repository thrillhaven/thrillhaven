// game_ui_tree.cpp: the game's window tree for the input layers (see game_ui_tree.h).
#include "game_ui_tree.h"

#include <SDL3/SDL.h>

#include <algorithm>

#include "Game.h"
#include "InterfaceWindow.h"
#include "Mouse.h"
#include "keyboard.h"
#include "UI_Base.h"
#include "platform.h"
#include "touch/overlay.h"
#include "ui_controls.h"
#include "TPMain.h"
#include "ui_main.h"

namespace tpw {
void GameToMouse(double gameX, double gameY, double& x, double& y);   // platform/window.cpp
}

namespace tpw::touch {

namespace {

// InterfaceWindow::PointIn's own test for a window that takes part at all.
bool Takes(InterfaceWindow* window) {
    const uint32_t attributes = window->mAttributes;
    return (attributes & 2) == 0 && window->mDestroying == 0 && ((attributes & 1) != 0 || (attributes & 0xf0000000) != 0);
}

double gReferencePointsPerPixel = 0.0;

bool UnitsToPoints(double unitX, double unitY, double& x, double& y) {
    if (gUIRealScreenWidth <= 0 || gUIRealScreenHeight <= 0) return false;
    const double gameX = unitX * gUIRealScreenWidth / 2048.0, gameY = unitY * gUIRealScreenHeight / 1536.0;
    if (gReferencePointsPerPixel > 0.0) {
        x = gameX * gReferencePointsPerPixel;
        y = gameY * gReferencePointsPerPixel;
        return true;
    }
    GameToMouse(gameX, gameY, x, y);
    return true;
}

}  // namespace

bool IsPressableKind(int kind) {
    switch (kind) {
    case kUIKindButton: case kUIKindScrollBar: case kUIKindListBox: case kUIKindEditBox:
    case kUIKindListControl: case kUIKindCheckButtons: case kUIKindKnob: case kUIKindVaryBox:
        return true;
    default:
        return false;
    }
}

void SetReferencePointsPerPixel(double pointsPerPixel) { gReferencePointsPerPixel = pointsPerPixel; }

bool PointsToUnits(float x, float y, short& unitX, short& unitY) {
    if (gUIRealScreenWidth <= 0 || gUIRealScreenHeight <= 0) return false;
    double gameX = 0, gameY = 0;
    MouseToGame(x, y, gameX, gameY);
    // ThemeParkWorld::GetUIMousePos: the game's pixel scaled to 2048 x 1536 units.
    unitX = static_cast<int16_t>(static_cast<int32_t>(static_cast<uint32_t>(gameX) << 11) / gUIRealScreenWidth);
    unitY = static_cast<int16_t>(static_cast<int32_t>(static_cast<uint32_t>(gameY) * 0x600u) / gUIRealScreenHeight);
    return true;
}

void WalkGameWindows(InterfaceWindow* window, int owner, std::vector<FoundTarget>& out, int* seenByKind) {
    if (window == nullptr || !Takes(window)) return;
    const int kind = window->WhatAmI();
    if (seenByKind != nullptr && kind >= 0 && kind < 16) ++seenByKind[kind];
    if (IsPressableKind(kind)) {
        double left, top, right, bottom;
        if (UnitsToPoints(window->mRect.mLeft, window->mRect.mTop, left, top) &&
            UnitsToPoints(window->mRect.mRight + 1, window->mRect.mBottom + 1, right, bottom) && right > left && bottom > top) {
            FoundTarget found;
            found.box = {static_cast<float>(left), static_cast<float>(top), static_cast<float>(right), static_cast<float>(bottom)};
            found.owner = owner;
            found.id = window->mId;
            found.kind = kind;
            found.window = window;
            out.push_back(found);
        }
    }
    for (InterfaceWindow* child = window->mChild; child != nullptr; child = child->mNext) WalkGameWindows(child, owner, out, seenByKind);
}

std::vector<FoundTarget> CollectGameTargets() {
    std::vector<FoundTarget> found;
    if (gUIRootWindow != nullptr) WalkGameWindows(gUIRootWindow, 0, found);
    return found;
}

InterfaceWindow* OwnerOf(InterfaceWindow* under) {
    if (under == nullptr || under == gUIRootWindow || under == gGameWindow) return nullptr;
    InterfaceWindow* owner = under;
    while (owner->mParent != nullptr && owner->mParent != gGameWindow && owner->mParent != gUIRootWindow) owner = owner->mParent;
    return owner;
}

int OwnerNumber(const InterfaceWindow* owner) {
    return owner == nullptr ? kNoOwner : static_cast<int>(reinterpret_cast<uintptr_t>(owner) >> 4 & 0x3fffffff);
}

bool InPark() { return gGameWindow != nullptr && gUIRootWindow != nullptr && gGame.mF3C == 1; }

// A tool is armed when the mouse is in a mode that places or paints: mode 3 (CMMPathDraw: paths, fences, and the ride, shop and
// scenery placements, which are path draw modes with their own cell mode), 5 (a hired staff member being placed), 6 (one
// carried) or 8 (a coaster being built). The default mode (1), the online mode (7) and the first person pick (9) are not
// tools. The cell system's own mode is not used: it keeps transient values (0x33 after a ride is deleted) that are no tool.
bool ToolArmed() {
    if (!InPark()) return false;
    const int mouse = gMouseMode != nullptr ? gMouseMode->GetMode() : 0;
    return mouse == 3 || mouse == 5 || mouse == 6 || mouse == 8;
}

bool PointIsPark(float x, float y) {
    if (gUIRootWindow == nullptr) return true;
    int16_t unitX = 0, unitY = 0;
    if (!PointsToUnits(x, y, unitX, unitY)) return true;
    InterfaceWindow* under = gUIRootWindow->PointIn(unitX, unitY);
    return under == nullptr || under == gGameWindow || under == gUIRootWindow;
}

void SendGameKey(const KeyBinding& binding, controller::KeyPhase phase) {
    CKeyTable* table = binding.table == KeyTable::System ? gKeyTable : binding.table == KeyTable::Game ? gKeyTableGame
                       : binding.table == KeyTable::Shortcuts ? gKeyTableShortcuts
                       : binding.table == KeyTable::Camera ? gKeyTableCamera : nullptr;
    if (table == nullptr) return;
    if (phase != controller::KeyPhase::Up) table->KeyDown(binding.key, binding.modifiers);
    if (phase != controller::KeyPhase::Down) table->KeyUp(binding.key, binding.modifiers);
}

void UpdateTextInput() {
    SDL_Window* window = SDL_GetKeyboardFocus();
    if (window == nullptr) return;
    const bool editing = gUIKeyboardWindow != nullptr && gUIKeyboardWindow->WhatAmI() == 5;   // an edit box
    switch (NextTextInputStep(editing, Overlay().keyboardAsked, SDL_TextInputActive(window))) {
    case TextInputStep::Start: SDL_StartTextInput(window); break;
    case TextInputStep::Stop: SDL_StopTextInput(window); break;
    case TextInputStep::Keep: break;
    }
}

}  // namespace tpw::touch
