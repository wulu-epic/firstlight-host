// TDD: the 0xC0034800 register-write family (chapter 33 close).
// Census words show the boot-pair: {630, addr, flags, value}
// immediately followed by a 0xC0053C00 WAIT_REG_MEM on the SAME
// addr with ref=1. The writer feeds the register file; the wait
// then resolves through the exact-key lookup.
#include "hle/libgnm_queue.h"
#include "hle/libgnm_regs.h"
#include "test_harness.h"

namespace {

TEST(gnm_reg_write_packet_feeds_the_file) {
    fl::hle::GnmRegsReset();
    uint32_t buf[8] = {0xC0034800u, 0x630u, 0x48e9ae00u, 0x40000001u,
                       1u, 0xC0001000u, 0, 0};
    const int n = fl::hle::ExecuteCounterPackets(buf, buf + 8);
    CHECK_EQ(n, 0);  // register write: not a counter
    uint32_t v = 0;
    CHECK(fl::hle::GnmRegRead(0x48e9ae00u, &v));
    CHECK_EQ(v, 1u);
}

TEST(gnm_reg_write_then_wait_pair_resolves) {
    fl::hle::GnmRegsReset();
    uint32_t pair[12] = {0xC0034800u, 0x630u, 0x48e9ae00u,
                         0x40000001u, 1u,
                         0xC0053C00u, 0x13u, 0x48e9ae00u, 1u, 1u, 1u,
                         0xffffffffu};
    const int n = fl::hle::ExecuteCounterPackets(pair, pair + 12);
    CHECK_EQ(n, 0);
    CHECK(fl::hle::GnmRegWaitSatisfied(0x48e9ae00u, 1u, 0xffffffffu));
}

}  // namespace