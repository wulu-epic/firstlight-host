// Tests for the boot-advance GNM stubs (session 17). Contract pinned from
// the target's own queue-setup wrapper: MapComputeQueue's s32 return must
// be >= 0 (negative = error there) and the caller owns the out slot; the
// hardware-state init returns the number of dwords written and the caller
// advances its buffer by that amount. Both stubs must write NOTHING.
#include "hle/libgnm_boot.h"
#include "nids/import_registry.h"
#include "nids/nid_derive.h"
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

TEST(dispatch_direct_emits_compute_packet_with_balanced_padding) {
    fl::nids::Registry reg;
    fl::hle::InstallLibGnmBoot(&reg);
    using DispatchFn = int32_t(FL_SYSV_ABI*)(uint32_t*, uint32_t, uint32_t,
                                            uint32_t, uint32_t, uint32_t);
    const auto dispatch = reinterpret_cast<DispatchFn>(reg.Resolve(
        {"libSceGnmDriver", "libSceGnmDriver", fl::nids::NidValue("sceGnmDispatchDirect")}));
    CHECK(dispatch != nullptr);
    uint32_t words[10];
    for (auto& word : words) word = 0xfeedface;
    CHECK_EQ(dispatch(words, 8, 1, 1, 1, 0), -1);
    CHECK_EQ(dispatch(words, 9, 0x80000000, 1, 1, 0), -1);
    for (auto word : words) CHECK_EQ(word, 0xfeedfaceu);

    CHECK_EQ(dispatch(words, 9, 2, 3, 4, 0x19), 0);
    CHECK_EQ(words[0], 0xc0031503u);  // compute + enabled predicate
    CHECK_EQ(words[1], 2u);
    CHECK_EQ(words[2], 3u);
    CHECK_EQ(words[3], 4u);
    CHECK_EQ(words[4], 0x19u);  // ordered append fields and start bit
    CHECK_EQ(words[5], 0xc0021000u);  // three-dword NOP payload
    CHECK_EQ(words[6], 0u);
    CHECK_EQ(words[9], 0xfeedfaceu);
}

// ADR-015 boot-advance no-op (session 28e): sceGnmSubmitDone is reached
// only through the engine's indirect method dispatch (no static call
// site), with observed shape (0, workload obj, stack ctx). The trap's
// 0xFFFFFFFF read as "failure"; the no-op answer must be 0.
TEST(submit_done_is_a_zero_returning_boot_advance_stub) {
    fl::nids::Registry reg;
    fl::hle::InstallLibGnmBoot(&reg);
    using SubmitDoneFn = int32_t(FL_SYSV_ABI*)(uint64_t, void*, void*);
    auto fn = reinterpret_cast<SubmitDoneFn>(reg.Resolve(
        {"libSceGnmDriver", "libSceGnmDriver", fl::nids::NidValue("sceGnmSubmitDone")}));
    CHECK(fn != nullptr);
    CHECK_EQ(fn(0, nullptr, nullptr), 0);
}

}  // namespace
