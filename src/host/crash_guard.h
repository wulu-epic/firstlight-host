#pragma once
// Crash-report admission policy: at most one report per thread, and never
// a report inside a report.
//
// Session 28e (PROGRESS investigation 3, E34): the flboot crash filter is
// a first-chance vectored handler, and its own report path faulted while
// unwinding a dying stack. The nested fault re-entered the filter and the
// reports recurred down the stack (about 0x1600 per level) until the
// process died of a report storm instead of its real crash. This guard is
// the policy the filter enforces; it is deliberately instance-based (the
// filter owns one instance) so tests never share state.

#include <atomic>

namespace fl::host {

class CrashReportGuard {
 public:
  // True when the caller may report now (the slot transitions to
  // Reporting). False when this thread is already Reporting (nested
  // re-entry), has already Reported (once-only policy), or the slot table
  // is full (a dropped report is honest; a lost once-only state is not).
  bool TryBegin(unsigned long tid);
  // Report finished: Reporting -> Reported. Pair with every TryBegin that
  // returned true.
  void Finish(unsigned long tid);
  // Inspection helper for tests and diagnostics:
  // 0 = unknown, 1 = Reporting, 2 = Reported.
  int StateOf(unsigned long tid) const;

 private:
  static constexpr int kSlots = 64;
  struct Slot {
    std::atomic<unsigned long> tid{0};
    std::atomic<int> state{0};
  };
  Slot slots_[kSlots];
};

}  // namespace fl::host
