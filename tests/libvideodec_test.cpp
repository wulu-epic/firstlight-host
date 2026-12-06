// TDD for the libSceVideodec pump contracts (libvideodec): the six
// NID entry points with the guest struct shapes pinned from the movie
// decoder pump (see the header). Uses a fake VideoDecoder so the suite
// runs with or without the vendored ffmpeg.
#include <cstring>
#include <vector>

#include "hle/libvideodec.h"
#include "test_harness.h"

namespace {

// Echos a deterministic 32x32 I420 frame (red-ish Y) for every fed
// chunk; counts feeds to pin the flush contract.
class FakeStream : public fl::media::VideoDecoder {
   public:
    bool Open() override { return true; }
    bool Feed(const uint8_t* data, size_t size) override {
        if (data == nullptr && size == 0) {
            ++flushes;
            return true;
        }
        ++feeds;
        return true;
    }
    bool Next(fl::media::VideoFrame& out) override {
        if (frames <= 0) return false;
        --frames;
        out.width = 32;
        out.height = 32;
        out.planes[0] = y;
        out.planes[1] = u;
        out.planes[2] = v;
        out.strides[0] = 32;
        out.strides[1] = 16;
        out.strides[2] = 16;
        return true;
    }
    double FrameRate() const override { return 30.0; }
    void Close() override {}

    int feeds = 0;
    int flushes = 0;
    int frames = 3;
    uint8_t y[32 * 32];
    uint8_t u[16 * 16];
    uint8_t v[16 * 16];
};

FakeStream* g_last = nullptr;
fl::media::VideoDecoder* MakeFake() {
    g_last = new FakeStream();
    std::memset(g_last->y, 0x51, sizeof g_last->y);
    std::memset(g_last->u, 0x80, sizeof g_last->u);
    std::memset(g_last->v, 0x80, sizeof g_last->v);
    return g_last;
}

// Guest-struct fixture: decoder 0x18 (slot at +8), in 0x28, res 0x38,
// input {u32 size @ +0; u64 ptr @ +8}, out 0x18 (buffer at +8), info 0x70.
// L141 (live-measured, g197): the engine's AuInfo = {u32 auSize@+0,
// u64 auPtr@+8} - the pointer is a 32-bit store (guest buffers live
// below 4 GiB since the L140 direct-map move). The old read order
// (ptr@+0, size@+8) fed the decoder (0x30, 0xAB0ED901) - the g183
// NULL-deref and the parser-assert cascade.
struct GuestBox {
    uint8_t decoder[0x18] = {};
    uint8_t in[0x28] = {};
    uint8_t res[0x38] = {};
    uint8_t output[0x18] = {};
    uint8_t info[0x70] = {};
    std::vector<uint8_t> pixels;
    std::vector<uint8_t> au = {0, 0, 0, 1, 0x65};

    GuestBox() {
        pixels.assign(32 * 32 * 3 / 2, 0);
        *reinterpret_cast<uint64_t*>(output + 8) =
            reinterpret_cast<uint64_t>(pixels.data());
    }
    int32_t Decode() {
        uint8_t input[16] = {};
        *reinterpret_cast<uint32_t*>(input) =
            static_cast<uint32_t>(au.size());
        *reinterpret_cast<uint64_t*>(input + 8) =
            reinterpret_cast<uint64_t>(au.data());
        return fl::hle::VideodecDecode(
            reinterpret_cast<int64_t>(decoder), reinterpret_cast<int64_t>(input),
            reinterpret_cast<int64_t>(output), reinterpret_cast<int64_t>(info));
    }
    uint32_t gotFrame() const {
        return *reinterpret_cast<const uint32_t*>(info + 8);
    }
    uint32_t width() const { return *reinterpret_cast<const uint32_t*>(info + 0x10); }
    uint32_t height() const { return *reinterpret_cast<const uint32_t*>(info + 0x18); }
};

TEST(videodec_resource_info_answers_without_scratch) {
    fl::hle::SetVideodecDecoderFactory(&MakeFake);
    GuestBox g;
    CHECK_EQ(fl::hle::VideodecQueryResourceInfo(
                 reinterpret_cast<int64_t>(g.in), reinterpret_cast<int64_t>(g.res)),
             0);
    // +0x8 and +0x18 stay zero: the game skips its scratch allocs.
    CHECK_EQ(*reinterpret_cast<uint64_t*>(g.res + 8), 0u);
    CHECK_EQ(*reinterpret_cast<uint64_t*>(g.res + 0x18), 0u);
}

TEST(videodec_create_decode_delete_lifecycle) {
    fl::hle::SetVideodecDecoderFactory(&MakeFake);
    GuestBox g;
    CHECK_EQ(fl::hle::VideodecCreateDecoder(
                 reinterpret_cast<int64_t>(g.in), reinterpret_cast<int64_t>(g.res),
                 reinterpret_cast<int64_t>(g.decoder)),
             0);
    void* slot = *reinterpret_cast<void**>(g.decoder + 8);
    CHECK(slot != nullptr);  // our opaque lives at dec+8

    CHECK_EQ(g.Decode(), 0);
    CHECK(g.gotFrame() != 0);          // info+8 nonzero = the pump pushes on
    CHECK_EQ(g.width(), 32u);          // forwarded to the display item
    CHECK_EQ(g.height(), 32u);
    CHECK_EQ(g.pixels[0], 0x51);       // tight I420 copied to the game buffer

    CHECK_EQ(fl::hle::VideodecDeleteDecoder(reinterpret_cast<int64_t>(g.decoder)),
             0);
    CHECK_EQ(*reinterpret_cast<void**>(g.decoder + 8), nullptr);  // 0x2f6205
}

TEST(videodec_flush_drains_the_held_tail) {
    // E74: the final frames surface only through the flush path - the
    // pump's Flush call site (0x2f7e86) reads the same out/info shape.
    fl::hle::SetVideodecDecoderFactory(&MakeFake);
    GuestBox g;
    CHECK_EQ(fl::hle::VideodecCreateDecoder(
                 reinterpret_cast<int64_t>(g.in), reinterpret_cast<int64_t>(g.res),
                 reinterpret_cast<int64_t>(g.decoder)),
             0);
    int emitted = 0;
    for (int i = 0; i < 8; ++i) {
        CHECK_EQ(g.Decode(), 0);
        if (g.gotFrame()) ++emitted;
    }
    CHECK_EQ(fl::hle::VideodecFlush(reinterpret_cast<int64_t>(g.decoder),
                                    reinterpret_cast<int64_t>(g.output),
                                    reinterpret_cast<int64_t>(g.info)),
             0);
    if (g.gotFrame()) ++emitted;
    CHECK_EQ(emitted, 3);  // all three fake frames surfaced
    CHECK_EQ(g_last->flushes, 1);  // flush reached the backend exactly once
    fl::hle::VideodecDeleteDecoder(reinterpret_cast<int64_t>(g.decoder));
}

TEST(videodec_without_factory_refuses_deterministically) {
    fl::hle::SetVideodecDecoderFactory(nullptr);
    GuestBox g;
    CHECK(fl::hle::VideodecCreateDecoder(
              reinterpret_cast<int64_t>(g.in), reinterpret_cast<int64_t>(g.res),
              reinterpret_cast<int64_t>(g.decoder)) != 0);
    CHECK_EQ(*reinterpret_cast<void**>(g.decoder + 8), nullptr);
}

}  // namespace