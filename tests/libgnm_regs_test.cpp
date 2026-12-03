// TDD for libgnm_regs (the Phase-3 register-file miniature): the
// census mapped the SET_x_REG burst contract ({base, values...}) and
// the WAIT_REG_MEM address space; the two key spaces do NOT share
// values in any observed sample (chapter-33, L20 warning) - so the
// WAIT lookup is EXACT-KEY only and never fabricated. Gate-ready:
// the day the register-window mapping pins, the crossing ships too.
#include "hle/libgnm_regs.h"
#include "hle/libgnm_queue.h"
#include "test_harness.h"

namespace {

TEST(gnm_regs_set_and_read_roundtrip) {
    fl::hle::GnmRegsReset();
    fl::hle::GnmRegWrite(0x318, 0x16bd700u);
    uint32_t v = 0;
    CHECK(fl::hle::GnmRegRead(0x318, &v));
    CHECK_EQ(v, 0x16bd700u);
    CHECK(!fl::hle::GnmRegRead(0x319, &v));  // unknown key: nothing invented
}

TEST(gnm_set_config_reg_burst_feeds_the_regfile) {
    fl::hle::GnmRegsReset();
    // 0xC0046900 = SET_x_REG with count 4: {base=0xB4, 3 values} + pad.
    uint32_t buf[8] = {0xC0046900u, 0xB4u, 0x111u, 0x222u, 0x333u,
                       0xC0001000u, 0, 0};
    const int n = fl::hle::ExecuteCounterPackets(buf, buf + 8);
    CHECK_EQ(n, 0);  // no counters written; registers only
    uint32_t v = 0;
    CHECK(fl::hle::GnmRegRead(0xB4, &v));
    CHECK_EQ(v, 0x111u);
    CHECK(fl::hle::GnmRegRead(0xB6, &v));
    CHECK_EQ(v, 0x333u);
}

TEST(gnm_wait_reg_mem_resolves_only_on_exact_key) {
    fl::hle::GnmRegsReset();
    // The WAIT's register-space key (see census L15 samples).
    uint32_t wait[7] = {0xC0053C00u, 0x13u, 0x4be84030u, 1u,
                        1u, 1u, 0xffffffffu};
    (void)fl::hle::ExecuteCounterPackets(wait, wait + 7);
    // A SET occupying the SAME key satisfies it; an unrelated key
    // must not (no fabricated crossing between the two spaces).
    fl::hle::GnmRegWrite(0x4be84030u, 1u);
    CHECK(fl::hle::GnmRegWaitSatisfied(0x4be84030u, 1u, 0xffffffffu));
    fl::hle::GnmRegWrite(0x1234u, 1u);
    CHECK(!fl::hle::GnmRegWaitSatisfied(0x4be84030u, 2u, 0xffffffffu));
}

}  // namespace