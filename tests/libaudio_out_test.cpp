#include "hle/libaudio_out.h"

#include "test_harness.h"

using fl::hle::AudioOutInit;
using fl::hle::kAudioOutErrorAlreadyInit;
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
