// What the log says about a connected pad, so a Steam Deck run can be read remotely. The raw Deck (28de:1205) and Steam's virtual
// pad (28de:11ff) both carry "Steam" in their names, so the name alone cannot tell Desktop Mode (Steam's desktop layout runs next to
// our layer) from Game Mode (Steam Input hides the raw device): the ids, the Steam handle and Steam's environment can. No SDL
// here: the caller reads the values, a host test feeds them in.
#pragma once

#include <cstdint>
#include <string>

namespace tpw::controller {

struct PadIdentity {
    std::string name;
    std::uint16_t vendor = 0, product = 0;
    int type = 0;                        // SDL_GamepadType, by number
    bool steamHandle = false;            // SDL_GetGamepadSteamHandle is not 0: Steam Input owns this pad
    // The environment, "unset" where it is not set: SteamDeck, SteamGamepadUI, XDG_CURRENT_DESKTOP, and whether
    // SDL_GAMECONTROLLER_IGNORE_DEVICES holds anything.
    std::string steamDeck, steamGamepadUi, desktop;
    bool ignoreDevicesSet = false;
};

// "pad: NAME vid:pid=28de:1205 type=0 steam_handle=0 env SteamDeck=1 SteamGamepadUI=unset desktop=KDE ignore_devices=unset"
std::string DescribePad(const PadIdentity& pad);

}  // namespace tpw::controller
