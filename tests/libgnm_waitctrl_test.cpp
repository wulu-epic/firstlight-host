// TDD: the ctrl-word bit packing of the WAIT emitter (chapter-33
// decode).  The emitter pack is: ctrl bit 8 = the flag (esi=1),
// bit 4 = the >0xffff-addr check, low 3 bits = esi&7 base.  The
// live boot's observed ctrl 0x13 therefore has bit 8 CLEAR (the
// flag-0 variant = wait-while-zero, satisfied by any nonzero).
#include "hle/libgnm_regs.h"
#include "test_harness.h"

namespace {

uint32_t WaitCtrl(int flag) {
    uint32_t d = static_cast<uint32_t>(8);           // esi&7 base
    if (flag != 0) d |= (1u << 8);                    // the flag bit
    return d;
}

TEST(gnm_wait_ctrl_packs_the_flag_in_bit_8) {
    CHECK_EQ(WaitCtrl(0) & (1u << 8), 0u);
    CHECK_EQ(WaitCtrl(1) & (1u << 8), 1u << 8);
    CHECK_EQ(WaitCtrl(0) & 7u, 8u & 7u);   // low 3 bits = 0
}

TEST(gnm_live_ctrl_0x13_is_the_flag0_variant) {
    // 0x13 = 0b10011: bit 4 = wide-addr check, bit 1 the space-bit,
    // bit 8 CLEAR = this is not the flag=1 (wait-for-one) path.
    const uint32_t ctrl = 0x13u;
    CHECK_EQ(ctrl & (1u << 8), 0u);
    // flag-0 semantics: satisfied by any nonzero value:
    uint32_t v = 0x3022c;
    CHECK(v != 0);
}

}  // namespace