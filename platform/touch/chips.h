// Touch confirm chips: the style setting and where the Confirm and Cancel chips sit. Pure geometry in window points.
#pragma once

#include <string_view>

#include "slop.h"

namespace tpw::touch {

// launcher.ini's touch_confirm: how a placement is confirmed.
//   Gestures: no chips; a tap previews and a double tap places.
//   Both (default): chips, and a double tap still places.
//   Chips: the chips only; a double tap never places.
enum class ConfirmStyle { Gestures, Both, Chips };
ConfirmStyle ConfirmStyleFromSetting(std::string_view value);

struct Insets {
    float left = 0, top = 0, right = 0, bottom = 0;
};

struct ChipRects {
    Box confirm, cancel;
};

inline constexpr float kChipHeight = 56.0f;   // the kit's button size
inline constexpr float kChipWidth = 168.0f;
inline constexpr float kChipGap = 12.0f;
inline constexpr float kChipLift = 84.0f;     // from the preview point to the chips' near edge: clear of the finger
inline constexpr float kMinTouchTarget = 44.0f;

// Both chips side by side above the preview point (below it when there is no room above), kept inside the safe area. Confirm
// is at the end of the reading direction (right, or left when rtl). In a window too narrow for two full chips they narrow,
// never below the touch minimum.
ChipRects PlaceChips(float anchorX, float anchorY, float windowWidth, float windowHeight, const Insets& safe, bool rtl = false);

}  // namespace tpw::touch
