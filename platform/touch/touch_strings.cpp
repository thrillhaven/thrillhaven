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
