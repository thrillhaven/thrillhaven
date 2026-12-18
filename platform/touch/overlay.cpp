#include "overlay.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <tuple>

#include "chip_art.h"
#include "gdi_text.h"
#include "platform.h"
#include "platform/opengl.h"
#include "touch_strings.h"

namespace tpw::touch {

OverlayState& Overlay() {
    static OverlayState state;
    return state;
}

namespace {

// A label's letters as coverage: rendered at twice the size and averaged down, as the game's own non-antialiased ink would
// be too coarse at a chip's size.
Mask MakeLabelMask(const std::string& text, int sizePx) {
    Mask mask;
    if (text.empty() || sizePx < 4) return mask;
    gdi_text::Style style;
    style.face = "Helvetica";
    style.height = -sizePx * 2;
    style.weight = 700;
    const auto font = gdi_text::Font::Create(style);
    if (!font) return mask;
    const int length = static_cast<int>(text.size());
    const int wide2 = static_cast<int>(std::ceil(font->Advance(text.c_str(), length))) + 8;
    const int high2 = sizePx * 2 + 8;
    std::vector<std::uint8_t> ink(static_cast<size_t>(wide2) * high2, 0);
    font->Draw(ink.data(), wide2, high2, 4, 4 + font->Ascent(), 1.0, text.c_str(), length);
    mask.width = (wide2 + 1) / 2;
    mask.height = (high2 + 1) / 2;
    mask.alpha.assign(static_cast<size_t>(mask.width) * mask.height, 0);
    for (int y = 0; y < mask.height; ++y)
        for (int x = 0; x < mask.width; ++x) {
            int sum = 0;
            for (int dy = 0; dy < 2; ++dy)
                for (int dx = 0; dx < 2; ++dx) {
                    const int sx = x * 2 + dx, sy = y * 2 + dy;
                    if (sx < wide2 && sy < high2) sum += ink[static_cast<size_t>(sy) * wide2 + sx];
                }
            mask.alpha[static_cast<size_t>(y) * mask.width + x] = static_cast<std::uint8_t>(sum / 4);
        }
    return mask;
}

struct CachedChip {
    GLuint texture = 0;
};
using ChipKey = std::tuple<int, int, int, bool, bool, std::string>;   // kind, width, height, pressed, rtl, label
std::map<ChipKey, CachedChip>& Cache() {
    static std::map<ChipKey, CachedChip> cache;
    return cache;
}

GLuint ChipTexture(ChipKind kind, int width, int height, bool pressed, bool rtl, const std::string& label) {
    auto& cache = Cache();
    const ChipKey key{static_cast<int>(kind), width, height, pressed, rtl, label};
    const auto found = cache.find(key);
    if (found != cache.end()) return found->second.texture;
    if (cache.size() > 24) {   // a window that keeps resizing: drop the lot rather than grow
        for (auto& entry : cache) glDeleteTextures(1, &entry.second.texture);
        cache.clear();
    }
    const Mask mask = MakeLabelMask(label, static_cast<int>(std::lround(height * 0.36f)));
    const Bitmap bitmap = RenderChip(kind, width, height, &mask, rtl, pressed);
    CachedChip chip;
    glGenTextures(1, &chip.texture);
    glBindTexture(GL_TEXTURE_2D, chip.texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, bitmap.width, bitmap.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, bitmap.rgba.data());
    cache[key] = chip;
    return chip.texture;
}

void DrawChip(const Box& points, const OverlayPlace& place, ChipKind kind, bool pressed, bool rtl) {
    const float x0 = points.left * place.scaleX + place.offsetX, y0 = points.top * place.scaleY + place.offsetY;
    const float x1 = points.right * place.scaleX + place.offsetX, y1 = points.bottom * place.scaleY + place.offsetY;
    const int width = std::max(1, static_cast<int>(std::lround(x1 - x0))), height = std::max(1, static_cast<int>(std::lround(y1 - y0)));
    const std::string label = Text(kind == ChipKind::Confirm ? "ct.chip.place" : "ct.chip.cancel");
    const GLuint texture = ChipTexture(kind, width, height, pressed, rtl, label);
    glBindTexture(GL_TEXTURE_2D, texture);
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f);
    glVertex2f(x0, y0);
    glTexCoord2f(1.0f, 0.0f);
    glVertex2f(x0 + width, y0);
    glTexCoord2f(1.0f, 1.0f);
    glVertex2f(x0 + width, y0 + height);
    glTexCoord2f(0.0f, 1.0f);
    glVertex2f(x0, y0 + height);
    glEnd();
}

}  // namespace

void DrawOverlay() {
    const OverlayState& state = Overlay();
    if (!state.chipsVisible) return;
    OverlayPlace place;
    if (!OverlayPlacement(place) || place.surfaceWide <= 0 || place.surfaceHigh <= 0) return;
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0.0, static_cast<double>(place.surfaceWide), static_cast<double>(place.surfaceHigh), 0.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glViewport(0, 0, place.surfaceWide, place.surfaceHigh);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_FOG);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_LIGHTING);
    glDepthMask(0);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    DrawChip(state.chips.cancel, place, ChipKind::Cancel, state.pressed == 2, state.rtl);
    DrawChip(state.chips.confirm, place, ChipKind::Confirm, state.pressed == 1, state.rtl);
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glPopAttrib();
}

}  // namespace tpw::touch
