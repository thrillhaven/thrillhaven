// What touch draws over the game's picture (the present target, like the cursor): the Confirm and Cancel chips now.
// TouchInput keeps the state; tpw::SwapBuffers draws it after the cursor, so a frame dump shows what the player sees.
#pragma once

#include "chips.h"
#include "hotstrip.h"

namespace tpw {
// platform/window.cpp: where a window point lands on the frame about to be presented: pixel = point * scale + offset, on a
// surface of surfaceWide x surfaceHigh (the game's own pixels with the fit, the window's without). False without a window.
struct OverlayPlace {
    float scaleX = 1, scaleY = 1, offsetX = 0, offsetY = 0;
    int surfaceWide = 0, surfaceHigh = 0;
};
bool OverlayPlacement(OverlayPlace& place);
}  // namespace tpw

namespace tpw::touch {

struct OverlayState {
    bool chipsVisible = false;
    ChipRects chips;          // window points
    int pressed = 0;          // 0 none, 1 Confirm, 2 Cancel: the chip a finger is on
    bool rtl = false;
    // The hotkey strip (window points), the button a finger is on (-1 none) and whether the player asked for the keyboard.
    bool stripVisible = false;
    StripLayout strip;
    int pressedStrip = -1;
    bool keyboardAsked = false;
    // The first-run hint card; the launcher sets hintVisible, TouchInput lays it out.
    bool hintVisible = false;
    HintLayout hint;
    bool hintOkPressed = false;
};
OverlayState& Overlay();

// Draws the overlay (OpenGL calls through the platform's GL layer, so both backends take it). Does nothing when nothing shows.
void DrawOverlay();

}  // namespace tpw::touch
