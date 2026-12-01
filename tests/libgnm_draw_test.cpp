#include "hle/libgnm_draw.h"

#include "test_harness.h"

using fl::hle::GnmDrawInitDefaultHardwareState350;
using fl::hle::kGnmPlaceholderStateDwords;

TEST(gnm_draw_init_default_state_returns_dword_count) {
    uint32_t buf[64] = {};
    const int64_t ret = GnmDrawInitDefaultHardwareState350(
        reinterpret_cast<int64_t>(buf), 64);
    CHECK_EQ(static_cast<int>(ret), static_cast<int>(kGnmPlaceholderStateDwords));
    // PM4 IT_NOP headers in the written region.
    CHECK_EQ(buf[0], 0xC0001000u);
    // Nothing written past the returned count.
    CHECK_EQ(buf[kGnmPlaceholderStateDwords], 0u);
}

TEST(gnm_draw_init_default_state_caps_to_capacity) {
    uint32_t buf[4] = {};
    const int64_t ret = GnmDrawInitDefaultHardwareState350(
        reinterpret_cast<int64_t>(buf), 4);
    CHECK_EQ(static_cast<int>(ret), 4);
    CHECK_EQ(buf[3], 0u);  // paired NOP payload
}

TEST(gnm_draw_init_default_state_rejects_bad_args) {
    CHECK_EQ(static_cast<int>(GnmDrawInitDefaultHardwareState350(0, 64)), 0);
    uint32_t buf[4] = {};
    CHECK_EQ(static_cast<int>(GnmDrawInitDefaultHardwareState350(
                 reinterpret_cast<int64_t>(buf), 0)),
             0);
}
