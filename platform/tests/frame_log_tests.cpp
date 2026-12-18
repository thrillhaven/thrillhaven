// frame_log_tests.cpp: TPW_FRAME_LOG's statistics and file (platform/frame_log.h) on simulated clocks. No display.
#include "frame_log.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace fl = tpw::framelog;
static int gFailures = 0;
#define CHECK(cond, what)                                                \
    do {                                                                 \
        if (!(cond)) {                                                   \
            std::printf("FAIL: %s (%s:%d)\n", what, __FILE__, __LINE__); \
            ++gFailures;                                                 \
        }                                                                \
    } while (0)
static bool Near(double a, double b, double tolerance = 0.01) { return std::fabs(a - b) <= tolerance; }

static void TestSteady() {
    const std::vector<uint32_t> steady(900, 11111);   // 90 fps for ten seconds
    const fl::Summary s = fl::Summarise(steady, 90.0);
    CHECK(s.frames == 900, "frames");
    CHECK(Near(s.averageFps, 90.0, 0.05) && Near(s.medianFps, 90.0, 0.05), "average and median 90");
    CHECK(Near(s.low1Fps, 90.0, 0.05) && Near(s.low01Fps, 90.0, 0.05), "lows equal the rate when steady");
    CHECK(Near(s.maxMs, 11.111), "max");
    CHECK(s.overOneRefresh == 0 && s.overTwoRefreshes == 0, "no missed refreshes");
}

static void TestMissed() {
    // 90 Hz: 95 frames at one refresh, 4 at two refreshes (22.2 ms), 1 at three refreshes (33.3 ms)
    std::vector<uint32_t> v(95, 11111);
    for (int i = 0; i < 4; ++i) v.push_back(22222);
    v.push_back(33333);
    const fl::Summary s = fl::Summarise(v, 90.0);
    CHECK(s.frames == 100, "frames");
    CHECK(s.overOneRefresh == 5, "five intervals longer than one refresh");
    CHECK(s.overTwoRefreshes == 1, "one interval longer than two refreshes (the 22.2 ms ones are exactly two)");
    CHECK(Near(s.maxMs, 33.333), "max");
    CHECK(Near(s.low1Fps, 30.0, 0.05), "the slowest 1% of 100 is the single 33.3 ms: 30 fps");
    CHECK(s.low01Fps >= s.low1Fps - 0.001 && Near(s.low01Fps, 30.0, 0.05), "0.1% low is at least one interval: 30 fps");
    CHECK(Near(s.medianFps, 90.0, 0.05), "median stays 90");
    CHECK(s.averageFps < 90.0 && s.averageFps > 80.0, "average is pulled down");
    // a refresh that is not known counts nothing
    CHECK(fl::Summarise(v, 0.0).overOneRefresh == 0, "no refresh known: no counts");
    // an uneven 56: 36 ms-ish frames alternate; at 45 steady everything is even
    const std::vector<uint32_t> even45(450, 22222);
    const fl::Summary e = fl::Summarise(even45, 90.0);
    CHECK(Near(e.low1Fps, 45.0, 0.05) && e.overOneRefresh == 450 && e.overTwoRefreshes == 0, "an even 45 is one 2-refresh frame each, none longer");
}

static void TestEdges() {
    CHECK(fl::Summarise({}, 90.0).frames == 0, "empty");
    CHECK(fl::Summarise({}, 90.0).averageFps == 0.0, "empty average");
    const fl::Summary one = fl::Summarise({20000}, 90.0);
    CHECK(one.frames == 1 && Near(one.medianFps, 50.0) && Near(one.low1Fps, 50.0), "a single interval");
    const fl::Summary even = fl::Summarise({10000, 20000}, 60.0);
    CHECK(Near(even.medianFps, 1e6 / 15000.0), "median of two is their mean");
    CHECK(fl::Summarise({0, 0}, 60.0).averageFps == 0.0, "zero intervals do not divide by zero");
}

static void TestRecorderFile() {
    const std::string path = (std::filesystem::temp_directory_path() / "tpw_frame_log_test.csv").string();
    std::FILE* out = std::fopen(path.c_str(), "w");
    CHECK(out != nullptr, "the test file opens");
    {
        fl::Recorder recorder(out);
        recorder.SetRefresh(90.0);
        uint64_t now = 1000000000ull;
        recorder.Present(now);   // the first present has no interval
        for (int i = 0; i < 225; ++i) {   // 2.5 seconds at 90 fps
            now += 11111111ull;
            recorder.Present(now);
        }
        const fl::Summary s = recorder.Finish();
        CHECK(s.frames == 225, "225 intervals (the first present has none)");
        recorder.Close();
    }
    std::FILE* in = std::fopen(path.c_str(), "r");
    std::string text;
    char buffer[256];
    while (in != nullptr && std::fgets(buffer, sizeof buffer, in) != nullptr) text += buffer;
    if (in != nullptr) std::fclose(in);
    std::remove(path.c_str());
    CHECK(text.rfind("second,frames,avg_fps,worst_ms\n", 0) == 0, "CSV header first");
    CHECK(text.find("\n1,9") != std::string::npos && text.find("\n2,9") != std::string::npos, "two whole seconds of about 90 frames");
    CHECK(text.find("\n3,") == std::string::npos, "the half second is not a line");
    CHECK(text.find("# summary frames=225") != std::string::npos, "summary appended");
    CHECK(text.find("over_one_refresh=0 over_two_refreshes=0") != std::string::npos, "no misses counted");
}

int main() {
    TestSteady();
    TestMissed();
    TestEdges();
    TestRecorderFile();
    if (gFailures != 0) {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("frame_log: all passed\n");
    return 0;
}
