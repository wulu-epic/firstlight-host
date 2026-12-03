// TDD: the GnmVsStageRegisters decoder (chapter 33 - M3 input).
// The fixture bytes below are the LIVE artifact captured from a
// real call site (dwords=29 family, DMS object 0x11ee45988);
// fields were decoded against the documented GnmVsStageRegisters
// layout AND cross-confirmed by the counter-EXEC log: the
// reconstructed program address 0x1eda9dc00 appears verbatim in
// the per-frame release target list.
#include "hle/libgnm_shblob.h"
#include "test_harness.h"

namespace {

const uint32_t kLiveVsRegs[7] = {
    0x01eda9dc, 0x00000000, 0x002c0001, 0x00000008,
    0x00000000, 0x00000004, 0x00000000,
};

TEST(shblob_vs_regs_decode_live_fixture) {
    fl::hle::VsStageRegs regs = {};
    CHECK(fl::hle::DecodeVsStageRegs(kLiveVsRegs, &regs));
    CHECK_EQ(regs.pgm_lo, 0x01eda9dcu);
    CHECK_EQ(regs.pgm_hi, 0x00000000u);
    CHECK_EQ(regs.rsrc1, 0x002c0001u);
    CHECK_EQ(regs.rsrc2, 0x00000008u);
    CHECK_EQ(regs.pos_format, 0x00000004u);
}

TEST(shblob_vs_program_addr_is_page_shifted) {
    fl::hle::VsStageRegs regs = {};
    CHECK(fl::hle::DecodeVsStageRegs(kLiveVsRegs, &regs));
    // address = (hi << 32 | lo) << 8  (256-byte alignment,
    // GNM_ALIGNMENT_SHADER_BYTES)
    CHECK_EQ(fl::hle::VsProgramAddr(regs), 0x1eda9dc00ULL);
}

TEST(shblob_vs_regs_null_rejected) {
    fl::hle::VsStageRegs regs = {};
    CHECK(!fl::hle::DecodeVsStageRegs(nullptr, &regs));
    CHECK(!fl::hle::DecodeVsStageRegs(kLiveVsRegs, nullptr));
}

}  // namespace