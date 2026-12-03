// TDD: the remaining GNM stage-register decoders (Es/Hs/Ls/Cs)
// (session 34, second vertical bit). The session-33 VS/PS decoders
// were byte-verified against a live boot capture (see
// tests/libgnm_shblob_test.cpp / tests/libgnm_shblob_ps_test.cpp);
// THESE tests are ABI-LAYOUT contract tests pinned from the published
// Gnm reference (opengnm: sizeof(GnmEsStageRegisters)==0x10,
// GnmHsStageRegisters==0x1c, GnmLsStageRegisters==0x10,
// GnmCsStageRegisters==0x1c) - NOT cross-verified against real
// captured boot bytes. VERIFIED the same session (transient log,
// reverted before commit): a real 25s boot shows ZERO live hits across
// all four stages, so this game's splash-only boot genuinely never
// nominally exercises the tessellation / export / compute stages
// (confirmed observation, not a guess). Structure is checked here,
// not specific runtime-observed values (no fabricated stage
// attribution).
#include "hle/libgnm_shblob.h"
#include "test_harness.h"

namespace {

TEST(shblob_es_regs_shape_and_program_addr) {
    const uint32_t words[4] = {0x01abcdef, 0x00000001, 0x002c0001, 0x00000008};
    fl::hle::EsStageRegs es{};
    CHECK(fl::hle::DecodeEsStageRegs(words, &es));
    CHECK_EQ(es.pgm_lo, 0x01abcdefu);
    CHECK_EQ(es.pgm_hi, 0x00000001u);
    CHECK_EQ(es.rsrc1, 0x002c0001u);
    CHECK_EQ(es.rsrc2, 0x00000008u);
    // Program address = (pgm_hi << 32 | pgm_lo) << 8 (256B aligned).
    CHECK_EQ(fl::hle::EsProgramAddr(es), 0x101abcdef00ULL);
}

TEST(shblob_ls_regs_shape_and_program_addr) {
    const uint32_t words[4] = {0x00fedcba, 0x00000000, 0x002c0000, 0x00000018};
    fl::hle::LsStageRegs ls{};
    CHECK(fl::hle::DecodeLsStageRegs(words, &ls));
    CHECK_EQ(ls.pgm_lo, 0x00fedcbau);
    CHECK_EQ(fl::hle::LsProgramAddr(ls), 0xfedcba00ULL);
}

TEST(shblob_hs_regs_shape_and_tess_fields) {
    const uint32_t words[7] = {0x01234567, 0x00000000, 0x002c0001,
                               0x00000008, 0x00000010, 0x00000004,
                               0x00000002};
    fl::hle::HsStageRegs hs{};
    CHECK(fl::hle::DecodeHsStageRegs(words, &hs));
    CHECK_EQ(hs.vgttfparam, 0x00000010u);
    CHECK_EQ(hs.max_tess_level, 0x00000004u);
    CHECK_EQ(hs.min_tess_level, 0x00000002u);
    CHECK_EQ(fl::hle::HsProgramAddr(hs), 0x123456700ULL);
}

TEST(shblob_cs_regs_shape_and_thread_counts) {
    const uint32_t words[7] = {0x01111111, 0x00000000, 0x002c0001,
                               0x00000008, 0x00000040, 0x00000001,
                               0x00000001};
    fl::hle::CsStageRegs cs{};
    CHECK(fl::hle::DecodeCsStageRegs(words, &cs));
    CHECK_EQ(cs.num_thread_x, 0x00000040u);
    CHECK_EQ(cs.num_thread_y, 0x00000001u);
    CHECK_EQ(cs.num_thread_z, 0x00000001u);
    CHECK_EQ(fl::hle::CsProgramAddr(cs), 0x111111100ULL);
}

TEST(shblob_stage_decoders_reject_null_pointers) {
    fl::hle::EsStageRegs es{};
    fl::hle::LsStageRegs ls{};
    fl::hle::HsStageRegs hs{};
    fl::hle::CsStageRegs cs{};
    CHECK(!fl::hle::DecodeEsStageRegs(nullptr, &es));
    CHECK(!fl::hle::DecodeLsStageRegs(nullptr, &ls));
    CHECK(!fl::hle::DecodeHsStageRegs(nullptr, &hs));
    CHECK(!fl::hle::DecodeCsStageRegs(nullptr, &cs));
    const uint32_t words[7] = {0, 0, 0, 0, 0, 0, 0};
    CHECK(!fl::hle::DecodeEsStageRegs(words, nullptr));
    CHECK(!fl::hle::DecodeLsStageRegs(words, nullptr));
    CHECK(!fl::hle::DecodeHsStageRegs(words, nullptr));
    CHECK(!fl::hle::DecodeCsStageRegs(words, nullptr));
}

} // namespace