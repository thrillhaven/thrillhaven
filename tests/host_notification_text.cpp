// host_notification_text.cpp: the Message text size's engine side (include/PortNotificationText.h, TPW_PORT_FIX notiftext).
// No game files and no window. Checked:
//   - the scale is 1 by default and then no sprite is scaled: ScaleFor answers 1 for every sprite, marked or not, and a scope
//     of 1 leaves the UI's font scale as it was (the original's output);
//   - only the two marked text objects are scaled, and Forget takes a mark back (a freed sprite's address is not kept);
//   - the scope multiplies the UI's font scale and puts it back, also when scopes are nested, and a scaled line height and
//     advance are the larger ones the layout wraps by (TbFontScaled, the font's own metrics);
//   - a text that does not fit its window at the larger size is told so (Fits), so it is drawn at the original size.
// Run by ctest ("notification_text"). Exits nonzero on a failure.
#include <cstdio>

#include "PortNotificationText.h"

static int gFailures = 0;
#define CHECK(cond, what)                                                \
    do {                                                                 \
        if (!(cond)) {                                                   \
            std::printf("FAIL: %s (%s:%d)\n", what, __FILE__, __LINE__); \
            ++gFailures;                                                 \
        }                                                                \
    } while (0)

namespace notif = tpw::notif;

int main() {
    int panelText = 0, tooltipText = 0, otherText = 0;

    // The default: the original's, whatever is marked.
    CHECK(gPortNotificationTextScale == 1.0f, "the default scale is 1");
    notif::Mark(notif::Slot::kMessagePanel, &panelText);
    notif::Mark(notif::Slot::kTooltip, &tooltipText);
    CHECK(notif::ScaleFor(&panelText) == 1.0f && notif::ScaleFor(&tooltipText) == 1.0f, "scale 1: marked sprites are not scaled");
    CHECK(notif::ScaleFor(&otherText) == 1.0f && notif::ScaleFor(nullptr) == 1.0f, "scale 1: no other sprite is scaled");
    gTbFontScale = 1.0625f;
    const uint32_t before = TbFontScaled(26, TbFontScaleFor(26));
    {
        notif::FontScaleScope same(notif::ScaleFor(&panelText));
        CHECK(gTbFontScale == 1.0625f, "scale 1: the UI's font scale is untouched inside the scope");
        CHECK(TbFontScaled(26, TbFontScaleFor(26)) == before, "scale 1: the metrics are the original's");
    }
    CHECK(gTbFontScale == 1.0625f, "scale 1: and after it");

    // Large: only the two marked sprites.
    gPortNotificationTextScale = 1.4f;
    CHECK(notif::ScaleFor(&panelText) == 1.4f && notif::ScaleFor(&tooltipText) == 1.4f, "Large: the message panel and the tooltip");
    CHECK(notif::ScaleFor(&otherText) == 1.0f && notif::ScaleFor(nullptr) == 1.0f, "Large: no other text object, not a null one");
    notif::Forget(notif::Slot::kTooltip);
    CHECK(notif::ScaleFor(&tooltipText) == 1.0f && notif::ScaleFor(&panelText) == 1.4f, "Forget takes one mark back");

    // The scope: the font scale times the setting while it lives, then as it was.
    gTbFontScale = 1.0f;
    {
        notif::FontScaleScope larger(1.4f);
        CHECK(gTbFontScale == 1.4f, "the scope multiplies the UI's font scale");
        CHECK(TbFontScaled(26, TbFontScaleFor(26)) == 36, "the line height and advances grow with it (26 to 36)");
        {
            notif::FontScaleScope nested(1.0f);
            CHECK(gTbFontScale == 1.4f, "a scope of 1 inside one changes nothing");
        }
        CHECK(gTbFontScale == 1.4f, "and leaves the outer one in place");
    }
    CHECK(gTbFontScale == 1.0f, "the scope puts the UI's font scale back");
    CHECK(TbFontScaled(26, TbFontScaleFor(26)) == 26, "and the metrics are the original's again");
    gTbFontScale = 1.25f;
    {
        notif::FontScaleScope larger(1.4f);
        CHECK(gTbFontScale == 1.25f * 1.4f, "on a larger screen the setting multiplies the UI's own scale");
    }
    CHECK(gTbFontScale == 1.25f, "and it is put back");
    gTbFontScale = 1.0f;

    // The fit rule: wrap again inside the window, never cut off.
    CHECK(notif::Fits(300, 40, 320, 48), "a text inside the window fits");
    CHECK(notif::Fits(320, 48, 320, 48), "exactly the window fits");
    CHECK(!notif::Fits(321, 40, 320, 48), "wider than the window does not");
    CHECK(!notif::Fits(300, 49, 320, 48), "taller than the window does not");
    CHECK(!notif::Fits(0, 1, 0, 0), "an empty window holds nothing");

    gPortNotificationTextScale = 1.0f;
    if (gFailures != 0) {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("notification_text: all passed\n");
    return 0;
}
