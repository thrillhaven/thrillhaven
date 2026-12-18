// feel_defaults.h: the starting render size and frame rate limit for a small screen such as the Steam Deck's, free of SDL so the
// launcher and the tests use the same rules. Pure functions of the screen's size and refresh rate and of what the player saved.
//
// These are defaults only. Anything the player saved (the options panel's size in Config.tcf, launcher.ini's frame_rate_limit),
// --resolution and --aspect all win over them, and a screen that is not small (nor a Steam Deck) starts exactly as before.
//
// Why: the game's own start is the largest preset (3840 x 2400 on a 16:10 screen), drawn offscreen and scaled down. A Deck's GPU
// runs that at 17 to 27 passes a second. Drawn at the screen's own 1280 x 800 it runs far faster, and with vsync on every refresh
// of the Deck's 90 Hz screen, a frame that misses its 11 ms turn waits for the next one (45), so an even 45 looks smoother than
// an uneven 56.
#pragma once
#include <cmath>
#include <string>

#include "frame_rate.h"

namespace tpw::feel {

struct Size {
    int wide = 0;
    int high = 0;   // 0 x 0: no default, the game's own start stands
    bool operator==(const Size& other) const { return wide == other.wide && high == other.high; }
};

struct Screen {
    int wide = 0;           // the screen's size in pixels (0 x 0: not known)
    int high = 0;
    float refreshHz = 0.0f; // 0: not known
};

// A handheld's own panel: at or below this size (pixels) the screen is small, whatever the machine.
inline constexpr int kSmallWide = 1280;
inline constexpr int kSmallHigh = 800;
// A Steam Deck on a larger screen (docked) starts at the screen's size up to this, and at kDockedLargest above it.
inline constexpr int kDeckWide = 1920;
inline constexpr int kDeckHigh = 1200;
inline constexpr Size kDockedLargest{1920, 1080};
// The refresh rate above which a limit is chosen by default; at or below it the display's own rate is already low.
inline constexpr float kFastRefreshHz = 60.5f;

// SteamDeck=1 is set by Steam on the Deck (Game Mode and Desktop Mode); /sys/class/dmi/id/product_name is "Jupiter" (LCD) or
// "Galileo" (OLED) on the hardware, which also covers a game started outside Steam.
inline bool IsSteamDeck(const char* steamDeckEnv, const std::string& dmiProductName) {
    if (steamDeckEnv != nullptr && std::string(steamDeckEnv) == "1") return true;
    return dmiProductName == "Jupiter" || dmiProductName == "Galileo";
}

inline bool IsSmallScreen(const Screen& screen) {
    return screen.wide > 0 && screen.high > 0 && screen.wide <= kSmallWide && screen.high <= kSmallHigh;
}

// A size the game has a layout for: the rule the saved exact size obeys (include/TPSettings.h PortResolutionSize).
inline bool IsPlayableSize(int wide, int high) { return wide >= 512 && high >= 384 && wide <= 8192 && high <= 8192 && wide * 4 >= high * 5; }

// The render size to start at when the player saved none: the screen's own pixels on a small screen, and on a Steam Deck
// whatever its screen (a docked Deck's 1080p or 4K screen would render 3840 wide otherwise). {0, 0}: leave the game's start.
inline Size DefaultRenderSize(const Screen& screen, bool steamDeck) {
    if (screen.wide <= 0 || screen.high <= 0) return {};
    Size size;
    if (IsSmallScreen(screen)) {
        size = {screen.wide, screen.high};
    } else if (steamDeck) {
        const bool fitsDeckLimit = screen.wide <= kDeckWide && screen.high <= kDeckHigh;
        size = fitsDeckLimit ? Size{screen.wide, screen.high} : kDockedLargest;
    } else {
        return {};
    }
    return IsPlayableSize(size.wide, size.high) ? size : Size{};
}

// The frame rate limit to start at when launcher.ini has none: half of a refresh rate above 60 Hz on the same screens as above
// (90 Hz: 45, 120 Hz: 60), otherwise Display rate (no default). Never below the lowest limit the Settings box offers.
inline framerate::Limit DefaultFrameLimit(const Screen& screen, bool steamDeck) {
    const bool handheldClass = IsSmallScreen(screen) || steamDeck;
    if (!handheldClass || !(screen.refreshHz > kFastRefreshHz)) return {};
    const int half = static_cast<int>(std::floor(screen.refreshHz / 2.0f + 0.5f));
    return half >= framerate::kLowest ? framerate::Limit{framerate::LimitKind::Fixed, half} : framerate::Limit{};
}

// The Settings box's "Message text size": launcher.ini's notification_text_scale is "normal" or "large". Not saved, a handheld
// (a small screen or a Steam Deck) starts at Large and every other screen at Normal; a saved value always wins. Large draws the
// message panel's and the tooltip's text kNotificationLargeScale times larger (overrides/include/PortNotificationText.h).
inline constexpr const char* kNotificationTextKey = "notification_text_scale";
inline constexpr const char* kNotificationTextValues[2] = {"normal", "large"};
inline constexpr float kNotificationLargeScale = 1.4f;
inline bool DefaultLargeNotificationText(const Screen& screen, bool steamDeck) { return steamDeck || IsSmallScreen(screen); }
// What the launcher found for this screen (launcher/main.cpp sets it once, before the Settings box or the game reads the key).
inline bool gDefaultLargeNotificationText = false;
// The choice a saved value and that default make: 0 Normal, 1 Large.
inline int NotificationTextChoice(const std::string& saved, bool defaultLarge) {
    if (saved == kNotificationTextValues[0]) return 0;
    if (saved == kNotificationTextValues[1]) return 1;
    return defaultLarge ? 1 : 0;
}
inline float NotificationTextScale(int choice) { return choice == 1 ? kNotificationLargeScale : 1.0f; }

}  // namespace tpw::feel
