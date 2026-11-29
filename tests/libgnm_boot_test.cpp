// Tests for the boot-advance GNM stubs (session 17). Contract pinned from
// the target's own queue-setup wrapper: MapComputeQueue's s32 return must
// be >= 0 (negative = error there) and the caller owns the out slot; the
// hardware-state init returns the number of dwords written and the caller
// advances its buffer by that amount. Both stubs must write NOTHING.
#include "hle/libgnm_boot.h"
#include "test_harness.h"

namespace {

TEST(map_compute_queue_succeeds_and_writes_nothing) {
    unsigned char ring[0x20], outSlot[0x20];
    for (auto& b : ring) b = 0xAB;
    for (auto& b : outSlot) b = 0xAB;
    using Fn = int32_t(FL_SYSV_ABI*)(uint32_t, uint32_t, void*, uint32_t, void*);
    Fn fn = &fl::hle::SceGnmMapComputeQueue;
    const int32_t r = fn(0, 0, ring, 0x2000, outSlot);
    CHECK(r >= 0);  // the caller's js-error check must not fire
    for (auto b : ring) CHECK_EQ(b, 0xAB);
    for (auto b : outSlot) CHECK_EQ(b, 0xAB);  // caller zeroes its slot itself
}

TEST(dispatch_init_default_hardware_state_writes_zero_words) {
    unsigned char buf[0x40];
    for (auto& b : buf) b = 0xAB;
    using Fn = uint32_t(FL_SYSV_ABI*)(void*, uint32_t);
    Fn fn = &fl::hle::SceGnmDispatchInitDefaultHardwareState;
    CHECK_EQ(fn(buf, 0x10000), 0u);  // nothing written -> caller does not advance
    for (auto b : buf) CHECK_EQ(b, 0xAB);
}

}  // namespace
