// controller_ui_targets.cpp: what the controller layer reads from the game (see controller_ui_targets.h).
#include "controller_ui_targets.h"

#include <utility>
#include <vector>

#include "Game.h"
#include "InterfaceWindow.h"
#include "UI_Base.h"
#include "game_ui_tree.h"

namespace tpw::touch {

namespace {

// Whether the pointer should be left alone: a tool is armed (placing), something has captured the pointer (a drag, a slider) or an
// edit box has the keys.
controller::SnapBlock GameBlock() {
    if (ToolArmed()) return controller::SnapBlock::ToolArmed;
    if (gUICaptureDevice != nullptr) return controller::SnapBlock::Captured;
    if (gUIKeyboardWindow != nullptr && gUIKeyboardWindow->WhatAmI() == 5) return controller::SnapBlock::Typing;
    return controller::SnapBlock::None;
}

// A control the pointer can really settle on: its centre, read back through the game's own pointer conversion and hit test, lands
// on it or on something inside it. A control under another window, or with a shape its box does not give, is left out.
bool CentreIsOnIt(const FoundTarget& found) {
    short unitX = 0, unitY = 0;
    if (!PointsToUnits(found.box.CentreX(), found.box.CentreY(), unitX, unitY)) return false;
    const InterfaceWindow* hit = gUIRootWindow->PointIn(unitX, unitY);
    while (hit != nullptr && hit != found.window) hit = hit->mParent;
    return hit != nullptr;
}

bool SnapWorldNow(controller::SnapWorld& world) {
    if (gUIRootWindow == nullptr || gUIActive == 0) return false;
    world.block = GameBlock();
    if (world.block != controller::SnapBlock::None) return true;   // nothing to settle on while the pointer is left alone
    for (const FoundTarget& found : CollectGameTargets()) {
        if (!CentreIsOnIt(found)) continue;
        world.targets.push_back({found.box, found.owner, found.id, found.kind});
    }
    return true;
}

}  // namespace

void UseControllerHooks(bool guideSeen, std::function<void()> saveGuideSeen) {
    controller::gKey = &SendGameKey;
    controller::gInPark = &InPark;
    controller::gUpdateKeyboard = &UpdateTextInput;
    controller::gSnapWorld = &SnapWorldNow;
    controller::gGuideAlreadySeen = guideSeen;
    controller::gGuideSeen = std::move(saveGuideSeen);
}

}  // namespace tpw::touch
