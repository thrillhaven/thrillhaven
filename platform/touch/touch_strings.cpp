#include "touch_strings.h"

#include <map>

namespace tpw::touch {

namespace {
const std::map<std::string, std::string, std::less<>>& Defaults() {
    static const std::map<std::string, std::string, std::less<>> table = {
        {"ct.chip.place", "Place"},
        {"ct.chip.cancel", "Cancel"},
        {"ct.hot.map", "Map"},
        {"ct.hot.rotateLeft", "Rotate left"},
        {"ct.hot.rotateRight", "Rotate right"},
        {"ct.hot.pause", "Pause"},
        {"ct.hot.keyboard", "Keyboard"},
        {"ct.hot.cancel", "Cancel"},
        {"ct.hint.title", "Touch controls"},
        {"ct.hint.tap", "Tap to choose or place"},
        {"ct.hint.hold", "Touch and hold for more"},
        {"ct.hint.pan", "Drag with two fingers to move"},
        {"ct.hint.pinch", "Pinch to zoom"},
        {"ct.hint.ok", "Got it"},
        // The controller's button guide (platform/controller/controller_map.cpp GuideLines) and its action names.
        {"cp.title", "Controller"},
        {"cp.ok", "Press any button"},
        {"cp.stick.left", "Left stick"},
        {"cp.stick.right", "Right stick"},
        {"cp.stick.pointer", "pointer"},
        {"cp.stick.camera", "camera"},
        {"cp.shoulders", "LB / RB"},
        {"cp.dpad", "D-pad"},
        {"cp.start", "Start"},
        {"cp.back", "Back"},
        {"cp.hold", "Hold Back to see this again"},
        {"cp.act.click", "Click"},
        {"cp.act.rightClick", "Right click"},
        {"cp.act.cancel", "Cancel"},
        {"cp.act.map", "Map"},
        {"cp.act.menu", "Menu"},
        {"cp.act.pause", "Pause"},
        {"cp.act.keyboard", "Keyboard"},
        {"cp.act.rotate", "Rotate"},
        {"cp.act.zoomIn", "Zoom in"},
        {"cp.act.zoomOut", "Zoom out"},
        {"cp.act.turn", "Turn the view"},
        {"cp.act.slower", "Slower"},
        {"cp.act.faster", "Faster"},
        {"cp.act.guide", "Button guide"},
    };
    return table;
}
std::map<std::string, std::string, std::less<>>& Overrides() {
    static std::map<std::string, std::string, std::less<>> table;
    return table;
}
}  // namespace

std::string Text(std::string_view id) {
    const auto over = Overrides().find(id);
    if (over != Overrides().end()) return over->second;
    const auto found = Defaults().find(id);
    return found != Defaults().end() ? found->second : std::string();
}

void SetText(std::string_view id, std::string_view text) {
    if (text.empty()) Overrides().erase(std::string(id));
    else Overrides()[std::string(id)] = std::string(text);
}

}  // namespace tpw::touch
