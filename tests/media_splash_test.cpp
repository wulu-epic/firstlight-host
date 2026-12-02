#include "media/splash_player.h"

#include <cstdio>
#include <cstring>
#include <vector>

#include "test_harness.h"

namespace {

// Fake decoder: ignores the input bytes and yields `frames` solid I420
// frames (gray ramp: Y = 0x40 + index), 4x4.
class FakeDecoder : public fl::media::VideoDecoder {
   public:
    explicit FakeDecoder(int frames) : left_(frames) {}
    bool Open() override {
        opened = true;
        return true;
    }
    bool Feed(const uint8_t*, size_t n) override {
        fed += static_cast<long long>(n);
        return true;
    }
    bool Next(fl::media::VideoFrame& out) override {
        if (left_ <= 0) return false;
        std::memset(y_, 0x40 + index_, sizeof(y_));
        std::memset(u_, 128, sizeof(u_));
        std::memset(v_, 128, sizeof(v_));
        out.width = 4;
        out.height = 4;
        out.planes[0] = y_;
        out.planes[1] = u_;
        out.planes[2] = v_;
        out.strides[0] = 4;
        out.strides[1] = out.strides[2] = 2;
        --left_;
        ++index_;
        return true;
    }
    double FrameRate() const override { return 10.0; }
    void Close() override { closed = true; }

    bool opened = false;
    bool closed = false;
    long long fed = 0;

   private:
    int left_;
    int index_ = 0;
    uint8_t y_[16] = {0}, u_[4] = {0}, v_[4] = {0};
};

std::string WriteTemp(const char* name, const char* content) {
    std::string path = std::string("tmp_") + name;
    FILE* f = std::fopen(path.c_str(), "wb");
    CHECK(f != nullptr);
    std::fwrite(content, 1, std::strlen(content), f);
    std::fclose(f);
    return path;
}

}  // namespace

TEST(media_splash_presents_every_frame_with_pacing) {
    const std::string path = WriteTemp("splash_a.bsf", "fake annex-b bytes");
    FakeDecoder dec(3);
    int presents = 0;
    int lastB = -1;
    std::vector<unsigned> sleeps;
    auto res = fl::media::PlayBsfFile(
        path, dec,
        [&](const uint8_t* bgra, int w, int h, int) {
            ++presents;
            lastB = bgra[0];  // B of pixel 0
            CHECK_EQ(w, 4);
            CHECK_EQ(h, 4);
        },
        30.0, [&](unsigned ms) { sleeps.push_back(ms); });
    std::remove(path.c_str());
    CHECK(res.ok);
    CHECK_EQ(res.frames, 3);
    CHECK_EQ(presents, 3);
    CHECK(res.fed == static_cast<long long>(std::strlen("fake annex-b bytes")));
    CHECK(dec.opened);
    CHECK(dec.closed);
    // Third frame Y=0x42: BT.601 limited range gray -> B=G=R =
    // (298*(0x42-16) + 128) >> 8 = 58.
    CHECK_EQ(lastB, 58);
    // 10 fps -> 100 ms pacing requested between frames.
    CHECK(sleeps.size() == 2 || sleeps.size() == 3);
    CHECK(sleeps[0] >= 90u);
    CHECK(sleeps[0] <= 100u);
}

TEST(media_splash_missing_file_is_an_error) {
    FakeDecoder dec(1);
    auto res = fl::media::PlayBsfFile("no_such_splash.bsf", dec, nullptr);
    CHECK(!res.ok);
    CHECK(!res.error.empty());
    CHECK_EQ(res.frames, 0);
}
