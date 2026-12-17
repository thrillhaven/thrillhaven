// RateLog.h: an env-gated presentation-rate log (spike M1). TPW_RATE_LOG=path writes one text line per record
// (tab separated) to that file; unset, every call below is one test of a cached flag and changes nothing: no
// game state is read through a non-const path, written, or reordered. Header only (inline), so no build file changes.
#pragma once

#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace tpw::ratelog {

struct State {
    int enabled = -1;            // -1 not looked up yet
    std::FILE* file = nullptr;
    uint32_t pass = 0;           // park passes (GAMESYSTEM_Tick state 10) seen so far
    uint32_t presents = 0;       // SwapBuffers calls seen so far
    // counters since the pass began
    uint32_t meshCallbacks = 0;  // CMesh::Prepare calling mCallback
    uint32_t rideCallbacks = 0;  // AnimateRideCallback
    uint32_t postCull = 0;       // PostCullOperations
    uint32_t rideSetsAnimated = 0;  // AnimateRides(3) AnimateRideSet calls
    // sampling budgets, refilled each pass
    int peepBudget = 0, bumperBudget = 0, flyBudget = 0, rideBudget = 0, coasterBudget = 0;
};

inline State& S() {
    static State state;
    return state;
}

inline bool On() {
    State& s = S();
    if (s.enabled < 0) {
        const char* path = std::getenv("TPW_RATE_LOG");
        s.enabled = 0;
        if (path != nullptr && path[0] != '\0') {
            s.file = std::fopen(path, "w");
            if (s.file != nullptr) {
                static char buffer[1 << 20];
                std::setvbuf(s.file, buffer, _IOFBF, sizeof buffer);
                s.enabled = 1;
                std::atexit([] {
                    if (S().file != nullptr) std::fclose(S().file);
                    S().file = nullptr;
                });
            }
        }
    }
    return s.enabled == 1;
}

inline uint64_t NowNs() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

inline void Line(const char* format, ...) {
    State& s = S();
    if (s.file == nullptr) return;
    va_list args;
    va_start(args, format);
    std::vfprintf(s.file, format, args);
    va_end(args);
    std::fputc('\n', s.file);
}

// A present (platform SwapBuffers): its own monotonic time and the park pass it follows.
inline void Present() {
    if (!On()) return;
    State& s = S();
    ++s.presents;
    Line("V\t%u\t%llu\t%u", s.presents, static_cast<unsigned long long>(NowNs()), s.pass);
}

// Start of a park pass (GAMESYSTEM_Tick state 10, before the tick loop).
inline void BeginPass() {
    State& s = S();
    ++s.pass;
    s.meshCallbacks = s.rideCallbacks = s.postCull = s.rideSetsAnimated = 0;
    s.peepBudget = 6;
    s.bumperBudget = 6;
    s.flyBudget = 6;
    s.rideBudget = 4;
    s.coasterBudget = 2;
}

}  // namespace tpw::ratelog
