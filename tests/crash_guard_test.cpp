// CrashReportGuard policy tests (session 28e, investigation 3 / E34):
// the crash filter must report at most once per thread and must refuse a
// report that re-enters while the same thread is mid-report (the report
// storm that ate the real crash signature).
#include "host/crash_guard.h"

#include "test_harness.h"

namespace {
// Distinct tids per test: the guard is instance-based, but keeping tids
// disjoint makes failures readable.
constexpr unsigned long kT1 = 101;
constexpr unsigned long kT2 = 102;
constexpr unsigned long kT3 = 103;
constexpr unsigned long kT4 = 104;
constexpr unsigned long kT5 = 105;
}  // namespace

TEST(crash_guard_allows_first_report_per_thread) {
    fl::host::CrashReportGuard g;
    CHECK(g.TryBegin(kT1));
    CHECK_EQ(g.StateOf(kT1), 1);  // Reporting
    g.Finish(kT1);
    CHECK_EQ(g.StateOf(kT1), 2);  // Reported
}

TEST(crash_guard_rejects_nested_reentry) {
    fl::host::CrashReportGuard g;
    CHECK(g.TryBegin(kT2));
    CHECK_FALSE(g.TryBegin(kT2));  // a fault inside the report must not
                                   // re-enter the report path
    g.Finish(kT2);
    CHECK_EQ(g.StateOf(kT2), 2);
}

TEST(crash_guard_is_once_only_per_thread) {
    fl::host::CrashReportGuard g;
    CHECK(g.TryBegin(kT3));
    g.Finish(kT3);
    CHECK_FALSE(g.TryBegin(kT3));  // a later crash on the same thread
                                   // must not produce a second report
}

TEST(crash_guard_other_threads_report_independently) {
    fl::host::CrashReportGuard g;
    CHECK(g.TryBegin(kT4));
    CHECK(g.TryBegin(kT5));  // another thread crashing mid-report still
                             // gets its own report
    g.Finish(kT4);
    g.Finish(kT5);
    CHECK_EQ(g.StateOf(kT4), 2);
    CHECK_EQ(g.StateOf(kT5), 2);
}

TEST(crash_guard_drops_when_table_full) {
    fl::host::CrashReportGuard g;
    // 64 distinct crashed threads fill the table; the 65th is refused
    // (drop the report, never evict a once-only state).
    for (unsigned long t = 200; t < 264; ++t) {
        CHECK(g.TryBegin(t));
        g.Finish(t);
    }
    CHECK_FALSE(g.TryBegin(999));
}
