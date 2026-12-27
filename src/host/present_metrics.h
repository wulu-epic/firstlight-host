// G12-526: rolling frame-rate meter for the ADR-017 present-window
// title. Pure and deterministic - the unit suite owns the window/stall
// semantics; present.cpp only feeds timestamps and formats the string.
#pragma once

#include <cstdint>

namespace fl::host {

class FpsMeter {
public:
    // One call per presented frame; |nowMs| is any monotonic
    // millisecond clock.
    void Tick(uint64_t nowMs) {
        buf_[head_] = nowMs;
        head_ = (head_ + 1) % kSamples;
        if (size_ < kSamples) ++size_;
    }

    struct Metrics {
        double fps = 0.0;    // frames per second over the recent window
        double avgMs = 0.0;  // mean frame interval in the window
    };

    // Rate over the frames that landed within the last kWindowMs of
    // |nowMs| (the ring may hold older samples; they age out here).
    // Fewer than two in-window frames reports {0, 0}.
    Metrics Snapshot(uint64_t nowMs) const {
        uint64_t oldest = 0, newest = 0;
        unsigned inWindow = 0;
        for (unsigned i = 0; i < size_; ++i) {
            const uint64_t t = buf_[i];
            if (nowMs < t || nowMs - t > kWindowMs) continue;
            if (inWindow == 0 || t < oldest) oldest = t;
            if (inWindow == 0 || t > newest) newest = t;
            ++inWindow;
        }
        if (inWindow < 2) return {};
        const double span = static_cast<double>(newest - oldest);
        if (span <= 0.0) return {};
        Metrics m;
        m.fps = static_cast<double>(inWindow - 1) * 1000.0 / span;
        m.avgMs = span / static_cast<double>(inWindow - 1);
        return m;
    }

private:
    // Large enough for >1 s at 240 fps, small enough to scan per
    // title update (~1/s).
    static constexpr unsigned kSamples = 256;
    static constexpr uint64_t kWindowMs = 1000;
    uint64_t buf_[kSamples] = {};
    unsigned head_ = 0;
    unsigned size_ = 0;
};

}  // namespace fl::host
