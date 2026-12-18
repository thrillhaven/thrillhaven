// frame_rate_tests.cpp: the frame rate settings' rules (platform/frame_rate.h): parsing and keeping launcher.ini's values,
// the limiter's pacing math on a simulated clock, and the counter's figures. No display, no real clock.
#include "frame_rate.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace fr = tpw::framerate;
static int gFailures = 0;
#define CHECK(cond, what)                                                       \
    do {                                                                        \
        if (!(cond)) {                                                          \
            std::printf("FAIL: %s (%s:%d)\n", what, __FILE__, __LINE__);        \
            ++gFailures;                                                        \
        }                                                                       \
    } while (0)

static void TestParseAndPersist() {
    using K = fr::LimitKind;
    CHECK(fr::ParseLimit("").kind == K::Display, "absent is Display rate");
    CHECK(fr::ParseLimit("0").kind == K::Display, "legacy 0 (Monitor) is Display rate");
    CHECK(fr::ParseLimit("display").kind == K::Display, "display is Display rate");
    CHECK(fr::ParseLimit("maximum").kind == K::Maximum, "maximum");
    CHECK(fr::ParseLimit("60") == (fr::Limit{K::Fixed, 60}), "60");
    CHECK(fr::ParseLimit("30") == (fr::Limit{K::Fixed, 30}), "30 is the lowest");
    CHECK(fr::ParseLimit("29").kind == K::Display, "29 is below the lowest");
    CHECK(fr::ParseLimit("-60").kind == K::Display, "a sign is not a limit");
    CHECK(fr::ParseLimit("60fps").kind == K::Display, "words are not a limit");
    CHECK(fr::ParseLimit("99999").kind == K::Display, "five digits are not a limit");
    CHECK(fr::ParseLimit("Maximum").kind == K::Display, "the value is case sensitive, as the others are");
    // Every choice of the list round-trips through the value launcher.ini keeps, in the listed order.
    const char* expected[] = {"display", "maximum", "90", "60", "45", "40", "30"};
    for (int i = 0; i < fr::kChoiceCount; ++i) {
        CHECK(fr::LimitValue(fr::ChoiceLimit(i)) == expected[i], "the list's order and values");
        CHECK(fr::ChoiceIndex(fr::ParseLimit(fr::LimitValue(fr::ChoiceLimit(i)))) == i, "a choice round-trips");
    }
    CHECK(fr::ChoiceIndex(fr::ParseLimit("240")) == 2, "240 shows as 90, the nearest listed");
    CHECK(fr::ChoiceIndex(fr::ParseLimit("50")) == 4, "50 shows as 45 (ties go to the higher number listed first: 45)");
    CHECK(fr::ChoiceIndex(fr::ParseLimit("33")) == 6, "33 shows as 30");
    CHECK(fr::ParseSwitch("1") && !fr::ParseSwitch("0") && !fr::ParseSwitch("") && !fr::ParseSwitch("on"), "switches are 1 or off");
}

// Runs `frames` frames of a renderer that takes `workNs` to make each, paced to `limit` fps on a simulated clock, and
// answers the presented-frame count over the time that passed.
static double PacedRate(int limit, uint64_t workNs, int frames, uint64_t* endNs = nullptr) {
    const uint64_t frameNs = 1000000000ull / static_cast<uint64_t>(limit);
    uint64_t now = 1000000000ull, next = 0, start = 0;
    for (int i = 0; i < frames; ++i) {
        now += workNs;   // the frame is drawn
        const fr::Pace pace = fr::PaceFrame(now, next, frameNs);
        now += pace.waitNs;   // the limiter sleeps
        next = pace.nextTurn;
        if (i == 0) start = now;   // the first frame has no turn to keep to
    }
    if (endNs != nullptr) *endNs = now - start;
    return static_cast<double>(frames - 1) * 1e9 / static_cast<double>(now - start);
}

static void TestPacing() {
    // Over 10 seconds' worth of frames each listed limit shows that many frames a second (a count over the clock).
    for (int limit : {90, 60, 45, 40, 30}) {
        const double rate = PacedRate(limit, 2000000ull, limit * 10);   // 2 ms of work, always inside a turn
        CHECK(std::fabs(rate - limit) < 0.01 * limit, "a limit gives that many frames a second");
    }
    // A frame that takes longer than a turn is never rushed: the rate falls to the render's own.
    const double slow = PacedRate(60, 25000000ull, 100);   // 25 ms of work against a 16.7 ms turn
    CHECK(std::fabs(slow - 40.0) < 0.5, "a render slower than the limit runs at its own rate");
    // One late frame starts the grid again from now instead of the next ones catching up in a burst.
    uint64_t now = 1000000000ull, next = 0;
    const uint64_t frameNs = 1000000000ull / 60;
    fr::Pace pace = fr::PaceFrame(now, next, frameNs);
    CHECK(pace.waitNs == 0 && pace.nextTurn == now + frameNs, "the first frame waits for nothing");
    next = pace.nextTurn;
    now += 100000000ull;   // 100 ms hitch
    pace = fr::PaceFrame(now, next, frameNs);
    CHECK(pace.waitNs == 0 && pace.nextTurn == now + frameNs, "a late frame starts the grid again from now");
    next = pace.nextTurn;
    pace = fr::PaceFrame(now + 1000000ull, next, frameNs);
    CHECK(pace.waitNs == frameNs - 1000000ull, "the frame after a hitch waits its full turn");
}

static void TestCounter() {
    fr::Counter counter;
    CHECK(counter.Text() == "-- FPS", "no figure before the first window");
    // 60 frames a second for 2 seconds: the figure renews every half second and reads 60.
    const uint64_t step = 1000000000ull / 60;
    int renewals = 0;
    for (int i = 0; i <= 120; ++i)
        if (counter.Tick(5000000000ull + step * static_cast<uint64_t>(i))) ++renewals;
    CHECK(renewals >= 3 && renewals <= 4, "the figure renews about every half second");
    CHECK(std::fabs(counter.Fps() - 60.0) < 0.5, "60 frames a second reads 60");
    CHECK(std::fabs(counter.Ms() - 16.7) < 0.1, "and 16.7 ms a frame");
    // The rate drops to 30: the figure follows (a count over the clock, whatever the rate was).
    fr::Counter second;
    for (int i = 0; i <= 90; ++i) second.Tick(1000000000ull + 33333333ull * static_cast<uint64_t>(i));
    CHECK(std::fabs(second.Fps() - 30.0) < 0.5, "30 frames a second reads 30");
    CHECK(second.Text() == "30 FPS  33.3 MS", "the text");
}

int main() {
    TestParseAndPersist();
    TestPacing();
    TestCounter();
    if (gFailures != 0) {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("frame_rate_tests: all passed\n");
    return 0;
}
