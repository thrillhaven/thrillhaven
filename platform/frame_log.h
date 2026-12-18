// frame_log.h: TPW_FRAME_LOG=path, an env-gated log of how evenly the pictures are shown. Off (the variable unset or empty), every
// call is one test of a cached flag; nothing is allocated, opened or written. On, each present's interval (microseconds since
// the last one) goes into a fixed buffer, one line a second goes to the file (flushed, so a run that is killed still leaves
// its seconds), and at exit the summary is appended. Free of SDL so the statistics are tested on their own.
//
// File: "second,frames,avg_fps,worst_ms" lines (CSV), then "# summary" lines. Intervals come from the clock the caller passes.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace tpw::framelog {

struct Summary {
    uint64_t frames = 0;        // intervals counted (presents less the first)
    double seconds = 0.0;       // their total
    double averageFps = 0.0;    // frames / seconds
    double medianFps = 0.0;     // 1 / median interval
    double low1Fps = 0.0;       // 1% low: 1 / the mean of the slowest 1% of intervals
    double low01Fps = 0.0;     // 0.1% low
    double maxMs = 0.0;         // the longest interval
    uint64_t overOneRefresh = 0;   // intervals longer than one refresh (a 10% allowance for the clock)
    uint64_t overTwoRefreshes = 0; // longer than two refreshes
    double refreshHz = 0.0;     // 0: not known, the two counts above are 0
};

// Mean fps of the slowest `fraction` of the intervals (at least one interval). `sorted` is ascending.
inline double LowFps(const std::vector<uint32_t>& sorted, double fraction) {
    if (sorted.empty()) return 0.0;
    size_t count = static_cast<size_t>(static_cast<double>(sorted.size()) * fraction);
    if (count < 1) count = 1;
    double total = 0.0;
    for (size_t i = sorted.size() - count; i < sorted.size(); ++i) total += static_cast<double>(sorted[i]);
    const double mean = total / static_cast<double>(count);
    return mean > 0.0 ? 1e6 / mean : 0.0;
}

// `intervalsUs`: the present intervals in microseconds, in the order they happened.
inline Summary Summarise(const std::vector<uint32_t>& intervalsUs, double refreshHz) {
    Summary s;
    s.refreshHz = refreshHz;
    s.frames = intervalsUs.size();
    if (intervalsUs.empty()) return s;
    std::vector<uint32_t> sorted = intervalsUs;
    std::sort(sorted.begin(), sorted.end());
    double total = 0.0;
    for (uint32_t us : sorted) total += static_cast<double>(us);
    s.seconds = total / 1e6;
    s.averageFps = total > 0.0 ? static_cast<double>(sorted.size()) * 1e6 / total : 0.0;
    const double middle = sorted.size() % 2 == 1 ? static_cast<double>(sorted[sorted.size() / 2])
                                                  : (static_cast<double>(sorted[sorted.size() / 2 - 1]) + static_cast<double>(sorted[sorted.size() / 2])) / 2.0;
    s.medianFps = middle > 0.0 ? 1e6 / middle : 0.0;
    s.low1Fps = LowFps(sorted, 0.01);
    s.low01Fps = LowFps(sorted, 0.001);
    s.maxMs = static_cast<double>(sorted.back()) / 1000.0;
    if (refreshHz > 0.0) {
        const double refreshUs = 1e6 / refreshHz;
        for (uint32_t us : sorted) {
            if (static_cast<double>(us) > refreshUs * 1.1) ++s.overOneRefresh;
            if (static_cast<double>(us) > refreshUs * 2.1) ++s.overTwoRefreshes;
        }
    }
    return s;
}

inline std::string SummaryText(const Summary& s) {
    char text[640];
    std::snprintf(text, sizeof text,
                  "# summary frames=%llu seconds=%.2f\n# fps average=%.2f median=%.2f low1pct=%.2f low0.1pct=%.2f\n"
                  "# max_frame_ms=%.2f refresh_hz=%.2f\n# over_one_refresh=%llu over_two_refreshes=%llu\n",
                  static_cast<unsigned long long>(s.frames), s.seconds, s.averageFps, s.medianFps, s.low1Fps, s.low01Fps, s.maxMs,
                  s.refreshHz, static_cast<unsigned long long>(s.overOneRefresh), static_cast<unsigned long long>(s.overTwoRefreshes));
    return text;
}

// Collects intervals from a clock in nanoseconds and writes the per-second lines.
class Recorder {
public:
    explicit Recorder(std::FILE* file = nullptr) : file_(file) { if (file_ != nullptr) std::fputs("second,frames,avg_fps,worst_ms\n", file_); }
    void SetRefresh(double hz) { refreshHz_ = hz; }
    // Called once for each picture shown.
    void Present(uint64_t nowNs) {
        if (last_ == 0) {
            last_ = nowNs;
            secondStart_ = nowNs;
            return;
        }
        const uint64_t us = (nowNs - last_) / 1000u;
        last_ = nowNs;
        intervals_.push_back(us > 0xffffffffu ? 0xffffffffu : static_cast<uint32_t>(us));
        ++secondFrames_;
        secondWorstUs_ = std::max<uint64_t>(secondWorstUs_, us);
        if (nowNs - secondStart_ >= 1000000000ull) {
            if (file_ != nullptr) {
                std::fprintf(file_, "%llu,%llu,%.1f,%.2f\n", static_cast<unsigned long long>(++second_), static_cast<unsigned long long>(secondFrames_),
                             static_cast<double>(secondFrames_) * 1e9 / static_cast<double>(nowNs - secondStart_),
                             static_cast<double>(secondWorstUs_) / 1000.0);
                std::fflush(file_);
            }
            secondStart_ = nowNs;
            secondFrames_ = 0;
            secondWorstUs_ = 0;
        }
    }
    Summary Finish() const { return Summarise(intervals_, refreshHz_); }
    void Close() {
        if (file_ == nullptr) return;
        std::fputs(SummaryText(Finish()).c_str(), file_);
        std::fclose(file_);
        file_ = nullptr;
    }
    ~Recorder() { Close(); }

private:
    std::FILE* file_;
    double refreshHz_ = 0.0;
    uint64_t last_ = 0, secondStart_ = 0, secondFrames_ = 0, secondWorstUs_ = 0, second_ = 0;
    std::vector<uint32_t> intervals_;
};

}  // namespace tpw::framelog
