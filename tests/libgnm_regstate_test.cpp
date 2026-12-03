// TDD: the command-processor's live register-state tracker (session 34,
// chapter 34 first vertical bit). Session 33 landed the DECODERS
// (libgnm_shblob) but noted "decoder is pre-emptive M3 input, no
// behavioral change yet" - this module closes that gap: the game's own
// state-emitter stubs now WRITE decoded shader register state into a
// small tracker that the future real command-processor + renderer will
// consume as "the current VS/PS pipeline state" per draw call.
// Fixtures = the same byte-verified live captures used in
// tests/libgnm_shblob_test.cpp and tests/libgnm_shblob_ps_test.cpp.
#include "hle/libgnm_regstate.h"
#include "hle/libgnm_shblob.h"
#include "test_harness.h"

namespace {

const uint32_t kLiveVsRegs[7] = {
    0x01eda9dc, 0x00000000, 0x002c0001, 0x00000008,
    0x00000000, 0x00000004, 0x00000000,
};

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

TEST(regstate_vs_roundtrip_survives_writes) {
    fl::hle::RegStateReset();
    fl::hle::VsStageRegs vs = {};
    CHECK(fl::hle::DecodeVsStageRegs(kLiveVsRegs, &vs));
    fl::hle::RegStateOnSetVs(vs);
    fl::hle::VsStageRegs out = {};
    CHECK(fl::hle::RegStateCurrentVs(&out));
    CHECK_EQ(out.pgm_lo, vs.pgm_lo);
    CHECK_EQ(fl::hle::VsProgramAddr(out), 0x1eda9dc00ULL);
}

TEST(regstate_ps_tracks_latest_only) {
    fl::hle::RegStateReset();
    fl::hle::PsStageRegs a = {}, b = {};
    CHECK(fl::hle::DecodePsStageRegs(kLivePs1, &a));
    CHECK(fl::hle::DecodePsStageRegs(kLivePs2, &b));
    fl::hle::RegStateOnSetPs(a);
    fl::hle::RegStateOnSetPs(b);
    fl::hle::PsStageRegs out = {};
    CHECK(fl::hle::RegStateCurrentPs(&out));
    CHECK_EQ(fl::hle::PsProgramAddr(out), 0x1eda92000ULL);
}

TEST(regstate_empty_reads_false_before_any_set) {
    fl::hle::RegStateReset();
    fl::hle::VsStageRegs vs = {};
    fl::hle::PsStageRegs ps = {};
    CHECK(!fl::hle::RegStateCurrentVs(&vs));
    CHECK(!fl::hle::RegStateCurrentPs(&ps));
}

TEST(regstate_reset_clears_accumulated_state) {
    fl::hle::RegStateReset();
    fl::hle::PsStageRegs a = {};
    CHECK(fl::hle::DecodePsStageRegs(kLivePs1, &a));
    fl::hle::RegStateOnSetPs(a);
    fl::hle::RegStateReset();
    fl::hle::PsStageRegs out = {};
    CHECK(!fl::hle::RegStateCurrentPs(&out));
}

TEST(regstate_null_out_rejected) {
    fl::hle::RegStateReset();
    fl::hle::PsStageRegs a = {};
    CHECK(fl::hle::DecodePsStageRegs(kLivePs1, &a));
    fl::hle::RegStateOnSetPs(a);
    CHECK(!fl::hle::RegStateCurrentPs(nullptr));
    CHECK(!fl::hle::RegStateCurrentVs(nullptr));
}

} // namespace

TEST(regstate_full_family_tracks_each_stage) {
    fl::hle::RegStateReset();
    // Exercise every remaining stage slot (ES/HS/LS/CS) through the
    // same round-trip path VS/PS already cover, using synthetic ABI
    // values (this game's boot apparently never reaches these stages).
    fl::hle::EsStageRegs es{}; es.pgm_lo = 0x01000000; es.pgm_hi = 0;
    fl::hle::HsStageRegs hs{}; hs.pgm_lo = 0x02000000; hs.pgm_hi = 0;
    fl::hle::LsStageRegs ls{}; ls.pgm_lo = 0x03000000; ls.pgm_hi = 0;
    fl::hle::CsStageRegs cs{}; cs.pgm_lo = 0x04000000; cs.pgm_hi = 0;
    fl::hle::RegStateOnSetEs(es);
    fl::hle::RegStateOnSetHs(hs);
    fl::hle::RegStateOnSetLs(ls);
    fl::hle::RegStateOnSetCs(cs);
    fl::hle::EsStageRegs e2={}; fl::hle::HsStageRegs h2={};
    fl::hle::LsStageRegs l2={}; fl::hle::CsStageRegs c2={};
    CHECK(fl::hle::RegStateCurrentEs(&e2));
    CHECK(fl::hle::RegStateCurrentHs(&h2));
    CHECK(fl::hle::RegStateCurrentLs(&l2));
    CHECK(fl::hle::RegStateCurrentCs(&c2));
    CHECK_EQ(fl::hle::EsProgramAddr(e2), 0x100000000ULL);
    CHECK_EQ(fl::hle::HsProgramAddr(h2), 0x200000000ULL);
    CHECK_EQ(fl::hle::LsProgramAddr(l2), 0x300000000ULL);
    CHECK_EQ(fl::hle::CsProgramAddr(c2), 0x400000000ULL);
}
