#include "overlay.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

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

// Textures made from the software art, kept by what they show. A window that keeps resizing makes new sizes: drop the lot
// rather than grow.
std::map<std::string, GLuint>& Cache() {
    static std::map<std::string, GLuint> cache;
    return cache;
}

template <class Make>
GLuint Texture(const std::string& key, Make make) {
    auto& cache = Cache();
    const auto found = cache.find(key);
    if (found != cache.end()) return found->second;
    if (cache.size() > 80) {
        for (auto& entry : cache) glDeleteTextures(1, &entry.second);
        cache.clear();
    }
    const Bitmap bitmap = make();
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, bitmap.width, bitmap.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, bitmap.rgba.data());
    cache[key] = texture;
    return texture;
}

struct Pixels {
    float x0, y0;
    int width, height;
};
Pixels ToPixels(const Box& points, const OverlayPlace& place) {
    const float x0 = points.left * place.scaleX + place.offsetX, y0 = points.top * place.scaleY + place.offsetY;
    const float x1 = points.right * place.scaleX + place.offsetX, y1 = points.bottom * place.scaleY + place.offsetY;
    return {x0, y0, std::max(1, static_cast<int>(std::lround(x1 - x0))), std::max(1, static_cast<int>(std::lround(y1 - y0)))};
}

void Quad(const Pixels& p) {
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f);
    glVertex2f(p.x0, p.y0);
    glTexCoord2f(1.0f, 0.0f);
    glVertex2f(p.x0 + p.width, p.y0);
    glTexCoord2f(1.0f, 1.0f);
    glVertex2f(p.x0 + p.width, p.y0 + p.height);
    glTexCoord2f(0.0f, 1.0f);
    glVertex2f(p.x0, p.y0 + p.height);
    glEnd();
}

std::string Key(const char* kind, int a, int b, int c, bool pressed, bool rtl, const std::string& label) {
    return std::string(kind) + "|" + std::to_string(a) + "|" + std::to_string(b) + "|" + std::to_string(c) + "|" + (pressed ? "p" : "u") + (rtl ? "r" : "l") + "|" + label;
}

void DrawChip(const Box& points, const OverlayPlace& place, ChipKind kind, bool pressed, bool rtl) {
    const Pixels p = ToPixels(points, place);
    const std::string label = Text(kind == ChipKind::Confirm ? "ct.chip.place" : "ct.chip.cancel");
    const GLuint texture = Texture(Key("chip", static_cast<int>(kind), p.width, p.height, pressed, rtl, label), [&] {
        const Mask mask = MakeLabelMask(label, static_cast<int>(std::lround(p.height * 0.36f)));
        return RenderChip(kind, p.width, p.height, &mask, rtl, pressed);
    });
    glBindTexture(GL_TEXTURE_2D, texture);
    Quad(p);
}

// The characters on the strip's faces: plain marks, not words.
const char* GlyphOf(StripButton button) {
    switch (button) {
    case StripButton::Map: return "M";
    case StripButton::RotateLeft: return "<";
    case StripButton::RotateRight: return ">";
    case StripButton::Pause: return "II";
    case StripButton::Keyboard: return "Aa";
    case StripButton::Cancel: return "X";
    }
    return "";
}

void DrawStripButton(int index, const Box& points, const OverlayPlace& place, bool pressed, bool asked) {
    const Pixels p = ToPixels(points, place);
    const StripButton button = static_cast<StripButton>(index);
    const std::string label = Text(StripLabelId(button));
    const int labelSize = static_cast<int>(std::lround(p.height * 0.15f));
    const bool showLabel = labelSize >= 9;   // the kit's floor for text
    const GLuint texture = Texture(Key("strip", index, p.width, p.height, pressed || asked, false, showLabel ? label : std::string()), [&] {
        const Mask glyph = MakeLabelMask(GlyphOf(button), static_cast<int>(std::lround(p.height * 0.26f)));
        const Mask words = showLabel ? MakeLabelMask(label, labelSize) : Mask{};
        return RenderStripButton(p.width, p.height, &glyph, showLabel ? &words : nullptr, pressed || asked);
    });
    glBindTexture(GL_TEXTURE_2D, texture);
    Quad(p);
}

void DrawHint(const OverlayState& state, const OverlayPlace& place) {
    const Pixels p = ToPixels(state.hint.card, place);
    const float scale = p.height / 260.0f;
    const std::string key = Key("hint", p.width, p.height, 0, state.hintOkPressed, false, Text("ct.hint.title") + Text("ct.hint.tap"));
    const GLuint texture = Texture(key, [&] {
        const char* ids[] = {"ct.hint.title", "ct.hint.tap", "ct.hint.hold", "ct.hint.pan", "ct.hint.pinch"};
        Mask lines[5];
        for (int i = 0; i < 5; ++i) lines[i] = MakeLabelMask(Text(ids[i]), static_cast<int>(std::lround((i == 0 ? 24.0f : 17.0f) * std::max(scale, 0.6f))));
        const Mask ok = MakeLabelMask(Text("ct.hint.ok"), static_cast<int>(std::lround(22.0f * std::max(scale, 0.6f))));
        return RenderHintCard(p.width, p.height, lines, 5, &ok, state.hintOkPressed);
    });
    glBindTexture(GL_TEXTURE_2D, texture);
    Quad(p);
}

// The controller's button guide: the touch hint card's housing and Got it button, with the guide's lines (the title first).
void DrawGuide(const OverlayState& state, const OverlayPlace& place) {
    const Pixels p = ToPixels(state.guide.card, place);
    const float scale = p.height / 380.0f;
    std::string joined;
    for (const std::string& line : state.guideLines) joined += line + "\n";
    const GLuint texture = Texture(Key("guide", p.width, p.height, 0, false, false, joined), [&] {
        std::vector<Mask> lines;
        for (size_t i = 0; i < state.guideLines.size(); ++i)
            lines.push_back(MakeLabelMask(state.guideLines[i], static_cast<int>(std::lround((i == 0 ? 24.0f : 17.0f) * std::max(scale, 0.6f)))));
        const Mask ok = MakeLabelMask(Text("cp.ok"), static_cast<int>(std::lround(22.0f * std::max(scale, 0.6f))));
        return RenderHintCard(p.width, p.height, lines.data(), static_cast<int>(lines.size()), &ok, false);
    });
    glBindTexture(GL_TEXTURE_2D, texture);
    Quad(p);
}

// ---- the focus ring: plain lines, no texture and no art ----

struct RoundedRect {
    float x0, y0, x1, y1, radius;
};

// The rectangle's outline as points, going round once; always the same count, so two of them make a band.
void RoundedPoints(const RoundedRect& rect, std::vector<std::pair<float, float>>& out) {
    constexpr int kSteps = 5;
    const float radius = std::max(0.0f, std::min(rect.radius, std::min(rect.x1 - rect.x0, rect.y1 - rect.y0) * 0.5f));
    const float centreX[4] = {rect.x1 - radius, rect.x1 - radius, rect.x0 + radius, rect.x0 + radius};
    const float centreY[4] = {rect.y0 + radius, rect.y1 - radius, rect.y1 - radius, rect.y0 + radius};
    for (int corner = 0; corner < 4; ++corner)
        for (int step = 0; step <= kSteps; ++step) {
            const float angle = (static_cast<float>(corner) * 90.0f - 90.0f + 90.0f * static_cast<float>(step) / kSteps) * 3.14159265f / 180.0f;
            out.emplace_back(centreX[corner] + radius * std::cos(angle), centreY[corner] + radius * std::sin(angle));
        }
}

// The band between two outlines, one colour.
void Band(const RoundedRect& outer, const RoundedRect& inner, float red, float green, float blue, float alpha) {
    std::vector<std::pair<float, float>> a, b;
    RoundedPoints(outer, a);
    RoundedPoints(inner, b);
    glColor4f(red, green, blue, alpha);
    glBegin(GL_QUADS);   // one quad a step round, only what the game's own GL header has
    for (size_t i = 0; i < a.size(); ++i) {
        const size_t next = (i + 1) % a.size();
        glVertex2f(a[i].first, a[i].second);
        glVertex2f(a[next].first, a[next].second);
        glVertex2f(b[next].first, b[next].second);
        glVertex2f(b[i].first, b[i].second);
    }
    glEnd();
}

// Around the button the pointer is on: a dark hairline, a white band and a soft inner line, so it reads on bright and dark panels.
// Distances are window points out from the button's edge.
void DrawFocusRing(const Box& points, const OverlayPlace& place) {
    const Pixels p = ToPixels(points, place);
    const float scale = std::max(0.5f, place.scaleX);
    const auto outline = [&](float outset) {
        const float d = outset * scale;
        return RoundedRect{p.x0 - d, p.y0 - d, p.x0 + static_cast<float>(p.width) + d, p.y0 + static_cast<float>(p.height) + d,
                           std::max(0.0f, (4.0f + outset) * scale)};
    };
    glDisable(GL_TEXTURE_2D);
    Band(outline(3.5f), outline(2.5f), 0.0f, 0.0f, 0.0f, 0.55f);
    Band(outline(2.5f), outline(0.5f), 1.0f, 1.0f, 1.0f, 0.85f);
    Band(outline(0.5f), outline(-0.5f), 1.0f, 1.0f, 1.0f, 0.35f);
}

}  // namespace

void DrawOverlay() {
    const OverlayState& state = Overlay();
    if (!state.chipsVisible && !state.stripVisible && !state.hintVisible && !state.guideVisible && !state.focusVisible) return;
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
    if (state.stripVisible)
        for (int i = 0; i < kStripButtonCount; ++i)
            DrawStripButton(i, state.strip.cell[i], place, state.pressedStrip == i, i == static_cast<int>(StripButton::Keyboard) && state.keyboardAsked);
    if (state.chipsVisible) {
        DrawChip(state.chips.cancel, place, ChipKind::Cancel, state.pressed == 2, state.rtl);
        DrawChip(state.chips.confirm, place, ChipKind::Confirm, state.pressed == 1, state.rtl);
    }
    if (state.hintVisible) DrawHint(state, place);
    if (state.guideVisible) DrawGuide(state, place);
    if (state.focusVisible) DrawFocusRing(state.focusBox, place);
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glPopAttrib();
}

}  // namespace tpw::touch
