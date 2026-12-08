// G6-24 / E113: the boot-diag safe reads must NEVER fault. The watchdog
// and crash diag sample SUSPENDED threads' stacks, and a stack read past
// the region end killed the whole process twice (L110 note + g6_pump9's
// SafeReadSlots death inside exception dispatch). The ReadProcessMemory
// based readers return false for unmapped/guarded addresses instead.
#include "test_harness.h"

#ifdef _WIN32
#include "safe_read.h"

#include <cstdio>
#include <vector>

namespace {

// A definitely-unmapped 64-bit VA: kernel-space hole, not committed in
// any process.
constexpr uint64_t kUnmapped = 0x0000300000000000ull;

}  // namespace

TEST(safe_read_u64_reads_mapped_memory) {
    uint64_t local = 0x1234;
    uint64_t v = 0;
    CHECK(fl::bootdiag::SafeReadU64(
        reinterpret_cast<uint64_t>(&local), &v));
    CHECK_EQ(v, 0x1234);
}

TEST(safe_read_u64_rejects_unmapped_without_faulting) {
    uint64_t v = 0xfeed;
    CHECK_FALSE(fl::bootdiag::SafeReadU64(kUnmapped, &v));
    CHECK_EQ(v, 0xfeed);  // untouched on failure
    CHECK_FALSE(fl::bootdiag::SafeReadU64(kUnmapped, nullptr));
}

TEST(safe_read_slots_reads_own_stack_window) {
    uint64_t anchor = 0x1234;
    uint64_t slots[8] = {};
    CHECK(fl::bootdiag::SafeReadSlots(
        reinterpret_cast<uint64_t>(&anchor), slots, 4));
    CHECK_EQ(slots[0], 0x1234);
}

TEST(safe_read_slots_fails_cleanly_past_region_end) {
    // Reading 4096 slots (32KB) from a stack address MUST stop at the
    // region end instead of crashing: the exact shape that killed
    // g6_pump9. The buffer must hold every slot the reader may write
    // (the reader writes out[i] before checking the next slot's
    // readability - caller-beware sizing, matching thread_dump's own
    // usage).
    uint64_t anchor = 0x1234;
    std::vector<uint64_t> slots(4096, 0);
    const uint64_t addr = reinterpret_cast<uint64_t>(&anchor);
    CHECK_FALSE(fl::bootdiag::SafeReadSlots(addr, slots.data(), 4096));
    CHECK_FALSE(fl::bootdiag::SafeReadSlots(addr, nullptr, 4));
    // Still readable afterwards (the process lives).
    CHECK(fl::bootdiag::SafeReadSlots(addr, slots.data(), 2));
}

#endif  // _WIN32
