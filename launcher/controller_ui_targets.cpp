// controller_ui_targets.cpp: what the controller layer reads from the game (see controller_ui_targets.h).
#include "controller_ui_targets.h"

#include <utility>
#include <vector>

#include "Game.h"
#include "InterfaceWindow.h"
#include "UI_Base.h"
#include "game_ui_tree.h"
#include "lobby.h"
#include "ui_controls.h"
#include "ui_main.h"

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

// Whether `window` is `root` or inside it.
bool Within(const void* window, const InterfaceWindow* root) {
    for (const InterfaceWindow* at = static_cast<const InterfaceWindow*>(window); at != nullptr; at = at->mParent)
        if (at == root) return true;
    return false;
}

// The lobby's island screen is on show (the arrows, Return and a click mean islands there).
bool LobbyUp() {
    if (gLobbyScreens == nullptr) return false;
    const auto shown = [](CLBScreenComponent* screen) { return screen != nullptr && screen->IsVisible() != 0; };
    return shown(gLobbyScreens->mThemeIslands) || shown(gLobbyScreens->mOnlineIslands);
}

// The modal dialog that is up, if any: the pause window and the bankrupt window have the whole interface's attention.
InterfaceWindow* ModalDialog() {
    if (gPauseWindow != nullptr) return gPauseWindow;
    if (gBankruptWindow != nullptr) return gBankruptWindow;
    return nullptr;
}

// A panel or a dialog is open over the park and nothing is being placed: the panel the game keeps (gUIPanelWindow), a dialog, or
// any window but the park's own that has the keyboard. Not while a coaster is being built or the view is first person.
bool UiOpen() {
    if (!InPark() || ToolArmed()) return false;
    if (gFirstPersonWindow != nullptr && (gFirstPersonWindow->GetAttr() & 1) != 0) return false;
    if (CoasterEditPanelUp() != 0) return false;
    if (gUIPanelWindow != nullptr || ModalDialog() != nullptr) return true;
    return gUIKeyboardWindow != nullptr && gUIKeyboardWindow != gGameWindow;
}

bool SnapWorldNow(controller::SnapWorld& world) {
    if (gUIRootWindow == nullptr || gUIActive == 0) return false;
    world.block = GameBlock();
    world.lobby = LobbyUp();
    world.uiOpen = UiOpen();
    if (!world.needTargets) return true;
    if (world.block == controller::SnapBlock::ToolArmed || world.block == controller::SnapBlock::Captured) return true;   // nothing to settle on while the pointer is left alone
    const InterfaceWindow* modal = ModalDialog();
    for (const FoundTarget& found : CollectGameTargets()) {
        if (!CentreIsOnIt(found)) continue;
        if (world.uiOpen && modal != nullptr && !Within(found.window, modal)) continue;   // a dialog: its own controls only
        controller::SnapTarget target{found.box, found.owner, found.id, found.kind};
        if (found.kind == kUIKindButton) target.selected = static_cast<InterfaceButton*>(const_cast<void*>(found.window))->GetState() != 0;
        world.targets.push_back(target);
        if (world.uiOpen && gUIPanelWindow != nullptr && modal == nullptr && Within(found.window, gUIPanelWindow)) world.panel.push_back(target);
    }
    return true;
}

// A key into the game's own interface, as the keyboard's would reach it (TPMain's HandleTyping): the extended arrows are the virtual
// key in the high byte, and the key goes down and then up.
void SendUiKey(controller::UiKey key) {
    int16_t code = 0;
    switch (key) {
    case controller::UiKey::Escape: code = 0x1b; break;
    case controller::UiKey::Left: code = 0x2500; break;
    case controller::UiKey::Right: code = 0x2700; break;
    case controller::UiKey::Return: code = 0x0d; break;
    }
    UI_Keydown(code, 0);
    UI_Keyup(code, 0x1000000);
}

}  // namespace

void UseControllerHooks(bool guideSeen, std::function<void()> saveGuideSeen) {
    controller::gKey = &SendGameKey;
    controller::gInPark = &InPark;
    controller::gUpdateKeyboard = &UpdateTextInput;
    controller::gSnapWorld = &SnapWorldNow;
    controller::gUiKey = &SendUiKey;
    controller::gGuideAlreadySeen = guideSeen;
    controller::gGuideSeen = std::move(saveGuideSeen);
}

}  // namespace tpw::touch
