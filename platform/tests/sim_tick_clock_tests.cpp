// sim_tick_clock_tests: the tick-time clock for the park simulation (overrides/include/PortSimTickClock.h). Header only, no
// game: a model of GAMESYSTEM_Tick's state 10 (src/game/GameSys.cpp: the clock read at the start of a pass, the 31 ms tick
// that adds before it runs), with two readers of the game clock like the ones spike v3-RNG found: a script inside the tick
// that runs again `period` ms after it last ran (SCR_ScriptTick, RSSE_Tick), and a once-a-pass walk (WALKNODE_Tick) that
// moves on when its time is up and starts the next leg from the clock, which the in-tick script waits for. The record is the
// tick in which each event happened. Off must leave every reading the original's; on, the record must be the same at every
// pass step. The positive control shows the model finds the original's dependence on the step, so equal records on the
// switched side are a result, not a blind test.
#include "PortSimTickClock.h"

#include <cstdint>
#include <cstdio>
#include <vector>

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

// The game clock as CSaveableTime::ReadSaveableTime answers with the switch (the real reading is the pass's time).
int32_t gPassTime = 0;
int32_t ReadClock() { return TPW_SIM_TICK_CLOCK_ON() ? tpw::simclock::Answer(gPassTime) : gPassTime; }

struct Model {
    int32_t tickTime = 0;
    int32_t tickCount = 0;
    // the in-tick script
    int32_t scriptNext = 0;
    // the walk: 0 waiting for the script, 1 walking until walkEnd, then back to 0
    int32_t walkState = 0;
    int32_t walkEnd = 0;
    std::vector<int32_t> events;   // the tick of every script run that started a walk, and of every walk's end (negated)
};
Model* gModel = nullptr;

void WalkTick() {   // the once-a-pass reader (RSSE_RenderTick)
    Model& m = *gModel;
    if (m.walkState == 1 && ReadClock() >= m.walkEnd) {
        m.walkState = 0;
        m.events.push_back(-m.tickCount);
    }
}

void ScriptTick() {   // the in-tick reader
    Model& m = *gModel;
    const int32_t now = ReadClock();
    if (now <= m.scriptNext) return;
    m.scriptNext = now + 62;
    if (m.walkState == 0) {
        m.walkState = 1;
        m.walkEnd = now + 450;
        m.events.push_back(m.tickCount);
    }
}

// Runs the park for `ms` of game time at one pass every `step` microseconds; answers the event record.
std::vector<int32_t> Run(int32_t stepMicros, int32_t ms) {
    Model m;
    gModel = &m;
    tpw::simclock::gPinned = false;
    tpw::simclock::gAt = 0;
    for (int64_t pass = 1;; ++pass) {
        gPassTime = static_cast<int32_t>(pass * stepMicros / 1000);
        if (gPassTime > ms) break;
        const int32_t now = gPassTime;
        while (now > m.tickTime) {
            m.tickTime += 31;
            if (TPW_SIM_TICK_CLOCK_ON()) tpw::simclock::BeforeTick(m.tickTime, WalkTick);
            ++m.tickCount;
            if ((m.tickCount & 1) == 0) ScriptTick();
        }
        if (TPW_SIM_TICK_CLOCK_ON()) tpw::simclock::AfterTicks();
        if (TPW_SIM_TICK_CLOCK_ON()) tpw::simclock::RunAt(m.tickTime, WalkTick); else WalkTick();
    }
    gModel = nullptr;
    return m.events;
}

void TestOffIsOriginal() {
    gPortSimTickClock = false;
    tpw::simclock::gPinned = true;   // even if something left it pinned, off answers the reading
    tpw::simclock::gAt = 5;
    gPassTime = 1234;
    Check(ReadClock() == 1234, "off: the clock answers the original's reading");
    tpw::simclock::gPinned = false;
    gPortSimTickClock = true;
    Check(ReadClock() == 1234, "on, not pinned: the original's reading");
    tpw::simclock::RunAt(77, [] { Check(ReadClock() == 77, "on, pinned: the pinned time"); });
    Check(ReadClock() == 1234 && !tpw::simclock::gPinned, "RunAt puts the reading back");
    gPortSimTickClock = false;
}

void TestRates() {
    const int32_t steps[] = {33000, 16500, 11111, 8250, 6944};   // 30, 60, 90, 121 and 144 passes a second
    gPortSimTickClock = false;
    bool offDiffers = false;
    const std::vector<int32_t> offBase = Run(steps[0], 60000);
    for (int32_t step : steps) offDiffers = offDiffers || Run(step, 60000) != offBase;
    Check(offDiffers, "positive control: off, the record depends on the pass step");
    Check(offBase.size() > 50, "the model makes events");

    gPortSimTickClock = true;
    const std::vector<int32_t> onBase = Run(steps[0], 60000);
    for (int32_t step : steps) {
        char what[96];
        std::snprintf(what, sizeof what, "on: the record at %d us a pass equals 33000's", step);
        Check(Run(step, 60000) == onBase, what);
    }
    Check(Run(16500, 60000) == Run(16500, 60000), "on: a repeat is equal");
    gPortSimTickClock = false;
}

void TestBetweenTicks() {
    // A pass of two ticks: the walk is checked at the first tick's label before the second tick runs.
    gPortSimTickClock = true;
    std::vector<int32_t> seen;
    static std::vector<int32_t>* sSeen = nullptr;
    sSeen = &seen;
    tpw::simclock::gPinned = false;
    tpw::simclock::BeforeTick(31, [] { sSeen->push_back(-1); });   // first tick of the pass: nothing between
    Check(seen.empty() && tpw::simclock::gAt == 31, "the first tick of a pass runs nothing between");
    tpw::simclock::BeforeTick(62, [] { sSeen->push_back(ReadClock()); });
    Check(seen.size() == 1 && seen[0] == 31, "between two ticks of a pass: once, at the first one's label");
    Check(tpw::simclock::gAt == 62 && tpw::simclock::gPinned, "then the clock answers the second tick's label");
    tpw::simclock::BeforeTick(93, nullptr);
    Check(tpw::simclock::gAt == 93, "a null call between (a pass that draws nothing) is skipped");
    tpw::simclock::AfterTicks();
    Check(!tpw::simclock::gPinned, "after the ticks the reading is the original's");
    gPortSimTickClock = false;
}

}  // namespace

int main() {
    TestOffIsOriginal();
    TestRates();
    TestBetweenTicks();
    std::printf("sim_tick_clock: %d checks, %d failed\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
