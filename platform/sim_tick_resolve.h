// sim_tick_resolve.h: "Steady simulation", the launcher's choice between the park running by the game's own clock (off) and by
// the tick-time clock (on, overrides/include/PortSimTickClock.h), and what Automatic makes of it. Free of SDL and of the game,
// so the launcher, its Settings box and the tests use the same rules. It only decides gPortSimTickClock; the clock itself is
// PortSimTickClock.h's and nothing here touches a random number, a save or a tick.
//
// The setting (launcher.ini sim_tick_clock): automatic (absent, or anything not listed here), on ("on", "1"), off ("off", "0").
// TPW_SIM_TICK_CLOCK=1 or =0 in the environment wins over launcher.ini; any other value of it is ignored. It is resolved once,
// at game start, in launcher/main.cpp; the Settings box only writes launcher.ini, so a change applies at the next start.
//
// What "original rate" is. The original game has no frame rate: its loop draws as fast as the machine lets it (include/LbTime.h
// kPortFrameStepTime), and the park ticks every 31 ms of its clock, catching up from the clock's reading at the start of each
// pass (GameSys.cpp GAMESYSTEM_Tick). The park's outcomes depend on how long the passes are (spikes W3a, v3-RNG), so there is no
// one original rate to compare with. Build 3 paces the passes with vsync at the display's refresh and no cap; that is what a
// desktop does today, and Automatic leaves it alone (off), at any refresh. Automatic turns on only where the port itself sets
// another pace than that: a frame rate limit that bites (below the display's refresh), the small-screen or Steam Deck default
// limit, or Smooth motion. Where the rate cannot be told (no refresh rate known, "Maximum", or "Display") it stays off.
#pragma once

#include <cmath>
#include <cstdlib>
#include <string>

#include "frame_rate.h"

namespace tpw::simtick {

inline constexpr const char* kKey = "sim_tick_clock";            // launcher.ini
inline constexpr const char* kEnvName = "TPW_SIM_TICK_CLOCK";    // environment, 1 or 0
// A limit counts as below the refresh when it is more than this many Hz under it (59.94 Hz with a limit of 60 is not).
inline constexpr float kCapSlackHz = 0.5f;

enum class Mode { Automatic, On, Off };
enum class EnvOverride { None, On, Off };

inline Mode ParseMode(const std::string& value) {
    if (value == "on" || value == "1") return Mode::On;
    if (value == "off" || value == "0") return Mode::Off;
    return Mode::Automatic;
}
inline const char* ModeValue(Mode mode) { return mode == Mode::On ? "on" : mode == Mode::Off ? "off" : "auto"; }

// The environment's value as an override: "1" and "0" only; unset, empty or anything else is none.
inline EnvOverride ParseEnv(const char* value) {
    if (value == nullptr) return EnvOverride::None;
    const std::string text = value;
    return text == "1" ? EnvOverride::On : text == "0" ? EnvOverride::Off : EnvOverride::None;
}
inline EnvOverride ReadEnv() { return ParseEnv(std::getenv(kEnvName)); }

struct Inputs {
    Mode setting = Mode::Automatic;                     // launcher.ini
    EnvOverride env = EnvOverride::None;                // TPW_SIM_TICK_CLOCK
    framerate::Limit limit;                             // the frame rate limit in force (framerate::EffectiveLimit)
    bool limitIsScreenDefault = false;                  // that limit is the small-screen / Deck default, not the player's
    bool smoothMotion = false;                          // Smooth motion, as in force (launcher.ini, TPW_SMOOTH_MOTION)
    float refreshHz = 0.0f;                             // the screen's refresh rate; 0 or less, or not a number: not known
};

enum class Why {
    EnvOn, EnvOff, SettingOn, SettingOff,
    AutoSmoothMotion,       // on: Smooth motion is on
    AutoScreenDefaultCap,   // on: the small-screen / Deck default frame rate limit
    AutoCapBelowRefresh,    // on: a frame rate limit below the screen's refresh rate
    AutoCapRefreshUnknown,  // off: a limit, but the refresh rate is not known, so whether it bites is not
    AutoCapNotBelowRefresh, // off: a limit at or above the refresh rate: vsync holds the pace, as in build 3
    AutoOriginalPace,       // off: Display rate or Maximum, no Smooth motion: build 3's pace
};

struct Result {
    bool on = false;
    Why why = Why::AutoOriginalPace;
};

inline Result Resolve(const Inputs& in) {
    if (in.env == EnvOverride::On) return {true, Why::EnvOn};
    if (in.env == EnvOverride::Off) return {false, Why::EnvOff};
    if (in.setting == Mode::On) return {true, Why::SettingOn};
    if (in.setting == Mode::Off) return {false, Why::SettingOff};
    if (in.smoothMotion) return {true, Why::AutoSmoothMotion};
    if (in.limit.kind == framerate::LimitKind::Fixed && in.limit.fps > 0) {
        if (in.limitIsScreenDefault) return {true, Why::AutoScreenDefaultCap};
        if (!std::isfinite(in.refreshHz) || !(in.refreshHz > 0.0f)) return {false, Why::AutoCapRefreshUnknown};
        if (in.refreshHz - static_cast<float>(in.limit.fps) > kCapSlackHz) return {true, Why::AutoCapBelowRefresh};
        return {false, Why::AutoCapNotBelowRefresh};
    }
    return {false, Why::AutoOriginalPace};
}

// For the launcher's log (support log only; the Settings box shows ShownTitle and ShownLine).
inline const char* WhyText(Why why) {
    switch (why) {
        case Why::EnvOn: return "on (TPW_SIM_TICK_CLOCK=1)";
        case Why::EnvOff: return "off (TPW_SIM_TICK_CLOCK=0)";
        case Why::SettingOn: return "on (the launcher's Settings)";
        case Why::SettingOff: return "off (the launcher's Settings)";
        case Why::AutoSmoothMotion: return "on (automatic: Smooth motion)";
        case Why::AutoScreenDefaultCap: return "on (automatic: the default frame rate limit for this screen)";
        case Why::AutoCapBelowRefresh: return "on (automatic: a frame rate limit below the refresh rate)";
        case Why::AutoCapRefreshUnknown: return "off (automatic: a frame rate limit, refresh rate not known)";
        case Why::AutoCapNotBelowRefresh: return "off (automatic: the frame rate limit is not below the refresh rate)";
        case Why::AutoOriginalPace: return "off (automatic: the original pace)";
    }
    return "off";
}

// The Settings box. The refresh rate the launcher found for the screen (launcher/main.cpp sets it with the default limit).
inline float gScreenRefreshHz = 0.0f;

// The row's title, e.g. "Steady simulation: Automatic (on)"; with a choice made, "Steady simulation: On"; an environment
// override (a test run) shows as that choice.
inline std::string ShownTitle(const Inputs& in) {
    const Result result = Resolve(in);
    const Mode shown = in.env == EnvOverride::On ? Mode::On : in.env == EnvOverride::Off ? Mode::Off : in.setting;
    if (shown == Mode::On) return "Steady simulation: On";
    if (shown == Mode::Off) return "Steady simulation: Off";
    return std::string("Steady simulation: Automatic (") + (result.on ? "on" : "off") + ")";
}
inline const char* ShownLine() { return "Keeps park outcomes the same at any frame rate. A change applies at the next start."; }

}  // namespace tpw::simtick
