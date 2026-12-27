#include "boot_splash.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "host/present_producer.h"

#ifdef FL_HAVE_FFMPEG
#include "media/ffmpeg_decoder.h"
#include "media/splash_player.h"
#include "host/present.h"
#endif

namespace fl::boot {

bool HostSplashEnabled(bool cliFlag) {
    if (cliFlag) return true;
    const char* env = std::getenv("FL_HOST_SPLASH");
    return env != nullptr && std::strcmp(env, "1") == 0;
}

void PlayBootSplash(const std::vector<std::string>& rootLayers) {
    std::string path;
    for (const auto& root : rootLayers) {
        const std::string cand = root + "/art/movies/cutscene/splash_america.bsf";
        FILE* f = std::fopen(cand.c_str(), "rb");
        if (f) {
            std::fclose(f);
            path = cand;
            break;
        }
    }
#ifdef FL_HAVE_FFMPEG
    if (path.empty()) {
        std::fprintf(stderr, "flboot: [splash] no splash_america.bsf in game roots - skip\n");
        return;
    }
    // G12-525: name the producer while host frames are on screen, so a
    // capture from this window can never be mistaken for engine output.
    fl::host::SetPresentProducer(fl::host::PresentProducer::kHostSplash);
    std::fprintf(stderr, "flboot: [splash] playing %s\n", path.c_str());
    fl::media::FFmpegDecoder decoder;
    auto res = fl::media::PlayBsfFile(
        path, decoder,
        [](const uint8_t* bgra, int w, int h, int) {
            fl::host::PresentFrame(bgra, w, h);
        });
    if (res.ok) {
        std::fprintf(stderr,
                     "flboot: [splash] done: %d frames, %lld bytes, %.1fs\n",
                     res.frames, res.fed, res.seconds);
    } else {
        std::fprintf(stderr, "flboot: [splash] FAILED: %s\n", res.error.c_str());
    }
    fl::host::SetPresentProducer(fl::host::PresentProducer::kEngine);
#else
    std::fprintf(stderr,
                 "flboot: [splash] built without ffmpeg (vendor/ffmpeg missing) - "
                 "skip (%s)\n",
                 path.empty() ? "no asset" : path.c_str());
#endif
}

}  // namespace fl::boot
