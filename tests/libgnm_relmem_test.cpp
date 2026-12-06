// TDD for the RELEASE_MEM / WAIT_REG_MEM instant-GPU contracts
// (libgnm_queue): the chapter-33 census found both families flying
// unscanned in frame command buffers - 2047 RELEASE_MEM per run
// (one per frame) and a register-space WAIT_REG_MEM our world never
// answered. These tests pin the handler contracts.
#include <cstdint>
#include <cstring>

#include "hle/libgnm_queue.h"
#include "test_harness.h"

namespace {

TEST(gnm_release_mem_writes_the_counter_when_addr_nonzero) {
    uint64_t counter = 0;
    const uint64_t addr = reinterpret_cast<uint64_t>(&counter);
    uint32_t buf[7] = {0xC0055800u,
                       0xc58000u,
                       static_cast<uint32_t>(addr),
                       static_cast<uint32_t>(addr >> 32),
                       0x2345u,
                       0,
                       0xau};
    const int n = fl::hle::ExecuteCounterPackets(buf, buf + 7);
    CHECK_EQ(n, 1);
    CHECK_EQ(counter, 0x2345u);
    // Consumed, idempotent rescans - and the NOP PRESERVES the count
    // field (G1/g207): a later stream walk must skip the packet's true
    // length, so the header keeps count=5 and only opcode/tail reset.
    CHECK_EQ(buf[0], 0xC0051000u);
}

TEST(gnm_release_mem_event_only_is_logged_not_a_counter) {
    // addr == 0: signal-only variant (the 2047-per-run shape). The
    // contract: it does NOT fabricate a counter write, and it is
    // skipped WITHOUT being counted as executed.
    uint32_t buf[7] = {0xC0055800u, 0xc58000u, 0, 0, 0, 0, 0xau};
    const int n = fl::hle::ExecuteCounterPackets(buf, buf + 7);
    CHECK_EQ(n, 0);
}

TEST(gnm_wait_reg_mem_treated_complete_not_blocking) {
    // {header, ctrl, addr_lo, addr_hi, ref_lo, ref_hi, mask}:
    // register-space poll. The instant-GPU world completes all prior
    // work in order; the packet is logged and skipped (no counter
    // write happens, nothing is fabricated).
    uint32_t buf[7] = {0xC0053C00u, 0x13u, 0x4be84030u, 1u, 1u, 1u,
                       0xffffffffu};
    const int n = fl::hle::ExecuteCounterPackets(buf, buf + 7);
    CHECK_EQ(n, 0);
}

}  // namespace