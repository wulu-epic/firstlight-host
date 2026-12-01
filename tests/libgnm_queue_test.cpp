// Tests for the GNM queue-kick fence executor (libgnm_queue).
#include "hle/libgnm_queue.h"

#include <cstring>

#include "test_harness.h"

namespace {

// Builds one 7-dword fence packet at p (layout per libgnm_queue.h E67:
// d1 holds the 0x500/0x600 selector, d5:d6 the u64 value).
void WriteFence(uint32_t* p, uint64_t addr, uint32_t value, uint32_t selector) {
    p[0] = fl::hle::kPm4FenceHeader;
    p[1] = selector | 0x2F;  // selector | type (live shape: 0x62f)
    p[2] = 0x23000000;       // control
    p[3] = static_cast<uint32_t>(addr);
    p[4] = static_cast<uint32_t>(addr >> 32);
    p[5] = value;
    p[6] = 0;  // value[63:32]
}

}  // namespace

TEST(gnm_fence_executes_write_packet) {
    uint32_t counter = 0;
    uint32_t ring[16];
    std::memset(ring, 0, sizeof ring);
    WriteFence(ring, reinterpret_cast<uint64_t>(&counter), 42, 0x600);
    int n = fl::hle::ExecuteFencePackets(ring, ring + 7);
    CHECK_EQ(n, 1);
    CHECK_EQ(counter, 42u);
}

TEST(gnm_fence_stamps_consumed_packets_idempotent) {
    uint32_t counter = 0;
    uint32_t ring[16];
    std::memset(ring, 0, sizeof ring);
    WriteFence(ring, reinterpret_cast<uint64_t>(&counter), 7, 0x500);
    CHECK_EQ(fl::hle::ExecuteFencePackets(ring, ring + 7), 1);
    // A second scan must not re-execute: the header is now IT_NOP.
    CHECK_EQ(ring[0], fl::hle::kPm4NopHeader);
    counter = 99;  // prove the second scan does not overwrite it
    CHECK_EQ(fl::hle::ExecuteFencePackets(ring, ring + 7), 0);
    CHECK_EQ(counter, 99u);
}

TEST(gnm_fence_skips_garbage_and_unmapped) {
    uint32_t ring[32];
    std::memset(ring, 0x5A, sizeof ring);  // junk everywhere
    // One header-shaped dword with a BAD d1 selector: must not execute.
    ring[3] = fl::hle::kPm4FenceHeader;
    ring[3 + 1] = 0x1234;  // not 0x500/0x600 in the selector bits
    // One valid-looking packet with an unmapped (low) address: must skip.
    WriteFence(ring + 10, 0x10, 1, 0x600);
    int n = fl::hle::ExecuteFencePackets(ring, ring + 32);
    CHECK_EQ(n, 0);
}

TEST(gnm_fence_skips_misaligned_address) {
    uint32_t counter = 0;
    uint32_t ring[16];
    std::memset(ring, 0, sizeof ring);
    WriteFence(ring, reinterpret_cast<uint64_t>(&counter) + 1, 5, 0x600);
    CHECK_EQ(fl::hle::ExecuteFencePackets(ring, ring + 7), 0);
    CHECK_EQ(counter, 0u);
}

TEST(gnm_dingdong_executes_ring_fences) {
    uint32_t counter = 0;
    uint32_t ring[16];
    std::memset(ring, 0, sizeof ring);
    WriteFence(ring, reinterpret_cast<uint64_t>(&counter), 21, 0x600);
    // Fake the engine's writer: begin/end/cursor around the packet.
    uint64_t writer[4] = {reinterpret_cast<uint64_t>(ring),
                          reinterpret_cast<uint64_t>(ring + 7),
                          reinterpret_cast<uint64_t>(ring + 7), 0};
    fl::hle::SetGnmQueueWriterRuntime(reinterpret_cast<uint64_t>(writer));
    uint64_t ret = fl::hle::GnmDingDong(0, 4, 0x44, 1, 1, 0x50);
    CHECK_EQ(ret, 0u);
    CHECK_EQ(counter, 21u);
    CHECK_EQ(ring[0], fl::hle::kPm4NopHeader);
}
