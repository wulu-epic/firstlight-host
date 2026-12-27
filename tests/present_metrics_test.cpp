// G12-526: rolling frame-rate meter for the present-window title. The
// title already names the producer and backend (G12-525); it now also
// carries live fps / frame ms so a capture or a screenshot review can
// see the loop's health without parsing log files.
#include "host/present_metrics.h"
#include "test_harness.h"

#include <cmath>

TEST(fps_meter_reports_zero_before_two_frames) {
    fl::host::FpsMeter m;
    m.Tick(1000);
    const auto a = m.Snapshot(1000);
    CHECK(a.fps == 0.0);
    CHECK(a.avgMs == 0.0);
    // A single interval is already a (noisy) rate: 32 ms -> ~31 fps.
    m.Tick(1032);
    const auto b = m.Snapshot(1032);
    CHECK(std::fabs(b.fps - 31.25) < 0.01);
    CHECK(std::fabs(b.avgMs - 32.0) < 0.01);
}

TEST(fps_meter_measures_a_steady_60hz_loop) {
    fl::host::FpsMeter m;
    for (int i = 0; i < 240; ++i) m.Tick(1000 + static_cast<uint64_t>(i) * 17);
    const auto r = m.Snapshot(1000 + 239 * 17);
    CHECK(std::fabs(r.fps - 58.8) < 2.0);
    CHECK(std::fabs(r.avgMs - 17.0) < 1.0);
}

TEST(fps_meter_window_falls_behind_after_a_stall) {
    fl::host::FpsMeter m;
    for (int i = 0; i < 120; ++i) m.Tick(1000 + static_cast<uint64_t>(i) * 17);
    // A long stall: the window empties and the meter reads zero, not a
    // stale 60 fps stretched across the gap.
    const auto r = m.Snapshot(1000 + 119 * 17 + 5000);
    CHECK(r.fps == 0.0);
    CHECK(r.avgMs == 0.0);
}

TEST(fps_meter_recovers_after_the_stall) {
    fl::host::FpsMeter m;
    for (int i = 0; i < 120; ++i) m.Tick(1000 + static_cast<uint64_t>(i) * 17);
    for (int i = 0; i < 60; ++i)
        m.Tick(1000 + 119 * 17 + 5000 + static_cast<uint64_t>(i) * 17);
    const auto r = m.Snapshot(1000 + 119 * 17 + 5000 + 59 * 17);
    CHECK(std::fabs(r.fps - 58.8) < 3.0);
}
