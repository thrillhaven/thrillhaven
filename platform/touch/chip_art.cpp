#include "chip_art.h"

#include <algorithm>
#include <cmath>

namespace tpw::touch {

namespace {

struct Colour {
    float r, g, b;
};
constexpr Colour Hex(unsigned v) { return {static_cast<float>((v >> 16) & 255), static_cast<float>((v >> 8) & 255), static_cast<float>(v & 255)}; }
Colour Mix(Colour a, Colour b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }

// Source-over of `colour` at `coverage` (0 to 1) on a straight-alpha pixel.
void Over(std::uint8_t* px, Colour colour, float coverage) {
    coverage = std::clamp(coverage, 0.0f, 1.0f);
    if (coverage <= 0.0f) return;
    const float back = px[3] / 255.0f;
    const float out = coverage + back * (1.0f - coverage);
    for (int i = 0; i < 3; ++i) {
        const float c = i == 0 ? colour.r : i == 1 ? colour.g : colour.b;
        const float existing = static_cast<float>(px[i]);
        px[i] = static_cast<std::uint8_t>(std::clamp((c * coverage + existing * back * (1.0f - coverage)) / out + 0.5f, 0.0f, 255.0f));
    }
    px[3] = static_cast<std::uint8_t>(std::clamp(out * 255.0f + 0.5f, 0.0f, 255.0f));
}

// Signed distances in pixels (negative inside).
float RoundRect(float x, float y, float left, float top, float right, float bottom, float radius) {
    const float cx = (left + right) * 0.5f, cy = (top + bottom) * 0.5f;
    const float hx = (right - left) * 0.5f - radius, hy = (bottom - top) * 0.5f - radius;
    const float dx = std::fabs(x - cx) - hx, dy = std::fabs(y - cy) - hy;
    return std::hypot(std::max(dx, 0.0f), std::max(dy, 0.0f)) + std::min(std::max(dx, dy), 0.0f) - radius;
}
float Circle(float x, float y, float cx, float cy, float radius) { return std::hypot(x - cx, y - cy) - radius; }
float Segment(float x, float y, float ax, float ay, float bx, float by, float halfWidth) {
    const float px = x - ax, py = y - ay, dx = bx - ax, dy = by - ay;
    const float t = std::clamp((px * dx + py * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
    return std::hypot(px - dx * t, py - dy * t) - halfWidth;
}
float Coverage(float distance) { return std::clamp(0.5f - distance, 0.0f, 1.0f); }

// Four samples across the pixel, so edges are smooth without a separate supersampled image.
template <class Shape>
void Paint(Bitmap& bitmap, Colour top, Colour bottom, float y0, float y1, Shape shape) {
    for (int y = 0; y < bitmap.height; ++y)
        for (int x = 0; x < bitmap.width; ++x) {
            const float c = Coverage(shape(x + 0.5f, y + 0.5f));
            if (c <= 0.0f) continue;
            const float t = y1 > y0 ? std::clamp((y + 0.5f - y0) / (y1 - y0), 0.0f, 1.0f) : 0.0f;
            Over(bitmap.Pixel(x, y), Mix(top, bottom, t), c);
        }
}

// A mask's letters in a colour with its dark shadow, its top left at (ox, oy).
void BlitMask(Bitmap& bitmap, const Mask& mask, int ox, int oy, Colour colour, Colour shadow, int shadowDrop) {
    if (mask.width <= 0 || mask.height <= 0 || mask.alpha.empty()) return;
    for (int pass = 0; pass < 2; ++pass) {
        if (pass == 0 && shadowDrop <= 0) continue;
        const Colour c = pass == 0 ? shadow : colour;
        const int dy = pass == 0 ? shadowDrop : 0;
        for (int y = 0; y < mask.height; ++y)
            for (int x = 0; x < mask.width; ++x) {
                const int px = ox + x, py = oy + y + dy;
                if (px < 0 || py < 0 || px >= bitmap.width || py >= bitmap.height) continue;
                Over(bitmap.Pixel(px, py), c, mask.alpha[static_cast<size_t>(y) * mask.width + x] / 255.0f * (pass == 0 ? 0.6f : 1.0f));
            }
    }
}

Bitmap Blank(int width, int height) {
    Bitmap bitmap;
    bitmap.width = std::max(width, 1);
    bitmap.height = std::max(height, 1);
    bitmap.rgba.assign(static_cast<size_t>(bitmap.width) * bitmap.height * 4, 0);
    return bitmap;
}

}  // namespace

Bitmap RenderStripButton(int width, int height, const Mask* glyph, const Mask* label, bool pressed) {
    Bitmap bitmap = Blank(width, height);
    const float w = static_cast<float>(bitmap.width), h = static_cast<float>(bitmap.height);
    const float s = h / 72.0f;
    const bool hasLabel = label != nullptr && label->width > 0;
    const float diameter = h * (hasLabel ? 0.58f : 0.7f);
    const float cx = w * 0.5f, cy = hasLabel ? h * 0.1f + diameter * 0.5f + 2.0f * s : h * 0.5f;
    float radius = diameter * 0.5f, faceY = cy;
    // The housing ring, then the lip the face stands on (gone while pressed), then the face.
    Paint(bitmap, Hex(0x071a30), Hex(0x071a30), 0, h, [&](float x, float y) { return Circle(x, y, cx, cy + 1.0f * s, radius + 3.5f * s); });
    Paint(bitmap, Hex(0x7cc4ec), Hex(0x2b7fb2), cy - radius, cy + radius, [&](float x, float y) { return Circle(x, y, cx, cy + 1.0f * s, radius + 2.0f * s); });
    if (pressed) {
        radius *= 0.93f;
        faceY += 2.0f * s;
    } else {
        const Colour lip = Hex(0x6b3e10);
        Paint(bitmap, lip, lip, 0, h, [&](float x, float y) { return Circle(x, y, cx, cy + 3.0f * s, radius); });
    }
    const float shade = pressed ? 0.78f : 1.0f;
    const Colour top = Hex(0xffe489), bottom = Hex(0xe7a733);
    Paint(bitmap, {top.r * shade, top.g * shade, top.b * shade}, {bottom.r * shade, bottom.g * shade, bottom.b * shade}, faceY - radius, faceY + radius,
          [&](float x, float y) { return Circle(x, y, cx, faceY, radius); });
    if (glyph != nullptr && glyph->width > 0) {
        BlitMask(bitmap, *glyph, static_cast<int>(std::lround(cx - glyph->width * 0.5f)), static_cast<int>(std::lround(faceY - glyph->height * 0.5f)),
                 Hex(0x33230f), Hex(0x33230f), 0);
    }
    if (hasLabel) {
        const int ox = static_cast<int>(std::lround((w - label->width) * 0.5f));
        const int oy = std::min(bitmap.height - label->height, static_cast<int>(std::lround(cy + diameter * 0.5f + 5.0f * s)));
        BlitMask(bitmap, *label, std::max(0, ox), std::max(0, oy), Hex(0xfff3d0), Hex(0x071a30), std::max(1, static_cast<int>(std::lround(1.5f * s))));
    }
    return bitmap;
}

Bitmap RenderHintCard(int width, int height, const Mask* lines, int lineCount, const Mask* ok, bool okPressed) {
    Bitmap bitmap = Blank(width, height);
    const float w = static_cast<float>(bitmap.width), h = static_cast<float>(bitmap.height);
    const float radius = std::min(24.0f, h * 0.2f);
    Paint(bitmap, Hex(0x071a30), Hex(0x071a30), 0, h, [&](float x, float y) { return RoundRect(x, y, 0, 0, w, h, radius); });
    Paint(bitmap, Hex(0x7cc4ec), Hex(0x2b7fb2), 0, h, [&](float x, float y) { return RoundRect(x, y, 2, 2, w - 2, h - 2, radius - 2); });
    Paint(bitmap, Hex(0x1f6199), Hex(0x0b2a4a), 0, h, [&](float x, float y) { return RoundRect(x, y, 5, 5, w - 5, h - 5, radius - 5); });
    // Lines from the top, centred; the title first.
    int y = 22;
    for (int i = 0; i < lineCount && lines != nullptr; ++i) {
        const Mask& line = lines[i];
        if (line.width <= 0) continue;
        BlitMask(bitmap, line, (bitmap.width - line.width) / 2, y, Hex(0xfff3d0), Hex(0x071a30), 1);
        y += line.height + (i == 0 ? 14 : 6);
    }
    // Got it, where PlaceHint puts it: 16 above the foot, 56 high, at most 200 wide, centred.
    const float okHeight = 56.0f, okWidth = std::min(w - 32.0f, 200.0f);
    const float okLeft = (w - okWidth) * 0.5f, okTop = h - 16.0f - okHeight;
    const float shade = okPressed ? 0.78f : 1.0f;
    const Colour top = Hex(0xffe489), bottom = Hex(0xe7a733);
    if (!okPressed) Paint(bitmap, Hex(0x6b3e10), Hex(0x6b3e10), 0, h, [&](float x, float y) { return RoundRect(x, y, okLeft, okTop + 3, okLeft + okWidth, okTop + okHeight + 3, okHeight * 0.5f); });
    Paint(bitmap, {top.r * shade, top.g * shade, top.b * shade}, {bottom.r * shade, bottom.g * shade, bottom.b * shade}, okTop, okTop + okHeight,
          [&](float x, float y) { return RoundRect(x, y, okLeft, okTop + (okPressed ? 2.0f : 0.0f), okLeft + okWidth, okTop + okHeight + (okPressed ? 2.0f : 0.0f) - (okPressed ? 3.0f : 0.0f), okHeight * 0.5f - 1.0f); });
    if (ok != nullptr && ok->width > 0) {
        BlitMask(bitmap, *ok, static_cast<int>(std::lround((w - ok->width) * 0.5f)), static_cast<int>(std::lround(okTop + (okHeight - ok->height) * 0.5f + (okPressed ? 2.0f : 0.0f))),
                 Hex(0x33230f), Hex(0x33230f), 0);
    }
    return bitmap;
}

Bitmap RenderChip(ChipKind kind, int width, int height, const Mask* label, bool rtl, bool pressed) {
    Bitmap bitmap;
    bitmap.width = std::max(width, 1);
    bitmap.height = std::max(height, 1);
    bitmap.rgba.assign(static_cast<size_t>(bitmap.width) * bitmap.height * 4, 0);
    const float w = static_cast<float>(bitmap.width), h = static_cast<float>(bitmap.height);
    const float s = h / 56.0f;   // the kit's scale

    // The housing: a dark outline, the rim, the body.
    const float radius = h * 0.5f;
    Paint(bitmap, Hex(0x071a30), Hex(0x071a30), 0, h, [&](float x, float y) { return RoundRect(x, y, 0, 0, w, h, radius); });
    Paint(bitmap, Hex(0x7cc4ec), Hex(0x2b7fb2), 0, h, [&](float x, float y) { return RoundRect(x, y, 1.5f * s, 1.5f * s, w - 1.5f * s, h - 1.5f * s, radius - 1.5f * s); });
    Paint(bitmap, Hex(0x1f6199), Hex(0x0b2a4a), 0, h, [&](float x, float y) { return RoundRect(x, y, 3.5f * s, 3.5f * s, w - 3.5f * s, h - 3.5f * s, radius - 3.5f * s); });

    // The round face at the start of the reading direction.
    const float diameter = h * 0.8f;
    const float inset = (h - diameter) * 0.5f;
    const float faceX = rtl ? w - inset - diameter * 0.5f : inset + diameter * 0.5f;
    float faceY = h * 0.5f;
    float faceRadius = diameter * 0.5f;
    const bool confirm = kind == ChipKind::Confirm;
    if (pressed) {
        faceRadius *= 0.9f;
        faceY += 2.0f * s;
    } else {
        const Colour lip = confirm ? Hex(0x6b3e10) : Hex(0x2a4a60);   // the lip the face stands on
        Paint(bitmap, lip, lip, 0, h, [&](float x, float y) { return Circle(x, y, faceX, faceY + 3.0f * s, faceRadius); });
    }
    const Colour faceTop = confirm ? Hex(0xffe489) : Hex(0xe3eff7), faceBottom = confirm ? Hex(0xe7a733) : Hex(0x8fb3c8);
    const float shade = pressed ? 0.78f : 1.0f;
    const Colour t = {faceTop.r * shade, faceTop.g * shade, faceTop.b * shade}, b = {faceBottom.r * shade, faceBottom.g * shade, faceBottom.b * shade};
    Paint(bitmap, t, b, faceY - faceRadius, faceY + faceRadius, [&](float x, float y) { return Circle(x, y, faceX, faceY, faceRadius); });

    // The glyph, an ink outline with its colour inside.
    const float u = faceRadius * 2.0f;   // the face's width
    auto point = [&](float fx, float fy, float& ox, float& oy) { ox = faceX - u * 0.5f + fx * u; oy = faceY - u * 0.5f + fy * u; };
    const Colour ink = Hex(0x33230f);
    const Colour inside = confirm ? Hex(0x4b8a34) : Hex(0xd0573a);
    auto stroke = [&](const float (*pts)[2], int count, float halfWidth, Colour colour) {
        for (int i = 0; i + 1 < count; ++i) {
            float ax, ay, bx, by;
            point(pts[i][0], pts[i][1], ax, ay);
            point(pts[i + 1][0], pts[i + 1][1], bx, by);
            Paint(bitmap, colour, colour, 0, h, [&](float x, float y) { return Segment(x, y, ax, ay, bx, by, halfWidth); });
        }
    };
    if (confirm) {
        static const float check[3][2] = {{0.27f, 0.52f}, {0.44f, 0.69f}, {0.75f, 0.33f}};
        stroke(check, 3, u * 0.115f, ink);
        stroke(check, 3, u * 0.075f, inside);
    } else {
        static const float one[2][2] = {{0.31f, 0.31f}, {0.69f, 0.69f}}, two[2][2] = {{0.69f, 0.31f}, {0.31f, 0.69f}};
        stroke(one, 2, u * 0.115f, ink);
        stroke(two, 2, u * 0.115f, ink);
        stroke(one, 2, u * 0.075f, inside);
        stroke(two, 2, u * 0.075f, inside);
    }

    // The label, in cream with a dark shadow, beside the face and centred on the rest of the pill.
    if (label != nullptr && label->width > 0 && label->height > 0 && !label->alpha.empty()) {
        const float zoneLeft = rtl ? 0.45f * h : inset + diameter + 0.2f * h;
        const float zoneRight = rtl ? w - inset - diameter - 0.2f * h : w - 0.45f * h;
        const float x0 = std::max(zoneLeft, (zoneLeft + zoneRight - label->width) * 0.5f);
        const int ox = static_cast<int>(std::lround(x0)), oy = static_cast<int>(std::lround((h - label->height) * 0.5f));
        for (int pass = 0; pass < 2; ++pass) {
            const Colour colour = pass == 0 ? Hex(0x071a30) : Hex(0xfff3d0);
            const int dy = pass == 0 ? std::max(1, static_cast<int>(std::lround(1.5f * s))) : 0;
            for (int y = 0; y < label->height; ++y)
                for (int x = 0; x < label->width; ++x) {
                    const int px = ox + x, py = oy + y + dy;
                    if (px < 0 || py < 0 || px >= bitmap.width || py >= bitmap.height) continue;
                    const float a = label->alpha[static_cast<size_t>(y) * label->width + x] / 255.0f * (pass == 0 ? 0.6f : 1.0f);
                    Over(bitmap.Pixel(px, py), colour, a);
                }
        }
    }
    return bitmap;
}

}  // namespace tpw::touch
