// frame_rate_overlay.cpp: the Settings box's "Show frame rate": a small counter in the top left corner of the picture, drawn
// over the present target after the cursor (platform/window.cpp SwapBuffers), with its own 5 x 7 pixel letters so that it
// needs no font. It counts the frames really shown, so it reads true under any limit, with vsync off, or on a display
// whose refresh rate changes. Off (the default) nothing here runs.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

#include "frame_rate.h"
#include "gfx.h"
#include "platform.h"
#include "platform/opengl.h"

namespace {

constexpr int kGlyphWide = 5;
constexpr int kGlyphHigh = 7;

// Each glyph's rows, top to bottom, the low five bits of a row the pixels left to right (bit 4 the leftmost).
struct Glyph {
    char letter;
    uint8_t rows[kGlyphHigh];
};
constexpr Glyph kGlyphs[] = {
    {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}}, {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
    {'2', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}}, {'3', {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}},
    {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}}, {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
    {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}}, {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
    {'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}}, {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
    {'F', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}}, {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
    {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}}, {'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}},
    {'-', {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}}, {'.', {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}},
};

const Glyph* FindGlyph(char letter) {
    for (const Glyph& glyph : kGlyphs)
        if (glyph.letter == letter) return &glyph;
    return nullptr;   // a space, or anything else: blank
}

tpw::framerate::Counter gCounter;

}  // namespace

namespace tpw::gfx {

void DrawFrameRateCounter(int wide, int high) {
    if (wide <= 0 || high <= 0) return;
    static uint64_t shown = 0;   // frames shown since the counter came on
    ++shown;
    // Each renewed figure is also written to the log (a frame-time log for a run on the Deck or a test run's count).
    if (gCounter.Tick(SDL_GetTicksNS()))
        tpw::Log("frame rate: %.1f fps, %.2f ms a frame (frame %llu shown)", gCounter.Fps(), gCounter.Ms(),
                 static_cast<unsigned long long>(shown));
    const std::string text = gCounter.Text();
    // A glyph pixel is at least 2 screen pixels, so letters are 14 pixels tall at 1280 x 800 and grow with the picture
    // (nothing below 9 pixels, the smallest text the Deck's screen reads).
    const int pixel = std::max(2, static_cast<int>(std::lround(static_cast<double>(high) / 400.0)));
    const int advance = (kGlyphWide + 1) * pixel;
    const int pad = 3 * pixel;
    const int margin = 4 * pixel;
    const int boxWide = static_cast<int>(text.size()) * advance - pixel + 2 * pad;
    const int boxHigh = kGlyphHigh * pixel + 2 * pad;

    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0.0, static_cast<double>(wide), static_cast<double>(high), 0.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glViewport(0, 0, wide, high);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_FOG);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glDepthMask(0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBegin(GL_QUADS);
    glColor4f(0.0f, 0.0f, 0.0f, 0.65f);
    const float left = static_cast<float>(margin), top = static_cast<float>(margin);
    glVertex2f(left, top);
    glVertex2f(left + static_cast<float>(boxWide), top);
    glVertex2f(left + static_cast<float>(boxWide), top + static_cast<float>(boxHigh));
    glVertex2f(left, top + static_cast<float>(boxHigh));
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    for (size_t i = 0; i < text.size(); ++i) {
        const Glyph* glyph = FindGlyph(text[i]);
        if (glyph == nullptr) continue;
        const float gx = left + static_cast<float>(pad + static_cast<int>(i) * advance);
        for (int row = 0; row < kGlyphHigh; ++row) {
            for (int col = 0; col < kGlyphWide; ++col) {
                if ((glyph->rows[row] & (1 << (kGlyphWide - 1 - col))) == 0) continue;
                const float x = gx + static_cast<float>(col * pixel), y = top + static_cast<float>(pad + row * pixel);
                glVertex2f(x, y);
                glVertex2f(x + static_cast<float>(pixel), y);
                glVertex2f(x + static_cast<float>(pixel), y + static_cast<float>(pixel));
                glVertex2f(x, y + static_cast<float>(pixel));
            }
        }
    }
    glEnd();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glPopAttrib();
}

}  // namespace tpw::gfx
