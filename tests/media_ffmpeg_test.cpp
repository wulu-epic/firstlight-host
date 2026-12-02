// Real-decode integration test (compiled only when the vendored LGPL
// ffmpeg is present - FL_HAVE_FFMPEG; the fixture is synthetic x264 output
// from tests/fixtures/make_media_fixture.py, no game data).
#ifdef FL_HAVE_FFMPEG

#include <cstdio>
#include <vector>

#include "media/ffmpeg_decoder.h"
#include "media/splash_player.h"
#include "test_harness.h"

namespace {

std::vector<uint8_t> ReadAll(const char* path) {
    std::vector<uint8_t> out;
    FILE* f = std::fopen(path, "rb");
    if (!f) return out;
    std::fseek(f, 0, SEEK_END);
    long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    out.resize(static_cast<size_t>(n < 0 ? 0 : n));
    if (n > 0) CHECK(std::fread(out.data(), 1, out.size(), f) == out.size());
    std::fclose(f);
    return out;
}

}  // namespace

TEST(media_ffmpeg_decodes_synthetic_h264) {
    auto es = ReadAll("tests/fixtures/tiny_splash.h264");
    if (es.empty()) es = ReadAll("../tests/fixtures/tiny_splash.h264");
    CHECK(!es.empty());
    fl::media::FFmpegDecoder dec;
    CHECK(dec.Open());
    CHECK(dec.Feed(es.data(), es.size()));
    CHECK(dec.Feed(nullptr, 0));  // end-of-stream flush
    fl::media::VideoFrame frame;
    int frames = 0;
    bool firstIsRed = false;
    while (dec.Next(frame)) {
        ++frames;
        CHECK_EQ(frame.width, 32);
        CHECK_EQ(frame.height, 32);
        if (frames == 1) {
            // Synthetic fixture: frame 0 is pure red (BT.601 limited).
            // Y(0,0)=81 U=90 V=240 -> R high, G/B near 0 after conversion.
            const uint8_t* y = frame.planes[0];
            const uint8_t* u = frame.planes[1];
            const uint8_t* v = frame.planes[2];
            firstIsRed = (y[0] > 60 && y[0] < 100) && (u[0] > 70 && u[0] < 110) &&
                         (v[0] > 220);
        }
    }
    CHECK_EQ(frames, 3);
    CHECK(firstIsRed);
    dec.Close();
}

TEST(media_ffmpeg_paced_playback_presents_all_frames) {
    auto es = ReadAll("tests/fixtures/tiny_splash.h264");
    if (es.empty()) es = ReadAll("../tests/fixtures/tiny_splash.h264");
    CHECK(!es.empty());
    const std::string path = "tmp_ffmpeg_splash.h264";
    FILE* f = std::fopen(path.c_str(), "wb");
    CHECK(f != nullptr);
    std::fwrite(es.data(), 1, es.size(), f);
    std::fclose(f);

    fl::media::FFmpegDecoder dec;
    int presents = 0;
    int w = 0;
    auto res = fl::media::PlayBsfFile(
        path, dec,
        [&](const uint8_t*, int fw, int fh, int) {
            ++presents;
            w = fw;
            CHECK_EQ(fh, 32);
        },
        30.0, [](unsigned) {});
    std::remove(path.c_str());
    CHECK(res.ok);
    CHECK_EQ(res.frames, 3);
    CHECK_EQ(presents, 3);
    CHECK_EQ(w, 32);
    CHECK(res.fed == static_cast<long long>(es.size()));
}

#endif  // FL_HAVE_FFMPEG
