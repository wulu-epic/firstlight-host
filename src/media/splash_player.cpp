#include "media/splash_player.h"

#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>

#include "media/yuv_to_bgra.h"

namespace fl::media {
namespace {

constexpr size_t kReadChunk = 1u << 20;  // 1 MiB feed chunks

void DefaultSleep(unsigned ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

}  // namespace

SplashResult PlayBsfFile(const std::string& path,
                         VideoDecoder& decoder,
                         const FramePresentFn& present,
                         double fallbackFps,
                         const SleepFn& sleepMs) {
    SplashResult res;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        res.error = "cannot open " + path;
        return res;
    }
    const SleepFn sleepFn = sleepMs ? sleepMs : SleepFn(DefaultSleep);
    const double fps = decoder.FrameRate() > 1.0 ? decoder.FrameRate() : fallbackFps;
    const unsigned frameMs = fps > 1.0 ? static_cast<unsigned>(1000.0 / fps) : 33;

    if (!decoder.Open()) {
        std::fclose(f);
        res.error = "decoder open failed";
        return res;
    }

    std::vector<uint8_t> buf(kReadChunk);
    std::vector<uint8_t> bgra;
    VideoFrame frame;
    auto nextFrameAt = std::chrono::steady_clock::now();

    auto drainFrames = [&]() {
        while (decoder.Next(frame)) {
            const size_t need = static_cast<size_t>(frame.width) * frame.height * 4;
            if (frame.width <= 0 || frame.height <= 0 || !frame.planes[0]) continue;
            bgra.resize(need);
            I420ToBgra(frame.planes[0], frame.strides[0],
                       frame.planes[1], frame.strides[1],
                       frame.planes[2], frame.strides[2],
                       frame.width, frame.height,
                       bgra.data(), frame.width * 4);
            if (present) present(bgra.data(), frame.width, frame.height, frame.width * 4);
            ++res.frames;
            // Pace at the frame rate; a present that keeps up never backs up.
            nextFrameAt += std::chrono::milliseconds(frameMs);
            auto now = std::chrono::steady_clock::now();
            if (nextFrameAt > now) {
                const auto late = std::chrono::duration_cast<std::chrono::milliseconds>(
                                      nextFrameAt - now)
                                      .count();
                if (late > 0) sleepFn(static_cast<unsigned>(late));
            } else {
                nextFrameAt = now;
            }
        }
    };

    for (;;) {
        const size_t got = std::fread(buf.data(), 1, buf.size(), f);
        if (got == 0) break;
        res.fed += static_cast<long long>(got);
        if (!decoder.Feed(buf.data(), got)) {
            res.error = "decoder rejected input";
            std::fclose(f);
            decoder.Close();
            return res;
        }
        drainFrames();
    }
    decoder.Feed(nullptr, 0);  // end-of-stream flush (seam contract)
    drainFrames();
    std::fclose(f);
    decoder.Close();
    res.ok = true;
    res.seconds = frameMs > 0 ? res.frames * (frameMs / 1000.0) : 0.0;
    return res;
}

}  // namespace fl::media
