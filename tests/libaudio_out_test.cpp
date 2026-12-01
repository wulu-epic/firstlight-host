#include "hle/libaudio_out.h"

#include "hle/kernel_errors.h"

#include "test_harness.h"

using fl::hle::AudioOutInit;
using fl::hle::kAudioOutErrorAlreadyInit;
using fl::hle::AudioOutClose;
using fl::hle::AudioOutOpen;
using fl::hle::AudioOutOpenCount;
using fl::hle::AudioOutSetVolume;
using fl::hle::ResetAudioOutState;

TEST(audio_out_init_first_call_returns_zero) {
    ResetAudioOutState();
    CHECK_EQ(static_cast<int>(AudioOutInit()), 0);
}

TEST(audio_out_init_second_call_returns_already_init) {
    ResetAudioOutState();
    CHECK_EQ(static_cast<int>(AudioOutInit()), 0);
    CHECK_EQ(static_cast<int>(AudioOutInit()),
             static_cast<int>(kAudioOutErrorAlreadyInit));
}

TEST(audio_out_init_reset_restores_first_call) {
    ResetAudioOutState();
    CHECK_EQ(static_cast<int>(AudioOutInit()), 0);
    ResetAudioOutState();
    CHECK_EQ(static_cast<int>(AudioOutInit()), 0);
}

TEST(audio_out_open_returns_positive_increasing_handles) {
    ResetAudioOutState();
    const int64_t h1 = AudioOutOpen(1, 3, 0, 0x400, 0xbb80, 0x10003);
    const int64_t h2 = AudioOutOpen(1, 3, 0, 0x400, 0xbb80, 0x10003);
    CHECK(h1 > 0);
    CHECK(h2 > h1);
    CHECK_EQ(AudioOutOpenCount(), 2);
}

TEST(audio_out_set_volume_returns_zero) {
    ResetAudioOutState();
    const int64_t h = AudioOutOpen(1, 3, 0, 0x400, 0xbb80, 0);
    CHECK_EQ(static_cast<int>(AudioOutSetVolume(h, 0xff, 0x1234)), 0);
}

TEST(audio_out_close_accepts_issued_rejects_unknown) {
    ResetAudioOutState();
    const int64_t h = AudioOutOpen(1, 3, 0, 0x400, 0xbb80, 0);
    CHECK_EQ(static_cast<int>(AudioOutClose(h)), 0);
    CHECK_EQ(AudioOutOpenCount(), 0);
    CHECK_EQ(static_cast<int>(AudioOutClose(999)),
             static_cast<int>(fl::hle::kErrorEinval));
}
