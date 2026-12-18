// sim_tick_resolve_tests.cpp: "Steady simulation" and what Automatic makes of it (platform/sim_tick_resolve.h). Header only,
// no display, no game. A table of named cases, a sweep of every input combination against a second, independent statement of the
// rules, the parsers with garbage, and the Settings box's strings.
#include "sim_tick_resolve.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

namespace st = tpw::simtick;
namespace fr = tpw::framerate;
static int gChecks = 0;
static int gFailures = 0;
#define CHECK(cond, what)                                                \
    do {                                                                 \
        ++gChecks;                                                       \
        if (!(cond)) {                                                   \
            std::printf("FAIL: %s (%s:%d)\n", what, __FILE__, __LINE__); \
            ++gFailures;                                                 \
        }                                                                \
    } while (0)

static fr::Limit Display() { return {}; }
static fr::Limit Maximum() { return {fr::LimitKind::Maximum, 0}; }
static fr::Limit Fixed(int fps) { return {fr::LimitKind::Fixed, fps}; }

static st::Inputs Make(st::Mode setting, st::EnvOverride env, fr::Limit limit, bool isDefault, bool smooth, float refresh) {
    st::Inputs in;
    in.setting = setting;
    in.env = env;
    in.limit = limit;
    in.limitIsScreenDefault = isDefault;
    in.smoothMotion = smooth;
    in.refreshHz = refresh;
    return in;
}

struct Case {
    const char* name;
    st::Inputs in;
    bool on;
    st::Why why;
};

static void TestTable() {
    using M = st::Mode;
    using E = st::EnvOverride;
    using W = st::Why;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    const std::vector<Case> cases = {
        // The original-rate configurations: every one of them is off, the build 3 path.
        {"60 Hz desktop, Display, nothing set", Make(M::Automatic, E::None, Display(), false, false, 60.0f), false, W::AutoOriginalPace},
        {"59.94 Hz desktop, Display", Make(M::Automatic, E::None, Display(), false, false, 59.94f), false, W::AutoOriginalPace},
        {"120 Hz desktop, Display", Make(M::Automatic, E::None, Display(), false, false, 120.0f), false, W::AutoOriginalPace},
        {"144 Hz desktop, Display", Make(M::Automatic, E::None, Display(), false, false, 144.0f), false, W::AutoOriginalPace},
        {"90 Hz, Display (a Deck that chose Display)", Make(M::Automatic, E::None, Display(), false, false, 90.0f), false, W::AutoOriginalPace},
        {"refresh not known, Display", Make(M::Automatic, E::None, Display(), false, false, 0.0f), false, W::AutoOriginalPace},
        {"Maximum, no vsync", Make(M::Automatic, E::None, Maximum(), false, false, 60.0f), false, W::AutoOriginalPace},
        {"Maximum, refresh not known", Make(M::Automatic, E::None, Maximum(), false, false, 0.0f), false, W::AutoOriginalPace},
        {"a limit equal to the refresh (60 at 60)", Make(M::Automatic, E::None, Fixed(60), false, false, 60.0f), false, W::AutoCapNotBelowRefresh},
        {"a limit within the slack (60 at 59.94)", Make(M::Automatic, E::None, Fixed(60), false, false, 59.94f), false, W::AutoCapNotBelowRefresh},
        {"a limit 0.5 Hz under is not below", Make(M::Automatic, E::None, Fixed(60), false, false, 60.5f), false, W::AutoCapNotBelowRefresh},
        {"a limit above the refresh (90 at 60)", Make(M::Automatic, E::None, Fixed(90), false, false, 60.0f), false, W::AutoCapNotBelowRefresh},
        {"a limit with no refresh known (45)", Make(M::Automatic, E::None, Fixed(45), false, false, 0.0f), false, W::AutoCapRefreshUnknown},
        {"a limit with a refresh that is NaN", Make(M::Automatic, E::None, Fixed(45), false, false, nan), false, W::AutoCapRefreshUnknown},
        {"a limit with a refresh that is infinite", Make(M::Automatic, E::None, Fixed(45), false, false, inf), false, W::AutoCapRefreshUnknown},
        {"a limit with a negative refresh", Make(M::Automatic, E::None, Fixed(45), false, false, -90.0f), false, W::AutoCapRefreshUnknown},
        {"a limit of 0 fps is no limit", Make(M::Automatic, E::None, Fixed(0), false, false, 144.0f), false, W::AutoOriginalPace},
        {"a negative limit is no limit", Make(M::Automatic, E::None, Fixed(-30), false, false, 144.0f), false, W::AutoOriginalPace},
        // Where Automatic turns on.
        {"Deck: the default limit 45 at 90 Hz", Make(M::Automatic, E::None, Fixed(45), true, false, 90.0f), true, W::AutoScreenDefaultCap},
        {"small screen: the default limit 60 at 120 Hz", Make(M::Automatic, E::None, Fixed(60), true, false, 120.0f), true, W::AutoScreenDefaultCap},
        {"the default limit, refresh not known", Make(M::Automatic, E::None, Fixed(45), true, false, 0.0f), true, W::AutoScreenDefaultCap},
        {"player's 45 at 90 Hz", Make(M::Automatic, E::None, Fixed(45), false, false, 90.0f), true, W::AutoCapBelowRefresh},
        {"player's 30 at 60 Hz", Make(M::Automatic, E::None, Fixed(30), false, false, 60.0f), true, W::AutoCapBelowRefresh},
        {"player's 60 at 144 Hz", Make(M::Automatic, E::None, Fixed(60), false, false, 144.0f), true, W::AutoCapBelowRefresh},
        {"player's 40 at 60 Hz", Make(M::Automatic, E::None, Fixed(40), false, false, 60.0f), true, W::AutoCapBelowRefresh},
        {"player's 59 at 60 Hz (1 Hz under)", Make(M::Automatic, E::None, Fixed(59), false, false, 60.0f), true, W::AutoCapBelowRefresh},
        {"Smooth motion, Display, 60 Hz", Make(M::Automatic, E::None, Display(), false, true, 60.0f), true, W::AutoSmoothMotion},
        {"Smooth motion, refresh not known", Make(M::Automatic, E::None, Display(), false, true, 0.0f), true, W::AutoSmoothMotion},
        {"Smooth motion, Maximum", Make(M::Automatic, E::None, Maximum(), false, true, 60.0f), true, W::AutoSmoothMotion},
        {"Smooth motion with a limit at the refresh", Make(M::Automatic, E::None, Fixed(60), false, true, 60.0f), true, W::AutoSmoothMotion},
        // The setting wins over Automatic, both ways.
        {"On, original pace", Make(M::On, E::None, Display(), false, false, 60.0f), true, W::SettingOn},
        {"Off, Deck default limit", Make(M::Off, E::None, Fixed(45), true, false, 90.0f), false, W::SettingOff},
        {"Off, Smooth motion", Make(M::Off, E::None, Display(), false, true, 60.0f), false, W::SettingOff},
        {"Off, a limit below the refresh", Make(M::Off, E::None, Fixed(30), false, false, 60.0f), false, W::SettingOff},
        // The environment wins over the setting, both ways.
        {"env 1 over Off", Make(M::Off, E::On, Display(), false, false, 60.0f), true, W::EnvOn},
        {"env 0 over On", Make(M::On, E::Off, Display(), false, false, 60.0f), false, W::EnvOff},
        {"env 1 over Automatic at the original pace", Make(M::Automatic, E::On, Display(), false, false, 60.0f), true, W::EnvOn},
        {"env 0 over Automatic with the Deck default", Make(M::Automatic, E::Off, Fixed(45), true, true, 90.0f), false, W::EnvOff},
    };
    for (const Case& c : cases) {
        const st::Result r = st::Resolve(c.in);
        CHECK(r.on == c.on, c.name);
        CHECK(r.why == c.why, c.name);
        if (r.on != c.on || r.why != c.why) std::printf("  case: %s: got %d/%d, want %d/%d\n", c.name, r.on, static_cast<int>(r.why), c.on, static_cast<int>(c.why));
    }
}

// The rules again, written another way (a chain of what each input says, last word first), compared with Resolve for every
// combination of: setting (3) x env (3) x limit (Display, Maximum, 0, 29, 30, 45, 60, 90, 144 fps) x default flag (2) x smooth (2)
// x refresh (0, -1, NaN, 30, 59.94, 60, 60.4, 60.6, 75, 90, 120, 144, 240).
static bool Oracle(const st::Inputs& in) {
    bool on = false;                                              // the original pace
    const bool fixed = in.limit.kind == fr::LimitKind::Fixed && in.limit.fps > 0;
    const bool refreshKnown = std::isfinite(in.refreshHz) && in.refreshHz > 0.0f;
    if (fixed && in.limitIsScreenDefault) on = true;
    if (fixed && !in.limitIsScreenDefault && refreshKnown && static_cast<double>(in.refreshHz) > static_cast<double>(in.limit.fps) + 0.5) on = true;
    if (in.smoothMotion) on = true;
    if (in.setting == st::Mode::On) on = true;
    if (in.setting == st::Mode::Off) on = false;
    if (in.env == st::EnvOverride::On) on = true;
    if (in.env == st::EnvOverride::Off) on = false;
    return on;
}

static void TestSweep() {
    const st::Mode settings[] = {st::Mode::Automatic, st::Mode::On, st::Mode::Off};
    const st::EnvOverride envs[] = {st::EnvOverride::None, st::EnvOverride::On, st::EnvOverride::Off};
    std::vector<fr::Limit> limits = {Display(), Maximum()};
    for (int fps : {0, 29, 30, 45, 60, 90, 144}) limits.push_back(Fixed(fps));
    const float refreshes[] = {0.0f, -1.0f, std::numeric_limits<float>::quiet_NaN(), 30.0f, 59.94f, 60.0f, 60.4f, 60.6f, 75.0f, 90.0f, 120.0f, 144.0f, 240.0f};
    long total = 0, mismatches = 0, originalPace = 0, originalPaceOn = 0, autoOn = 0;
    for (st::Mode setting : settings)
        for (st::EnvOverride env : envs)
            for (const fr::Limit& limit : limits)
                for (bool isDefault : {false, true})
                    for (bool smooth : {false, true})
                        for (float refresh : refreshes) {
                            const st::Inputs in = Make(setting, env, limit, isDefault, smooth, refresh);
                            const st::Result r = st::Resolve(in);
                            ++total;
                            if (r.on != Oracle(in)) ++mismatches;
                            // Invariants. The environment, then the setting, then Automatic.
                            if (env == st::EnvOverride::On && !r.on) ++mismatches;
                            if (env == st::EnvOverride::Off && r.on) ++mismatches;
                            if (env == st::EnvOverride::None && setting == st::Mode::On && !r.on) ++mismatches;
                            if (env == st::EnvOverride::None && setting == st::Mode::Off && r.on) ++mismatches;
                            // Automatic on its own: Display rate or Maximum with Smooth motion off is the original pace, off.
                            const bool noLimit = limit.kind != fr::LimitKind::Fixed || limit.fps <= 0;
                            if (env == st::EnvOverride::None && setting == st::Mode::Automatic && noLimit && !smooth) {
                                ++originalPace;
                                if (r.on) ++originalPaceOn;
                            }
                            if (env == st::EnvOverride::None && setting == st::Mode::Automatic && r.on) ++autoOn;
                        }
    CHECK(total == 3L * 3 * 9 * 2 * 2 * 13, "the sweep covers every combination");
    CHECK(mismatches == 0, "every combination agrees with the second statement of the rules and the precedence");
    CHECK(originalPace > 0 && originalPaceOn == 0, "positive control: original-pace configurations were swept and none resolved on");
    CHECK(autoOn > 0, "positive control: Automatic does resolve on somewhere in the sweep");
    std::printf("sweep: %ld combinations, %ld mismatches, %ld original-pace, %ld of them on, %ld automatic-on\n", total, mismatches, originalPace, originalPaceOn, autoOn);
}

static void TestParsers() {
    CHECK(st::ParseMode("") == st::Mode::Automatic, "absent is Automatic");
    CHECK(st::ParseMode("auto") == st::Mode::Automatic, "auto");
    CHECK(st::ParseMode("on") == st::Mode::On && st::ParseMode("1") == st::Mode::On, "on and 1 (the old hidden key) are On");
    CHECK(st::ParseMode("off") == st::Mode::Off && st::ParseMode("0") == st::Mode::Off, "off and 0 are Off");
    for (const char* garbage : {"ON", "Off", " on", "on ", "2", "-1", "yes", "true", "11", "automatic", "\xff\xfe", "on\n", "0x1", "auto,on"})
        CHECK(st::ParseMode(garbage) == st::Mode::Automatic, (std::string("garbage in launcher.ini is Automatic: ") + garbage).c_str());
    CHECK(st::ParseMode(std::string(5000, '1')) == st::Mode::Automatic, "a very long value is Automatic");
    CHECK(st::ParseEnv(nullptr) == st::EnvOverride::None, "env unset is none");
    CHECK(st::ParseEnv("") == st::EnvOverride::None, "env empty is none");
    CHECK(st::ParseEnv("1") == st::EnvOverride::On && st::ParseEnv("0") == st::EnvOverride::Off, "env 1 and 0");
    for (const char* garbage : {"on", "off", "true", "2", "-1", " 1", "1 ", "01", "auto", "\xff"})
        CHECK(st::ParseEnv(garbage) == st::EnvOverride::None, (std::string("garbage in the environment is ignored: ") + garbage).c_str());
    // garbage in either place never turns it on at the original pace
    const st::Inputs plain = Make(st::ParseMode("garbage"), st::ParseEnv("garbage"), Display(), false, false, 60.0f);
    CHECK(!st::Resolve(plain).on && st::Resolve(plain).why == st::Why::AutoOriginalPace, "garbage everywhere at the original pace: off");
    // the setting values round-trip
    for (st::Mode m : {st::Mode::Automatic, st::Mode::On, st::Mode::Off}) CHECK(st::ParseMode(st::ModeValue(m)) == m, "ModeValue round-trips");
    // launcher.ini's frame rate limit garbage reaches Resolve as Display (framerate::ParseLimit), which is the original pace
    for (const char* garbage : {"abc", "-60", "29", "99999", "6 0", "60fps", "+60", "0x3c"}) {
        const st::Inputs in = Make(st::Mode::Automatic, st::EnvOverride::None, fr::ParseLimit(garbage), false, false, 90.0f);
        CHECK(!st::Resolve(in).on, (std::string("a garbage frame rate limit is Display rate: off ") + garbage).c_str());
    }
    CHECK(st::Resolve(Make(st::Mode::Automatic, st::EnvOverride::None, fr::ParseLimit("45"), false, false, 90.0f)).on, "launcher.ini 45 at 90 Hz resolves on");
    CHECK(!st::Resolve(Make(st::Mode::Automatic, st::EnvOverride::None, fr::ParseLimit("maximum"), false, false, 90.0f)).on, "launcher.ini maximum resolves off");
}

// What the Deck default does with launcher.ini and the limit's own parser, as launcher/main.cpp gives it to Resolve: the default
// limit counts as the screen's only while launcher.ini has no frame_rate_limit.
static void TestDefaultFlagAsTheLauncherSetsIt() {
    const fr::Limit deckDefault = Fixed(45);
    auto inputs = [&](const std::string& saved) {
        const fr::Limit limit = fr::ResolveLimit(saved, deckDefault);
        const bool isDefault = saved.empty() && deckDefault.kind == fr::LimitKind::Fixed;
        return Make(st::Mode::Automatic, st::EnvOverride::None, limit, isDefault, false, 90.0f);
    };
    CHECK(st::Resolve(inputs("")).on && st::Resolve(inputs("")).why == st::Why::AutoScreenDefaultCap, "Deck, nothing saved: the default limit, on");
    CHECK(!st::Resolve(inputs("display")).on, "Deck, Display saved: the original pace, off");
    CHECK(!st::Resolve(inputs("maximum")).on, "Deck, Maximum saved: off");
    CHECK(st::Resolve(inputs("90")).why == st::Why::AutoCapNotBelowRefresh && !st::Resolve(inputs("90")).on, "Deck, 90 saved at 90 Hz: not below the refresh, off");
    CHECK(st::Resolve(inputs("60")).on && st::Resolve(inputs("60")).why == st::Why::AutoCapBelowRefresh, "Deck, 60 saved: below the refresh, on");
    CHECK(!st::Resolve(inputs("garbage")).on, "Deck, garbage saved: Display rate, off");
}

static bool HasEmDash(const std::string& s) { return s.find("\xE2\x80\x94") != std::string::npos || s.find("\xE2\x80\x93") != std::string::npos; }

static void TestStrings() {
    const st::Inputs auto_on = Make(st::Mode::Automatic, st::EnvOverride::None, Fixed(45), true, false, 90.0f);
    const st::Inputs auto_off = Make(st::Mode::Automatic, st::EnvOverride::None, Display(), false, false, 60.0f);
    CHECK(st::ShownTitle(auto_on) == "Steady simulation: Automatic (on)", "title, automatic and on");
    CHECK(st::ShownTitle(auto_off) == "Steady simulation: Automatic (off)", "title, automatic and off");
    CHECK(st::ShownTitle(Make(st::Mode::On, st::EnvOverride::None, Display(), false, false, 60.0f)) == "Steady simulation: On", "title, On");
    CHECK(st::ShownTitle(Make(st::Mode::Off, st::EnvOverride::None, Fixed(45), true, false, 90.0f)) == "Steady simulation: Off", "title, Off");
    CHECK(st::ShownTitle(Make(st::Mode::Automatic, st::EnvOverride::On, Display(), false, false, 60.0f)) == "Steady simulation: On", "title, environment on");
    CHECK(st::ShownTitle(Make(st::Mode::On, st::EnvOverride::Off, Display(), false, false, 60.0f)) == "Steady simulation: Off", "title, environment off");
    // customer text: no em or en dash, no identifiers, no hex, no RNG or tick words, one short line
    const std::string line = st::ShownLine();
    for (const std::string& s : {st::ShownTitle(auto_on), st::ShownTitle(auto_off), line}) {
        CHECK(!HasEmDash(s), "no em dash in a Settings string");
        for (const char* banned : {"RNG", "random", "seed", "tick", "gPort", "_", "0x", "TPW", "clock", "param"})
            CHECK(s.find(banned) == std::string::npos, (std::string("Settings string is plain: ") + s + " / " + banned).c_str());
    }
    CHECK(line.size() < 100, "the helper line is short");
    // positive control: the checker catches a bad string
    CHECK(HasEmDash("a \xE2\x80\x94 b"), "positive control: the dash check trips on a dash");
}

int main() {
    TestTable();
    TestSweep();
    TestParsers();
    TestDefaultFlagAsTheLauncherSetsIt();
    TestStrings();
    std::printf("sim_tick_resolve: %d checks, %d failed\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
