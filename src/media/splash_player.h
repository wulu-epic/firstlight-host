#pragma once
// Plays one .bsf movie (raw Annex-B H.264) through a VideoDecoder and
// presents every decoded frame via the ADR-017 seam.  The decoder,
// presenter and clock are injectable so the player's sequencing and pacing
// are unit-testable without ffmpeg or a window.
#include <cstdint>
#include <functional>
#include <string>

#include "media/video_decoder.h"

namespace fl::media {

// present(bgra, width, height, strideBytes) - called once per frame.
using FramePresentFn =
    std::function<void(const uint8_t*, int, int, int)>;
// sleepMs(ms) - pacing between frames.
using SleepFn = std::function<void(unsigned)>;

struct SplashResult {
    bool ok = false;
    int frames = 0;       // frames presented
    long long fed = 0;    // bytes read from the file
    double seconds = 0.0; // playback duration at the used frame rate
    std::string error;
};

// Reads path in 1 MiB chunks, feeds the decoder, converts each I420 frame
// to BGRA and presents it, pacing at decoder.FrameRate() (fallbackFps when
// the stream carries no timing).  playAllFrames=false caps the playback at
// maxFrames frames (tooling: quick checks).
SplashResult PlayBsfFile(const std::string& path,
                         VideoDecoder& decoder,
                         const FramePresentFn& present,
                         double fallbackFps = 30.0,
                         const SleepFn& sleepMs = SleepFn());

}  // namespace fl::media
