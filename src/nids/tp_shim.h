#pragma once
// Guest-call shim: preserves the guest thread pointer across HLE calls.
//
// Windows destroys a wrfsbase-set FS.base when a thread goes through a
// waitable transition (Sleep/NtDelayExecution proven in tests; APC and
// user-callback returns behave the same), and HLE stubs wait (sleep,
// mutexes, IO). The shim reads FS.base on entry, calls the real stub,
// then re-establishes the value before returning to the guest. It is
// signature-transparent: only the stack and r11 (SysV scratch) are
// touched, so integer/FP arguments and returns pass through unchanged.
#include "nids/import_registry.h"

namespace fl::nids {

class TpShimPool {
public:
    // Returns an executable shim wrapping `target` (identity when the
    // host lacks FS-base control - the capability gate is shared with
    // host/tp.h). The pool keeps the code alive for the process lifetime.
    static StubFn Wrap(StubFn target);
};

}  // namespace fl::nids
