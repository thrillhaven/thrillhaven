// PortNotificationText.h: the Settings box's "Message text size" (launcher.ini notification_text_scale). A display setting
// only: it changes how large the text of two windows is drawn, and nothing the park, its people or a save knows about.
//
// TPW_PORT_FIX notiftext gPortNotificationTextScale | Mac: the fonts are drawn at the size of the largest set, made for a monitor | Port: the message panel's text (the advisor's and the park's messages, window 0x10d32 of the tag panel) and the tooltip line are drawn gPortNotificationTextScale times larger, the font's advances and line height with it, so the lines wrap again inside the window | Why: on a 1280 x 800 handheld screen that text was too small to read; every other panel keeps its size
#pragma once
#include <cstdint>

#include "TbIRLE4bitFont.h"

// 1 draws the text as the original does (the default, and the Settings box's Normal). Set once by the launcher, before the
// interface is made.
inline float gPortNotificationTextScale = 1.0f;

namespace tpw::notif {

// The two windows the scale applies to, told apart by the text draw object each holds.
enum class Slot { kMessagePanel = 0, kTooltip = 1 };

inline const void* gSprites[2] = {nullptr, nullptr};

inline void Mark(Slot slot, const void* sprite) { gSprites[static_cast<int>(slot)] = sprite; }
inline void Forget(Slot slot) { gSprites[static_cast<int>(slot)] = nullptr; }

// The scale `sprite` is to be drawn at: the setting's for a marked sprite, else 1.
inline float ScaleFor(const void* sprite) {
    if (gPortNotificationTextScale == 1.0f || sprite == nullptr) return 1.0f;
    return (sprite == gSprites[0] || sprite == gSprites[1]) ? gPortNotificationTextScale : 1.0f;
}

// Whether text laid out at the larger size, measured as `usedWidth` x `usedHeight` pixels, fits the window's `boxWidth` x
// `boxHeight`. A text that does not is drawn at the original size instead, so nothing is ever cut off.
inline bool Fits(int32_t usedWidth, int32_t usedHeight, int32_t boxWidth, int32_t boxHeight) {
    return usedWidth <= boxWidth && usedHeight <= boxHeight;
}

// The UI's font scale (gTbFontScale) times `scale` while it lives. A scale of 1 touches nothing.
class FontScaleScope {
public:
    explicit FontScaleScope(float scale) : saved_(gTbFontScale), active_(scale != 1.0f) {
        if (active_) gTbFontScale = saved_ * scale;
    }
    ~FontScaleScope() {
        if (active_) gTbFontScale = saved_;
    }
    FontScaleScope(const FontScaleScope&) = delete;
    FontScaleScope& operator=(const FontScaleScope&) = delete;

private:
    float saved_;
    bool active_;
};

}  // namespace tpw::notif
