// feel_defaults_tests.cpp: the small-screen starts (platform/feel_defaults.h) and how a saved value wins over them
// (platform/frame_rate.h ResolveLimit). Pure functions: no display. Includes the OFF cases: a large screen gets no default.
#include "feel_defaults.h"

#include <cstdio>
#include <string>

namespace fe = tpw::feel;
namespace fr = tpw::framerate;
static int gFailures = 0;
#define CHECK(cond, what)                                                \
    do {                                                                 \
        if (!(cond)) {                                                   \
            std::printf("FAIL: %s (%s:%d)\n", what, __FILE__, __LINE__); \
            ++gFailures;                                                 \
        }                                                                \
    } while (0)

static void TestSize() {
    const fe::Size none{};
    CHECK(fe::DefaultRenderSize({1280, 800, 90.0f}, true) == (fe::Size{1280, 800}), "Deck panel: its own 1280x800");
    CHECK(fe::DefaultRenderSize({1280, 800, 60.0f}, false) == (fe::Size{1280, 800}), "a 1280x800 screen that is not a Deck: the same");
    CHECK(fe::DefaultRenderSize({1280, 720, 60.0f}, false) == (fe::Size{1280, 720}), "a 1280x720 screen: its own size");
    CHECK(fe::DefaultRenderSize({1366, 768, 60.0f}, false) == none, "1366x768 is wider than the small limit: the game's own start");
    // OFF: screens that are not small, and not a Deck, change nothing
    CHECK(fe::DefaultRenderSize({1920, 1080, 60.0f}, false) == none, "1080p desktop: unchanged");
    CHECK(fe::DefaultRenderSize({2560, 1600, 120.0f}, false) == none, "2560x1600: unchanged");
    CHECK(fe::DefaultRenderSize({3840, 2160, 60.0f}, false) == none, "4K: unchanged");
    CHECK(fe::DefaultRenderSize({5120, 2880, 60.0f}, false) == none, "5K: unchanged");
    CHECK(fe::DefaultRenderSize({0, 0, 0.0f}, false) == none, "a screen that cannot be asked: unchanged");
    CHECK(fe::DefaultRenderSize({0, 0, 0.0f}, true) == none, "a Deck whose screen cannot be asked: unchanged");
    // A Deck on another screen
    CHECK(fe::DefaultRenderSize({1920, 1080, 60.0f}, true) == (fe::Size{1920, 1080}), "docked at 1080p: the screen's size");
    CHECK(fe::DefaultRenderSize({1920, 1200, 60.0f}, true) == (fe::Size{1920, 1200}), "docked at 1920x1200: the screen's size");
    CHECK(fe::DefaultRenderSize({3840, 2160, 60.0f}, true) == (fe::Size{1920, 1080}), "docked at 4K: 1920x1080, not 3840 wide");
    // a small screen the game has no layout for (upright) keeps the game's start
    CHECK(fe::DefaultRenderSize({800, 1280, 60.0f}, false) == none, "an upright panel is narrower than the layouts: unchanged");
    CHECK(fe::IsPlayableSize(1280, 800) && fe::IsPlayableSize(512, 384) && !fe::IsPlayableSize(500, 400), "playable sizes");
}

static void TestDeckDetection() {
    CHECK(fe::IsSteamDeck("1", ""), "SteamDeck=1");
    CHECK(!fe::IsSteamDeck("0", ""), "SteamDeck=0");
    CHECK(!fe::IsSteamDeck(nullptr, ""), "nothing set");
    CHECK(fe::IsSteamDeck(nullptr, "Jupiter"), "the LCD Deck's board");
    CHECK(fe::IsSteamDeck(nullptr, "Galileo"), "the OLED Deck's board");
    CHECK(!fe::IsSteamDeck(nullptr, "MacBookPro18,1"), "another machine");
}

static void TestLimit() {
    const fr::Limit display{};
    CHECK(fe::DefaultFrameLimit({1280, 800, 90.0f}, true) == (fr::Limit{fr::LimitKind::Fixed, 45}), "90 Hz Deck: 45");
    CHECK(fe::DefaultFrameLimit({1280, 800, 89.99f}, true) == (fr::Limit{fr::LimitKind::Fixed, 45}), "89.99 Hz: 45");
    CHECK(fe::DefaultFrameLimit({1280, 800, 120.0f}, false) == (fr::Limit{fr::LimitKind::Fixed, 60}), "120 Hz small screen: 60");
    CHECK(fe::DefaultFrameLimit({1280, 800, 144.0f}, false) == (fr::Limit{fr::LimitKind::Fixed, 72}), "144 Hz: 72");
    CHECK(fe::DefaultFrameLimit({1280, 800, 60.0f}, true) == display, "60 Hz: Display rate");
    CHECK(fe::DefaultFrameLimit({1280, 800, 60.1f}, true) == display, "60.1 Hz is still a 60 Hz screen");
    CHECK(fe::DefaultFrameLimit({1280, 800, 50.0f}, true) == display, "50 Hz: Display rate");
    CHECK(fe::DefaultFrameLimit({1280, 800, 0.0f}, true) == display, "refresh unknown: Display rate");
    // OFF: a fast large screen keeps Display rate
    CHECK(fe::DefaultFrameLimit({2560, 1600, 120.0f}, false) == display, "120 Hz laptop: unchanged");
    CHECK(fe::DefaultFrameLimit({1920, 1080, 144.0f}, false) == display, "144 Hz 1080p desktop: unchanged");
    CHECK(fe::DefaultFrameLimit({3840, 2160, 144.0f}, false) == display, "144 Hz 4K: unchanged");
    CHECK(fe::DefaultFrameLimit({3840, 2160, 120.0f}, true) == (fr::Limit{fr::LimitKind::Fixed, 60}), "docked Deck at 120 Hz: 60");
}

static void TestSavedWins() {
    const fr::Limit half{fr::LimitKind::Fixed, 45};
    CHECK(fr::ResolveLimit("", half) == half, "nothing saved: the default");
    CHECK(fr::ResolveLimit("display", half).kind == fr::LimitKind::Display, "Display picked and saved wins");
    CHECK(fr::ResolveLimit("0", half).kind == fr::LimitKind::Display, "the old 0 wins");
    CHECK(fr::ResolveLimit("maximum", half).kind == fr::LimitKind::Maximum, "Maximum wins");
    CHECK(fr::ResolveLimit("60", half) == (fr::Limit{fr::LimitKind::Fixed, 60}), "60 wins");
    CHECK(fr::ResolveLimit("junk", half).kind == fr::LimitKind::Display, "an unreadable value is Display rate as before");
    CHECK(fr::ResolveLimit("", fr::Limit{}).kind == fr::LimitKind::Display, "no default: Display rate as before");
    CHECK(fr::EffectiveLimit("") == fr::Limit{}, "the default default is Display rate");
    fr::gDefaultLimit = half;
    CHECK(fr::EffectiveLimit("") == half, "the launcher's default, when set");
    CHECK(fr::EffectiveLimit("display").kind == fr::LimitKind::Display, "and a saved Display still wins");
    fr::gDefaultLimit = {};
}

static void TestNotificationText() {
    // the handheld default: a small screen or a Deck starts at Large, every other screen at Normal
    CHECK(fe::DefaultLargeNotificationText({1280, 800, 90.0f}, true), "Deck panel: Large by default");
    CHECK(fe::DefaultLargeNotificationText({1280, 800, 60.0f}, false), "a 1280x800 screen: Large by default");
    CHECK(fe::DefaultLargeNotificationText({1280, 720, 60.0f}, false), "a 1280x720 screen: Large by default");
    CHECK(fe::DefaultLargeNotificationText({3840, 2160, 60.0f}, true), "a docked Deck: Large by default");
    CHECK(!fe::DefaultLargeNotificationText({1920, 1080, 60.0f}, false), "1080p desktop: Normal");
    CHECK(!fe::DefaultLargeNotificationText({2560, 1600, 120.0f}, false), "2560x1600: Normal");
    CHECK(!fe::DefaultLargeNotificationText({0, 0, 0.0f}, false), "a screen that cannot be asked: Normal");
    // a saved value wins over the default, and an unreadable one is the default
    CHECK(fe::NotificationTextChoice("", false) == 0 && fe::NotificationTextChoice("", true) == 1, "nothing saved: the default");
    CHECK(fe::NotificationTextChoice("normal", true) == 0, "Normal saved wins over a handheld's default");
    CHECK(fe::NotificationTextChoice("large", false) == 1, "Large saved wins over an ordinary screen's default");
    CHECK(fe::NotificationTextChoice("Large", false) == 0 && fe::NotificationTextChoice("1.4", true) == 1, "an unknown value is the default");
    CHECK(fe::NotificationTextScale(0) == 1.0f, "Normal is the original's size exactly");
    CHECK(fe::NotificationTextScale(1) == 1.4f, "Large is 1.4");
    CHECK(std::string(fe::kNotificationTextKey) == "notification_text_scale", "the launcher.ini key");
}

int main() {
    TestNotificationText();
    TestSize();
    TestDeckDetection();
    TestLimit();
    TestSavedWins();
    if (gFailures != 0) {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("feel_defaults: all passed\n");
    return 0;
}
