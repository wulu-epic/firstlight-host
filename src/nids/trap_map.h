#pragma once
// Trap map: per-import placeholder stubs that identify the called import
// (module/library/NID) and its register arguments, then return a
// documented generic failure. Used by the dev-only smoke (tools/flboot)
// to collect CALL-SITE EVIDENCE for imports whose signatures or shapes
// are unverified (ADR-006): the log shows the real arguments, which pin
// the ABI.
#include <cstddef>
#include <cstdint>

#include "nids/import_registry.h"

namespace fl::nids {

class TrapMap {
  public:
    static constexpr size_t kCapacity = 1024;

    // Assigns (or reuses) a trap for the key and returns its stub. The
    // returned function is safe under ANY SysV signature: it reads the
    // caller's six register arguments as parameters and logs them.
    StubFn Assign(const ImportKey& key);

    size_t Count() const { return used_; }

    // One log line per assigned trap: identity + call count (args are
    // logged live as calls arrive).
    void LogAll() const;

  private:
    struct Context {
        ImportKey key;
        uint64_t count = 0;
    };
    Context contexts_[kCapacity];
    size_t used_ = 0;

  public:
    // Internal: called from the generated trap stubs. `ret` is the guest
    // return address (the exact call site); `xa`/`xb` are the caller's first
    // two FP registers (raw bits) - FP arguments live there, invisible to
    // the integer capture. 0 for either means "not captured" (MSVC).
    static uint64_t Record(uint64_t id, uint64_t ret, uint64_t xa, uint64_t xb,
                           uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,
                           uint64_t a5, uint64_t a6);

    // Optional pre-record hook (module name of the trapping import),
    // called on the guest thread before the trap is logged.  The GNM
    // queue installs one to process pending fence packets continuously
    // (ADR-019): the engine emits fences between kicks and waits on
    // them before the next kick, so kick-time-only execution deadlocks.
    using PreRecordHook = void (*)(const char* module);
    static void SetPreRecordHook(PreRecordHook hook);
    static PreRecordHook preRecordHook_;
    // G7-50: a second slot so the boot harness can observe libc traps
    // (the death window's EH-trap precursors) without displacing the
    // GnmDriver pump hook.
    static void SetPostRecordHook(PreRecordHook hook);
    static PreRecordHook postRecordHook_;
    static TrapMap* live_;  // the map receiving Record() calls
};

}  // namespace fl::nids
