// Interface scale for desktop touch: the Android port's panel-fitting scale (platform/android/interface_scale.cpp) on a
// desktop or Steam Deck, when Touch controls is on and the Settings box's Interface size is 115 or 125 percent.
#pragma once

namespace tpw::touch {

// The interface size launcher.ini keeps ("115" or "125" turn the enlarged interface on with touch on; anything else, and
// always with touch off, leaves the original's interface). Returns the percent now in use: 115, 125 or 100.
int EnableDesktopInterfaceScale(bool touchOn, const char* setting);

}  // namespace tpw::touch
