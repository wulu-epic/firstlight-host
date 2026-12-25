// P2.8 tests: pad and video-out services through their registered stubs.
#include "hle/libpad.h"
#include "hle/libvideo_out.h"
#include "hle/pad_state.h"
#include "hle/video_out_configure.h"
#include "hle/video_out_state.h"
#include "host/pad_keyboard.h"
#include "nids/import_registry.h"
#include "nids/nid_derive.h"
#include "test_harness.h"

namespace {

template <typename T>
T As(fl::nids::StubFn f) {
    return reinterpret_cast<T>(f);
}

struct MediaFixture {
    fl::nids::Registry reg;
    MediaFixture() {
        fl::hle::InstallPad(&reg);
        fl::hle::InstallVideoOut(&reg);
        fl::hle::InstallVideoOutConfigure(&reg);
    }
    fl::nids::StubFn Fn(const char* lib, const char* n) {
        return reg.Resolve({lib, lib, fl::nids::NidValue(n)});
    }
};

using OpenFn = int32_t(FL_SYSV_ABI*)(int32_t, int32_t, int32_t, void*);
using CloseFn = int32_t(FL_SYSV_ABI*)(int32_t);
using ReadStateFn = int32_t(FL_SYSV_ABI*)(int32_t, fl::hle::GuestPadData*);
using InfoFn = int32_t(FL_SYSV_ABI*)(int32_t, fl::hle::GuestPadInformation*);
using LightFn = int32_t(FL_SYSV_ABI*)(int32_t, const fl::hle::GuestPadColor*);

}  // namespace

TEST(pad_open_read_neutral_state) {
    MediaFixture f;
    auto open = As<OpenFn>(f.Fn("libScePad", "scePadOpen"));
    auto read = As<ReadStateFn>(f.Fn("libScePad", "scePadReadState"));
    int32_t h = open(1, 0, 0, nullptr);
    CHECK(h > 0);
    fl::hle::GuestPadData data{};
    CHECK_EQ(read(h, &data), 0);
    CHECK_EQ(static_cast<int>(data.connected), 1);
    CHECK_EQ(static_cast<int>(data.connectedCount), 1);
    CHECK_EQ(static_cast<int>(data.leftStick.x), 128);  // sticks centered
    CHECK_EQ(static_cast<int>(data.rightStick.y), 128);
    CHECK_EQ(data.buttons, 0u);
    CHECK(read(h, &data) == 0 && data.timestamp == 2);  // timestamps advance
}

TEST(pad_reads_keyboard_press_release_and_focus_reset) {
    fl::hle::PadService pad;
    const int32_t handle = pad.Open(1);
    fl::hle::GuestPadData data{};
    fl::host::UpdateKeyboardPadButton(0x4000, true);
    fl::host::UpdateKeyboardPadButton(0x0040, true);
    CHECK_EQ(pad.ReadState(handle, &data), 0);
    CHECK_EQ(data.buttons, 0x4040u);
    fl::host::UpdateKeyboardPadButton(0x4000, false);
    CHECK_EQ(pad.ReadState(handle, &data), 0);
    CHECK_EQ(data.buttons, 0x0040u);
    fl::host::ResetKeyboardPad();
    CHECK_EQ(pad.ReadState(handle, &data), 0);
    CHECK_EQ(data.buttons, 0u);
}

TEST(pad_state_injection_and_outputs) {
    MediaFixture f;
    auto open = As<OpenFn>(f.Fn("libScePad", "scePadOpen"));
    auto read = As<ReadStateFn>(f.Fn("libScePad", "scePadReadState"));
    auto info = As<InfoFn>(f.Fn("libScePad", "scePadGetControllerInformation"));
    auto light = As<LightFn>(f.Fn("libScePad", "scePadSetLightBar"));
    int32_t h = open(1, 0, 0, nullptr);
    fl::hle::GuestPadData want{};
    want.buttons = 0x4000;  // CROSS
    want.leftStick = {0, 255};
    want.connected = 1;
    fl::hle::GlobalPadService().SetState(h, want);
    fl::hle::GuestPadData got{};
    CHECK_EQ(read(h, &got), 0);
    CHECK_EQ(got.buttons, 0x4000u);
    CHECK_EQ(static_cast<int>(got.leftStick.x), 0);
    fl::hle::GuestPadInformation pad_info{};
    CHECK_EQ(info(h, &pad_info), 0);
    CHECK_EQ(pad_info.connected, 1);
    CHECK_EQ(pad_info.deviceClass, 0);
    fl::hle::GuestPadColor color{10, 20, 30, 255};
    CHECK_EQ(light(h, &color), 0);
    CHECK_EQ(static_cast<int>(fl::hle::GlobalPadService().LightBar(h).r), 10);
}

TEST(pad_invalid_handle_fails_honestly) {
    MediaFixture f;
    auto read = As<ReadStateFn>(f.Fn("libScePad", "scePadReadState"));
    fl::hle::GuestPadData data{};
    CHECK(read(999, &data) != 0);
}

TEST(video_out_buffers_and_flip_status) {
    MediaFixture f;
    using VOpenFn = int32_t(FL_SYSV_ABI*)(int32_t, int32_t, int32_t, const void*);
    using RegFn = int32_t(FL_SYSV_ABI*)(int32_t, int32_t, void* const*, int32_t,
                                        const fl::hle::GuestVideoBufferAttribute*);
    using StatusFn = int32_t(FL_SYSV_ABI*)(int32_t, fl::hle::GuestFlipStatus*);
    using PendingFn = int32_t(FL_SYSV_ABI*)(int32_t);
    auto open = As<VOpenFn>(f.Fn("libSceVideoOut", "sceVideoOutOpen"));
    auto reg = As<RegFn>(f.Fn("libSceVideoOut", "sceVideoOutRegisterBuffers"));
    auto status = As<StatusFn>(f.Fn("libSceVideoOut", "sceVideoOutGetFlipStatus"));
    auto pending = As<PendingFn>(f.Fn("libSceVideoOut", "sceVideoOutIsFlipPending"));
    int32_t h = open(1, 0, 0, nullptr);
    CHECK(h > 0);
    void* buffers[2] = {reinterpret_cast<void*>(0x1000), reinterpret_cast<void*>(0x2000)};
    CHECK_EQ(reg(h, 0, buffers, 2, nullptr), 0);
    CHECK_EQ(static_cast<int>(fl::hle::GlobalVideoOutService().Buffers(h).size()), 2);
    fl::hle::GuestFlipStatus fs{};
    CHECK_EQ(status(h, &fs), 0);
    CHECK_EQ(fs.num, 0u);          // nothing has flipped yet
    CHECK_EQ(fs.currentBuffer, -1);
    CHECK_EQ(pending(h), 0);
    CHECK(status(999, &fs) != 0);  // invalid handle fails honestly
}

TEST(video_out_surface_fully_registered) {
    MediaFixture f;
    // Session 17 pinned SetBufferAttribute/ConfigureOutputMode_/ModeSetAny_/
    // GetDeviceCapabilityInfo_; session 19 pinned the color pair from its
    // four call sites. No unverified libSceVideoOut shapes remain.
    CHECK(f.Fn("libSceVideoOut", "sceVideoOutAdjustColor_") != nullptr);
    CHECK(f.Fn("libSceVideoOut", "sceVideoOutColorSettingsSetGamma_") != nullptr);
    CHECK(f.Fn("libSceVideoOut", "sceVideoOutSetBufferAttribute") != nullptr);
    CHECK(f.Fn("libSceVideoOut", "sceVideoOutModeSetAny_") != nullptr);
}

// Regression (INVESTIGATION 5, H1): the completed-flip count fed to
// sceVideoOutGetFlipStatus was dead (always 0), so the engine's frame
// loop waited `tbl[0] >= 2` forever and stalled after frame #1.  The
// instant-GPU model completes a flip at submit time.
TEST(video_out_submit_flip_advances_completed_count) {
    fl::hle::VideoOutService svc;
    void* bufs[2] = {nullptr, nullptr};
    CHECK_EQ(svc.Open(1, 0), 1);
    CHECK_EQ(svc.RegisterBuffers(1, 0, bufs, 2), 0);
    fl::hle::GuestFlipStatus st{};
    CHECK_EQ(svc.GetFlipStatus(1, &st), 0);
    CHECK_EQ(st.num, 0u);
    CHECK_EQ(st.currentBuffer, -1);
    CHECK_EQ(svc.SubmitFlip(1, 1), 0);
    CHECK_EQ(svc.GetFlipStatus(1, &st), 0);
    CHECK_EQ(st.num, 1u);
    CHECK_EQ(st.currentBuffer, 1);
    CHECK_EQ(svc.SubmitFlip(1, 0), 0);
    CHECK_EQ(svc.GetFlipStatus(1, &st), 0);
    CHECK_EQ(st.num, 2u);
    CHECK_EQ(st.currentBuffer, 0);
    // Unknown handle fails honestly (no silent success).
    CHECK_EQ(svc.SubmitFlip(99, 0), -1);
}
