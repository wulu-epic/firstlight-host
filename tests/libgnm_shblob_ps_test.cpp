// TDD: GnmPsStageRegisters decoder (chapter 33 - M3 PS input).
// The fixtures below are LIVE byte-exact captures from the two
// PS blobs the game hands to the dwords=40 emitter family
// (DMS 0x11ee459b8 and 0x11ee56c3c, captured 20261203).  Both
// reconstruct to program addresses that appear VERBATIM in the
// per-frame release counter target list (0x1eda9f100 and 0x1eda92000).
#include "hle/libgnm_shblob.h"
#include "test_harness.h"

namespace {

const uint32_t kLivePs1[12] = {
    0x01eda9f1, 0x00000000, 0x002c0000, 0x00000008,
    0x00000000, 0x00000004, 0x00000002, 0x00000002,
    0x00000000, 0x00000000, 0x00000010, 0x0000000f,
};

const uint32_t kLivePs2[12] = {
    0x01eda920, 0x00000000, 0x002c0041, 0x00000018,
    0x00000000, 0x00000004, 0x00000001, 0x00000001,
    0x00000001, 0x00000000, 0x00000010, 0x0000000f,
};

TEST(shblob_ps_regs_decode_live_fixtures) {
    fl::hle::PsStageRegs r = {};
    CHECK(fl::hle::DecodePsStageRegs(kLivePs1, &r));
    CHECK_EQ(r.pgm_lo, 0x01eda9f1u);
    CHECK_EQ(r.col_format, 0x00000004u);
    CHECK_EQ(r.ps_in_control, 0x00000000u);
    CHECK(fl::hle::DecodePsStageRegs(kLivePs2, &r));
    CHECK_EQ(r.rsrc1, 0x002c0041u);
    CHECK_EQ(r.ps_in_control, 0x00000001u);
}

TEST(shblob_ps_program_addr_cross_anchors) {
    fl::hle::PsStageRegs r = {};
    CHECK(fl::hle::DecodePsStageRegs(kLivePs1, &r));
    CHECK_EQ(fl::hle::PsProgramAddr(r), 0x1eda9f100ULL);
    CHECK(fl::hle::DecodePsStageRegs(kLivePs2, &r));
    CHECK_EQ(fl::hle::PsProgramAddr(r), 0x1eda92000ULL);
}

TEST(shblob_ps_regs_null_rejected) {
    fl::hle::PsStageRegs r = {};
    CHECK(!fl::hle::DecodePsStageRegs(nullptr, &r));
    CHECK(!fl::hle::DecodePsStageRegs(kLivePs1, nullptr));
}

}  // namespace