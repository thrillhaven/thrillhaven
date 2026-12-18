#include "pad_identity.h"

#include <cstdio>

namespace tpw::controller {

std::string DescribePad(const PadIdentity& pad) {
    char ids[32];
    std::snprintf(ids, sizeof ids, "%04x:%04x", static_cast<unsigned>(pad.vendor), static_cast<unsigned>(pad.product));
    const auto shown = [](const std::string& value) { return value.empty() ? std::string("unset") : value; };
    return "pad: " + (pad.name.empty() ? std::string("a gamepad") : pad.name) + " vid:pid=" + ids + " type=" + std::to_string(pad.type) +
           " steam_handle=" + (pad.steamHandle ? "1" : "0") + " env SteamDeck=" + shown(pad.steamDeck) +
           " SteamGamepadUI=" + shown(pad.steamGamepadUi) + " desktop=" + shown(pad.desktop) +
           " ignore_devices=" + (pad.ignoreDevicesSet ? "set" : "unset");
}

}  // namespace tpw::controller
