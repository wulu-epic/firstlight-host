// TDD for the PM4 unknown-family census (libgnm_pm4_census): the
// instant-GPU silently skipped every packet family it did not know;
// ADR-006 forbids silent holes, so the scanner now records each
// unhandled type-3 header and this test pins the contract.
#include <cstring>

#include "hle/libgnm_pm4_census.h"
#include "test_harness.h"

namespace {

TEST(pm4_census_counts_unknown_type3_families) {
    fl::hle::Pm4CensusReset();
    fl::hle::Pm4CensusRecord(0xC0055800u);
    fl::hle::Pm4CensusRecord(0xC0055800u);
    fl::hle::Pm4CensusRecord(0xC0041000u);
    uint32_t headers[8] = {};
    uint32_t counts[8] = {};
    const int n = fl::hle::Pm4CensusRead(headers, counts, 8);
    CHECK_EQ(n, 2);
    CHECK_EQ(headers[0], 0xC0055800u);
    CHECK_EQ(counts[0], 2u);
    CHECK_EQ(headers[1], 0xC0041000u);
    CHECK_EQ(counts[1], 1u);
}

TEST(pm4_census_first_sight_is_flagged) {
    fl::hle::Pm4CensusReset();
    CHECK(fl::hle::Pm4CensusRecord(0xC0055800u));   // first sight: log it
    CHECK(!fl::hle::Pm4CensusRecord(0xC0055800u)); // repeat: count only
}

TEST(pm4_census_ignores_non_type3_and_nop) {
    fl::hle::Pm4CensusReset();
    CHECK(!fl::hle::Pm4CensusRecord(0x00001234u));  // not a type-3 header
    CHECK(!fl::hle::Pm4CensusRecord(0xC0001000u));  // NOP: exempt by design
    CHECK_EQ(fl::hle::Pm4CensusRead(nullptr, nullptr, 0), 0);
}

TEST(pm4_census_caps_and_resets) {
    fl::hle::Pm4CensusReset();
    for (uint32_t i = 0; i < 24; ++i) {
        fl::hle::Pm4CensusRecord(0xC0070000u + i);  // 24 distinct families
    }
    uint32_t headers[4] = {};
    uint32_t counts[4] = {};
    // The reader reports at most maxOut entries; the census keeps
    // counting the ones it accepted, and Reset clears everything.
    CHECK_EQ(fl::hle::Pm4CensusRead(headers, counts, 4), 4);
    fl::hle::Pm4CensusReset();
    CHECK_EQ(fl::hle::Pm4CensusRead(nullptr, nullptr, 0), 0);
}

}  // namespace