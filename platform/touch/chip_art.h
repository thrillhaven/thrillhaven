// The Confirm and Cancel chips drawn in software, in the native UI kit's look (tokens.json, screens/controller-touch/
// chips-rtl-3x.png): a deep blue pill with a rim, a round face at the start with a check (gold) or a cross (pale blue), the
// label in cream. Pure pixels, so a host test can check them; platform/touch/overlay.cpp uploads one as a texture.
#pragma once

#include <cstdint>
#include <vector>

namespace tpw::touch {

struct Bitmap {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;   // straight alpha, top row first
    std::uint8_t* Pixel(int x, int y) { return &rgba[(static_cast<size_t>(y) * width + x) * 4]; }
    const std::uint8_t* Pixel(int x, int y) const { return &rgba[(static_cast<size_t>(y) * width + x) * 4]; }
};

// Coverage of a label's letters, 0 to 255 a pixel, top row first.
struct Mask {
    int width = 0, height = 0;
    std::vector<std::uint8_t> alpha;
};

enum class ChipKind { Confirm, Cancel };

// A chip of width x height pixels (the height sets the scale: the kit's chip is 56 high). `label` may be empty. rtl puts the
// face at the right and the label beside it. pressed: no lip, the face sunk and darker (the kit's held state).
Bitmap RenderChip(ChipKind kind, int width, int height, const Mask* label, bool rtl, bool pressed);

}  // namespace tpw::touch
