// TDD: the register-state tracker's human-readable summary helper
// (session 34). Gives the live per-stage tracker (libgnm_regstate) a
// real, reusable, unit-testable way to render its collected state for
// diagnostics/logging without any game-data dependency (pure string
// formatting over already-tracked field values, matching the repo's
// small-pure-function house style - see also printf_engine.h's
// formatter pattern). No fabricated stage names appear for unset
// stages: they read as "unset", not a guessed zero page (ADR-006).
#include <string>

#include "hle/libgnm_regstate.h"
#include "hle/libgnm_shblob.h"
#include "test_harness.h"

namespace {

TEST(regstate_describe_unset_reads_unset_not_zero) {
    fl::hle::RegStateReset();
    std::string s = fl::hle::DescribeRegState();
    CHECK(s.find("VS=unset") != std::string::npos);
    CHECK(s.find("PS=unset") != std::string::npos);
    CHECK(s.find("ES=unset") != std::string::npos);
    CHECK(s.find("HS=unset") != std::string::npos);
    CHECK(s.find("LS=unset") != std::string::npos);
    CHECK(s.find("CS=unset") != std::string::npos);
}

TEST(regstate_describe_set_stage_shows_program_addr) {
    fl::hle::RegStateReset();
    fl::hle::VsStageRegs vs{};
    vs.pgm_lo = 0x01eda9dc;
    vs.pgm_hi = 0x00000000;
    fl::hle::RegStateOnSetVs(vs);
    std::string s = fl::hle::DescribeRegState();
    CHECK(s.find("VS=0x1eda9dc00") != std::string::npos);
    CHECK(s.find("PS=unset") != std::string::npos);
}

TEST(regstate_describe_covers_all_stages_in_fixed_order) {
    fl::hle::RegStateReset();
    fl::hle::VsStageRegs vs{}; vs.pgm_lo = 0x10000000; fl::hle::RegStateOnSetVs(vs);
    fl::hle::PsStageRegs ps{}; ps.pgm_lo = 0x20000000; fl::hle::RegStateOnSetPs(ps);
    fl::hle::EsStageRegs es{}; es.pgm_lo = 0x30000000; fl::hle::RegStateOnSetEs(es);
    fl::hle::HsStageRegs hs{}; hs.pgm_lo = 0x40000000; fl::hle::RegStateOnSetHs(hs);
    fl::hle::LsStageRegs ls{}; ls.pgm_lo = 0x50000000; fl::hle::RegStateOnSetLs(ls);
    fl::hle::CsStageRegs cs{}; cs.pgm_lo = 0x60000000; fl::hle::RegStateOnSetCs(cs);
    std::string s = fl::hle::DescribeRegState();
    // A stable fixed order makes diffing two boot snapshots reliable.
    CHECK(s.find("VS=") < s.find("PS="));
    CHECK(s.find("PS=") < s.find("ES="));
    CHECK(s.find("ES=") < s.find("HS="));
    CHECK(s.find("HS=") < s.find("LS="));
    CHECK(s.find("LS=") < s.find("CS="));
    CHECK(s.find("VS=0x100000000") != std::string::npos);
    CHECK(s.find("CS=0x600000000") != std::string::npos);
}

} // namespace