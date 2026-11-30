// Tests for the VideoOut attribute / output-mode stub family whose shapes
// are call-site-pinned (session 17): SetBufferAttribute(attr, pixelFormat,
// tiling, aspect, width, height, pitch) — 7 args with pitch on the stack —
// fills fields +4..+0x18 of the attribute and preserves +0 (the game
// pre-sets its option dword and post-owns +0x18).
#include "hle/video_out_configure.h"
#include "test_harness.h"

namespace {

TEST(set_buffer_attribute_fills_fields_and_keeps_option) {
    alignas(16) unsigned char buf[0x40];
    for (auto& b : buf) b = 0xAB;
    using Fn = int32_t(FL_SYSV_ABI*)(void*, uint32_t, uint32_t, uint32_t, uint32_t,
                                    uint32_t, uint32_t);
    Fn fn = &fl::hle::SceVideoOutSetBufferAttribute;
    // option (offset 0) pre-set by the caller, as observed at the call site.
    *reinterpret_cast<uint32_t*>(buf) = 0x20400001;
    CHECK_EQ(fn(buf, 0x80000000u, 0, 0, 1920, 1080, 1920), 0);
    CHECK_EQ(*reinterpret_cast<uint32_t*>(buf), 0x20400001u);       // +0 kept
    CHECK_EQ(*reinterpret_cast<uint32_t*>(buf + 4), 0x80000000u);   // pixelFormat
    CHECK_EQ(*reinterpret_cast<uint32_t*>(buf + 8), 0u);            // tiling
    CHECK_EQ(*reinterpret_cast<uint32_t*>(buf + 0xc), 0u);          // aspect
    CHECK_EQ(*reinterpret_cast<uint32_t*>(buf + 0x10), 1920u);      // width
    CHECK_EQ(*reinterpret_cast<uint32_t*>(buf + 0x14), 1080u);      // height
    CHECK_EQ(*reinterpret_cast<uint32_t*>(buf + 0x18), 1920u);      // pitch
    CHECK_EQ(buf[0x1c], 0xAB);  // extent stops at +0x1c
    CHECK_EQ(buf[0x30], 0xAB);
}

TEST(mode_set_any_zeroes_exactly_its_size) {
    unsigned char buf[0x30];
    for (auto& b : buf) b = 0xAB;
    using Fn = int32_t(FL_SYSV_ABI*)(void*, uint32_t);
    Fn fn = &fl::hle::SceVideoOutModeSetAny_;
    CHECK_EQ(fn(buf, 0x20), 0);
    for (int i = 0; i < 0x20; ++i) CHECK_EQ(buf[i], 0);
    CHECK_EQ(buf[0x20], 0xAB);  // extent: exactly the size argument
}

TEST(configure_output_mode_is_pure_and_returns_zero) {
    unsigned char attr[0x20];
    for (auto& b : attr) b = 0xAB;
    using Fn = int32_t(FL_SYSV_ABI*)(int32_t, int32_t, const void*, const void*,
                                    uint32_t, uint32_t);
    Fn fn = &fl::hle::SceVideoOutConfigureOutputMode_;
    CHECK_EQ(fn(1, 0, attr, nullptr, 0x20, 0x10), 0);
    for (auto b : attr) CHECK_EQ(b, 0xAB);  // in-param: nothing written
}

TEST(device_capability_info_writes_eight_bytes) {
    unsigned char buf[0x10];
    for (auto& b : buf) b = 0xAB;
    using Fn = int32_t(FL_SYSV_ABI*)(int32_t, void*, uint32_t);
    Fn fn = &fl::hle::SceVideoOutGetDeviceCapabilityInfo_;
    CHECK_EQ(fn(1, buf, 8), 0);
    // The game sign-tests byte 0: >= 0 is the normal-capability path.
    CHECK_EQ(buf[0], 0);
    CHECK_EQ(buf[7], 0);
    CHECK_EQ(buf[8], 0xAB);  // extent: exactly the size argument
}

TEST(set_gamma_fills_the_16_byte_settings_slot_only) {
    // Call-site pinned: (settings*, size=16, gamma in xmm0), paired with
    // AdjustColor_ at all four call sites; returns untested there.
    float slot[4 + 2];  // 16-byte slot + canaries
    for (auto& w : slot) w = -123.0f;
    using Fn = int32_t(FL_SYSV_ABI*)(void*, uint32_t, float);
    Fn fn = &fl::hle::SceVideoOutColorSettingsSetGamma_;
    CHECK_EQ(fn(&slot[1], 16, 0.75f), 0);
    CHECK(slot[1] == 0.75f);   // documented fill: gamma at +0
    CHECK(slot[2] == 1.0f);
    CHECK(slot[3] == 1.0f);
    CHECK(slot[4] == 1.0f);
    CHECK(slot[0] == -123.0f);  // extent: exactly `size` bytes
    CHECK(slot[5] == -123.0f);
}

TEST(set_gamma_rejects_short_size_without_writes) {
    float slot[4] = {-1.0f, -1.0f, -1.0f, -1.0f};
    using Fn = int32_t(FL_SYSV_ABI*)(void*, uint32_t, float);
    Fn fn = &fl::hle::SceVideoOutColorSettingsSetGamma_;
    CHECK(fn(slot, 8, 0.5f) != 0);
    CHECK(slot[0] == -1.0f);
    CHECK(slot[3] == -1.0f);
}

TEST(adjust_color_documents_invalid_handle_and_noop_applies) {
    // The game passes -1 before opening a handle (the observed boot
    // path) and never tests the return at any of the four call sites.
    float settings[4] = {0.5f, 1.0f, 1.0f, 1.0f};
    using Fn = int32_t(FL_SYSV_ABI*)(int32_t, const void*, uint32_t);
    Fn fn = &fl::hle::SceVideoOutAdjustColor_;
    CHECK(fn(-1, settings, 16) != 0);
    CHECK_EQ(fn(1, settings, 16), 0);  // valid handle: no-op apply
    CHECK(settings[0] == 0.5f);        // const: settings untouched
    CHECK(fn(1, settings, 8) != 0);    // short size rejected
}

}  // namespace
