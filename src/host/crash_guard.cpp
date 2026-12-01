#include "host/crash_guard.h"

namespace fl::host {
namespace {
constexpr int kReporting = 1;
constexpr int kReported = 2;
}  // namespace

bool CrashReportGuard::TryBegin(unsigned long tid) {
    // 1) This thread already has a slot: nested re-entry (state Reporting)
    //    or a second report (state Reported) is refused. A claimed slot
    //    with state 0 can only be observed from a fault that interrupted
    //    the claim itself - by the same thread - so it is refused too: the
    //    claim IS the report starting.
    for (auto& s : slots_) {
        if (s.tid.load(std::memory_order_acquire) == tid) {
            return false;
        }
    }
    // 2) Claim a free slot. The CAS on tid is the admission decision:
    //    whoever wins it owns the report.
    for (auto& s : slots_) {
        unsigned long expected = 0;
        if (s.tid.compare_exchange_strong(expected, tid,
                                          std::memory_order_acq_rel)) {
            s.state.store(kReporting, std::memory_order_release);
            return true;
        }
    }
    return false;  // table full: drop the report, never evict
}

void CrashReportGuard::Finish(unsigned long tid) {
    for (auto& s : slots_) {
        if (s.tid.load(std::memory_order_acquire) == tid) {
            s.state.store(kReported, std::memory_order_release);
            return;
        }
    }
}

int CrashReportGuard::StateOf(unsigned long tid) const {
    for (const auto& s : slots_) {
        if (s.tid.load(std::memory_order_acquire) == tid) {
            return s.state.load(std::memory_order_acquire);
        }
    }
    return 0;
}

}  // namespace fl::host
