#include "media/yuv_to_bgra.h"

#include "test_harness.h"

namespace {

// Builds a solid I420 image (w x h must be even) and converts it.
void SolidToBgra(unsigned char yy, unsigned char uu, unsigned char vv,
                 int w, int h, unsigned char* out) {
    std::vector<unsigned char> y(static_cast<size_t>(w) * h, yy);
    std::vector<unsigned char> u(static_cast<size_t>(w / 2) * (h / 2), uu);
    std::vector<unsigned char> v(static_cast<size_t>(w / 2) * (h / 2), vv);
    fl::media::I420ToBgra(y.data(), w, u.data(), w / 2, v.data(), w / 2,
                          w, h, out, w * 4);
}

}  // namespace

TEST(media_yuv_black_and_white) {
    unsigned char px[16] = {1, 2, 3, 4};
    SolidToBgra(16, 128, 128, 2, 2, px);  // limited-range black
    CHECK_EQ(px[0], 0u);   // B
    CHECK_EQ(px[1], 0u);   // G
    CHECK_EQ(px[2], 0u);   // R
    CHECK_EQ(px[3], 255u); // A
    SolidToBgra(235, 128, 128, 2, 2, px);  // limited-range white
    CHECK_EQ(px[0], 255u);
    CHECK_EQ(px[1], 255u);
    CHECK_EQ(px[2], 255u);
    CHECK_EQ(px[3], 255u);
}

TEST(media_yuv_primaries_match_bt601) {
    unsigned char px[16] = {0};
    // Canonical BT.601 limited-range primaries (8.8 fixed point).
    SolidToBgra(81, 90, 240, 2, 2, px);  // red
    CHECK_EQ(px[2], 255u);
    CHECK(px[1] <= 1u);
    CHECK(px[0] <= 1u);
    SolidToBgra(145, 54, 34, 2, 2, px);  // green
    CHECK_EQ(px[1], 255u);
    CHECK(px[2] <= 1u);
    CHECK(px[0] <= 1u);
    SolidToBgra(41, 240, 110, 2, 2, px);  // blue
    CHECK_EQ(px[0], 255u);
    CHECK(px[1] <= 1u);
    CHECK(px[2] <= 1u);
}

TEST(media_yuv_strides_are_honored) {
    // 2x2 image with padded rows: yStride=4, uStride=vStride=3, dstStride=12.
    unsigned char y[8] = {235, 235, 1, 1, 9, 9, 1, 1};  // row0 white, row1 black
    unsigned char u[6] = {128, 128, 0, 128, 128, 0};
    unsigned char v[6] = {128, 128, 0, 128, 128, 0};
    unsigned char out[24];
    std::memset(out, 7, sizeof(out));
    fl::media::I420ToBgra(y, 4, u, 3, v, 3, 2, 2, out, 12);
    // Row 0 = white in the first 8 bytes; padding untouched.
    CHECK_EQ(out[0], 255u);
    CHECK_EQ(out[1], 255u);
    CHECK_EQ(out[2], 255u);
    CHECK_EQ(out[7], 255u);  // alpha of pixel 1 (the row's 8th byte)
    CHECK_EQ(out[8], 7u);    // stride padding starts after the 2 pixels
    CHECK_EQ(out[11], 7u);   // stride padding
    // Row 1 (offset 12) = black pixels.
    CHECK_EQ(out[12], 0u);
    CHECK_EQ(out[14], 0u);
}

TEST(media_yuv_extremes_clamp) {
    unsigned char px[16] = {0};
    // Y=U=V=255: R and B exceed 255 and must clamp; G computes to 125.
    SolidToBgra(255, 255, 255, 2, 2, px);
    CHECK_EQ(px[0], 255u);  // B clamped
    CHECK_EQ(px[1], 125u);  // G = (298*239 - 100*127 - 208*127 + 128) >> 8
    CHECK_EQ(px[2], 255u);  // R clamped
    SolidToBgra(0, 0, 0, 2, 2, px);  // super-black + extreme chroma:
    CHECK_EQ(px[0], 0u);    // B clamped below zero
    CHECK_EQ(px[1], 135u);  // G = (298*(-16) - 100*(-128) - 208*(-128) + 128) >> 8
    CHECK_EQ(px[2], 0u);    // R clamped below zero
}
