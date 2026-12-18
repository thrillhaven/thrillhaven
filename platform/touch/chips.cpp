#include "chips.h"

#include <algorithm>

namespace tpw::touch {

ConfirmStyle ConfirmStyleFromSetting(std::string_view value) {
    if (value == "gestures") return ConfirmStyle::Gestures;
    if (value == "chips") return ConfirmStyle::Chips;
    return ConfirmStyle::Both;
}

ChipRects PlaceChips(float anchorX, float anchorY, float windowWidth, float windowHeight, const Insets& safe, bool rtl) {
    const float left = safe.left, top = safe.top;
    const float right = std::max(windowWidth - safe.right, left + 1.0f);
    const float bottom = std::max(windowHeight - safe.bottom, top + 1.0f);
    const float available = right - left;
    float width = kChipWidth;
    if (2 * width + kChipGap > available) width = std::max(kMinTouchTarget, (available - kChipGap) * 0.5f);
    const float total = 2 * width + kChipGap;
    float x = std::clamp(anchorX - total * 0.5f, left, std::max(left, right - total));
    float y = anchorY - kChipLift - kChipHeight;
    if (y < top) y = anchorY + kChipLift;
    y = std::clamp(y, top, std::max(top, bottom - kChipHeight));
    ChipRects rects;
    const Box first{x, y, x + width, y + kChipHeight};
    const Box second{x + width + kChipGap, y, x + total, y + kChipHeight};
    // Cancel first in the reading direction, Confirm last.
    rects.cancel = rtl ? second : first;
    rects.confirm = rtl ? first : second;
    return rects;
}

}  // namespace tpw::touch
