// smooth_motion_tests: "Smooth motion" (overrides/include/PortSmoothMotion.h), the guests' turn step. Header only, no
// game: a model of GAMESYSTEM_Tick's state 10 timing (src/game/GameSys.cpp: the 2 s catch-up clamp, the 31 ms tick that
// adds before it runs, a turn every eighth tick, at most three turns a pass, init_time) and of
// CPeep::UpdatePositionInEngine's blend (the step clamped to 0..1 between the place before the turn and after it).
// Off must be the original's step bit for bit; on, a walking guest must move on every frame drawn, never backwards, at
// 30 to 144 frames a second and at the game's speeds. The positive controls show that the detector finds the original's
// hold after each turn, so a zero on the smoothed side is a result, not a blind test.
#include "PortSmoothMotion.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

int gFailures = 0;
int gChecks = 0;

void Check(bool ok, const char* what) {
    ++gChecks;
    if (!ok) {
        ++gFailures;
        std::printf("FAIL: %s\n", what);
    }
}

uint32_t Bits(float f) {
    uint32_t b;
    std::memcpy(&b, &f, sizeof b);
    return b;
}

// CPeep::UpdatePositionInEngine's blend of one coordinate (the clamp to 0..1, then prev + step * (cur - prev)).
double Blend(float step, double prev, double cur) {
    float f = step < 0.0f ? 0.0f : (step > 1.0f ? 1.0f : step);
    return prev + static_cast<double>(f) * (cur - prev);
}

struct Loop {
    int32_t tickTime = 0, lastTurn = 0, tickCount = 0;
    double prev = 0, cur = 0;   // the guest's place before and after the last turn (one unit a turn)
    void InitTime(int32_t now) {   // init_time
        tickTime = now;
        lastTurn = now;
        tickCount = 0;
    }
    // One park pass at game clock `now`: returns the step the pass draws with.
    float Pass(int32_t now, bool smooth, bool walking = true) {
        if (now - tickTime > 2000) tickTime = now - 2000;
        int turns = 0;
        while (now > tickTime) {
            tickTime += 31;
            ++tickCount;
            if ((tickCount & 7) == 0) {
                lastTurn = tickTime;
                if (turns < 3) {
                    ++turns;
                    prev = cur;
                    if (walking) cur += 1.0;
                }
            }
        }
        float step = static_cast<float>(now - lastTurn) / 248.0f;   // GameSys.cpp's line, as the port keeps it
        if (smooth) step = tpw::PortSmoothTurnStep(now, lastTurn);
        return step;
    }
};

struct Run {
    int passes = 0, holds = 0, backwards = 0;
    double maxMove = 0, sumMove = 0, minStep = 1e9, maxStep = -1e9;
};

// Presents at `hz` for `seconds`, the game clock running at `speed` times real time (integer milliseconds, as gClock.Read).
Run Simulate(double hz, double speed, bool smooth, double seconds = 20.0) {
    Loop loop;
    loop.InitTime(0);
    Run r;
    double last = 0;
    bool first = true;
    const int frames = static_cast<int>(seconds * hz);
    for (int i = 1; i <= frames; ++i) {
        const int32_t now = static_cast<int32_t>(std::floor(i * 1000.0 / hz * speed));
        const float step = loop.Pass(now, smooth);
        const double drawn = Blend(step, loop.prev, loop.cur);
        if (i * 1000.0 / hz < 1000.0) {   // the first second: let the walk start
            last = drawn;
            continue;
        }
        if (!first) {
            const double move = drawn - last;
            ++r.passes;
            if (move == 0.0) ++r.holds;
            if (move < 0.0) ++r.backwards;
            if (move > r.maxMove) r.maxMove = move;
            r.sumMove += move;
        }
        r.minStep = std::fmin(r.minStep, step);
        r.maxStep = std::fmax(r.maxStep, step);
        first = false;
        last = drawn;
    }
    return r;
}

void TestOffIsOriginal() {
    // the original's expression and the header's copy, every millisecond gap the loop can give and well beyond, bit for bit
    bool same = true;
    for (int32_t gap = -100000; gap <= 100000 && same; ++gap) {
        const int32_t now = 123456 + gap, lastTurn = 123456;
        const float original = static_cast<float>(now - lastTurn) / 248.0f;
        same = Bits(original) == Bits(tpw::OriginalTurnStep(now, lastTurn));
    }
    Check(same, "off: OriginalTurnStep is the original's step bit for bit over -100000..100000 ms");
    // the gate: a fresh program has the switch off
    Check(!gPortSmoothMotion, "off: gPortSmoothMotion is false unless the launcher sets it");
    // the same pass with smooth off gives the original's step (Loop::Pass keeps GameSys.cpp's two lines)
    Loop a, b;
    bool passSame = true;
    for (int i = 1; i < 4000; ++i) {
        const int32_t now = i * 17;
        const float x = a.Pass(now, false);
        b.Pass(now, false);
        const float y = static_cast<float>(now - b.lastTurn) / 248.0f;
        passSame = passSame && Bits(x) == Bits(y);
    }
    Check(passSame, "off: the loop's step equals the original line on every pass");
}

void TestSmoothStep() {
    Check(tpw::PortSmoothTurnStep(1000, 1000) == 31.0f / 248.0f, "on: at the turn's label the step is one tick in (0.125)");
    Check(tpw::PortSmoothTurnStep(969, 1000) == 0.0f, "on: one tick before the label (the turn's earliest run) is 0");
    Check(tpw::PortSmoothTurnStep(1217, 1000) == 1.0f, "on: 217 ms after the label (the next turn's earliest run) is 1");
    Check(tpw::PortSmoothTurnStep(1000 + 2000, 1000) > 1.0f && Blend(tpw::PortSmoothTurnStep(3000, 1000), 5, 6) == 6,
          "on: a long gap waits at the place after the turn");
    Check(Blend(tpw::PortSmoothTurnStep(500, 1000), 5, 6) == 5, "on: a clock behind the turn (negative) stands at the place before");
}

void TestRates() {
    const double rates[] = {30, 45, 60, 90, 120, 144};
    for (double hz : rates) {
        char what[160];
        const Run off = Simulate(hz, 1.0, false);
        const Run on = Simulate(hz, 1.0, true);
        const double mean = on.sumMove / on.passes;
        std::printf("%5.0f Hz  off: holds %4d of %5d, step %.3f..%.3f, max move %.3f   on: holds %d, backwards %d, step %.3f..%.3f, "
                    "max move %.3f, mean %.3f\n",
                    hz, off.holds, off.passes, off.minStep, off.maxStep, off.maxMove, on.holds, on.backwards, on.minStep,
                    on.maxStep, on.maxMove, mean);
        if (hz >= 60) {
            std::snprintf(what, sizeof what, "positive control %.0f Hz: off holds a walking guest after turns", hz);
            Check(off.holds > off.passes / 20, what);
            std::snprintf(what, sizeof what, "positive control %.0f Hz: off's step goes below 0", hz);
            Check(off.minStep < 0.0, what);
        }
        std::snprintf(what, sizeof what, "on %.0f Hz: a walking guest moves on every frame", hz);
        Check(on.holds == 0, what);
        std::snprintf(what, sizeof what, "on %.0f Hz: never backwards", hz);
        Check(on.backwards == 0 && off.backwards == 0, what);
        std::snprintf(what, sizeof what, "on %.0f Hz: the step stays within 0..1 (no extrapolation)", hz);
        Check(on.minStep >= 0.0 && on.maxStep <= 1.0, what);
        // even pacing: no frame moves more than 1.5 frames' worth (+ the clock's 1 ms grain); off jumps the last eighth
        const double frameMove = (1000.0 / hz + 1.0) / 248.0;
        std::snprintf(what, sizeof what, "on %.0f Hz: no jump at the turn (max move %.4f, a frame %.4f)", hz, on.maxMove, frameMove);
        Check(on.maxMove <= 1.5 * frameMove, what);
        std::snprintf(what, sizeof what, "on %.0f Hz: one stride a turn on average (mean %.4f)", hz, mean);
        Check(std::fabs(mean - (1000.0 / hz) / 248.0) < 0.01, what);
    }
}

void TestSpeedsAndPause() {
    // the game's speeds: the clock runs faster; the loop's three-turns cap holds; never backwards, never more holds than off
    const double speeds[] = {0.5, 2.0, 3.0, 5.0};
    for (double speed : speeds) {
        char what[120];
        const Run off = Simulate(60, speed, false), on = Simulate(60, speed, true);
        std::printf("speed %.1fx at 60 Hz: off holds %d, on holds %d, on backwards %d, on max move %.3f\n", speed, off.holds,
                    on.holds, on.backwards, on.maxMove);
        std::snprintf(what, sizeof what, "speed %.1fx: on never backwards", speed);
        Check(on.backwards == 0, what);
        std::snprintf(what, sizeof what, "speed %.1fx: on holds no more than off", speed);
        Check(on.holds <= off.holds, what);
    }
    // pause: the clock stands; the drawing stands, on and off, wherever the step is
    for (int smooth = 0; smooth < 2; ++smooth) {
        Loop loop;
        loop.InitTime(0);
        for (int i = 1; i < 100; ++i) loop.Pass(i * 16, smooth != 0);
        const float s1 = loop.Pass(1600, smooth != 0);
        const double d1 = Blend(s1, loop.prev, loop.cur);
        bool still = true;
        for (int i = 0; i < 50; ++i) {
            const float st = loop.Pass(1600, smooth != 0);
            still = still && Blend(st, loop.prev, loop.cur) == d1;
        }
        Check(still, smooth ? "pause: on, the guest stands still" : "pause: off, the guest stands still");
    }
}

void TestCuts() {
    // load or restart: init_time puts the tick and turn times at now; on's first step is 0.125 (between the loaded places),
    // finite and within 0..1; the next turn is reached at 1
    Loop loop;
    loop.prev = 10;
    loop.cur = 11;
    loop.InitTime(5000);
    const float s = loop.Pass(5000, true);
    Check(std::isfinite(s) && s >= 0.0f && s <= 1.0f, "load: the first smoothed step is within 0..1");
    double last = Blend(s, loop.prev, loop.cur);
    bool forward = true;
    for (int i = 1; i < 200; ++i) {
        const float st = loop.Pass(5000 + i * 16, true);   // first: Pass moves prev and cur at a turn
        const double d = Blend(st, loop.prev, loop.cur);
        forward = forward && d >= last;
        last = d;
    }
    Check(forward, "load: after init_time the guest only walks forward");
    // spawn and teleport: the game sets the place before the turn to the new place (Peep.cpp), so any step draws it there
    const float steps[] = {-5.0f, -0.12f, 0.0f, 0.125f, 0.5f, 1.0f, 9.0f};
    bool pinned = true;
    for (float st : steps) pinned = pinned && Blend(st, 42.0, 42.0) == 42.0;
    Check(pinned, "spawn/teleport: a guest whose two places agree is drawn there at every step (no smear)");
    // a clock that stands or goes back (dt 0 or negative): the step falls, the blend clamps, nothing is NaN
    Loop back;
    back.InitTime(0);
    for (int i = 1; i < 100; ++i) back.Pass(i * 16, true);
    const float behind = back.Pass(100, true);
    Check(std::isfinite(behind) && Blend(behind, back.prev, back.cur) >= back.prev, "clock back: clamped at the place before the turn");
    // the 2 s catch-up clamp (a hitch): at most three turns, the step stays finite and the blend within the places
    Loop hitch;
    hitch.InitTime(0);
    for (int i = 1; i < 100; ++i) hitch.Pass(i * 16, true);
    const float after = hitch.Pass(1584 + 5000, true);
    const double d = Blend(after, hitch.prev, hitch.cur);
    Check(std::isfinite(after) && d >= hitch.prev && d <= hitch.cur, "hitch: after a 5 s stall the drawing is between the two places");
}

}  // namespace

int main() {
    TestOffIsOriginal();
    TestSmoothStep();
    TestRates();
    TestSpeedsAndPause();
    TestCuts();
    std::printf("smooth_motion: %d checks, %d failed\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
