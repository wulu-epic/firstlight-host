#include "hle/libfios2.h"

#include <cstdint>

#include "base/log.h"
#include "base/sysv.h"
#include "hle/fios2_core.h"
#include "hle/fios2_completion.h"
#include "hle/fios2_handles.h"
#include "hle/fios2_types.h"
#include "nids/import_registry.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

int32_t FL_SYSV_ABI SceFiosInitialize(const void* params) {
    FL_LOG("fios2: initialize (params=%p)", params);
    return Fios2Init(params);
}

void FL_SYSV_ABI SceFiosTerminate() { Fios2Terminate(); }

uint64_t FL_SYSV_ABI SceFiosTimeGetCurrent() {
    // ADR-014 revision: the per-tick clock entry is a completion-delivery
    // point - queued fios2 completions land between the engine's ticks.
    Fios2PumpCompletions();
    return Fios2TimeGetCurrent();
}

uint64_t FL_SYSV_ABI SceFiosTimeIntervalFromNanoseconds(uint64_t ns) {
    return Fios2TimeIntervalFromNs(ns);
}

int32_t FL_SYSV_ABI SceFiosFHOpen(const void* attr, Fios2Fh* outFh, const char* path,
                                  const void* params) {
    Fios2PumpCompletions();  // deferred-completion delivery point (ADR-014 rev)
    FL_LOG("fios2: open '%s'", path != nullptr ? path : "(null)");
    return Fios2SubmitOpen(attr, outFh, path, params);
}

int32_t FL_SYSV_ABI SceFiosFHOpenSync(const void* attr, Fios2Fh* outFh, const char* path,
                                      const void* params) {
    FL_LOG("fios2: openSync '%s'", path != nullptr ? path : "(null)");
    return Fios2FHOpenSync(attr, outFh, path, params);
}

int32_t FL_SYSV_ABI SceFiosFHReadSync(const void* attr, Fios2Fh fh, void* buf, int32_t size) {
    Fios2PumpCompletions();  // deferred-completion delivery point (ADR-014 rev)
    FL_LOG("fios2: readSync fh=%u size=%d", (unsigned)fh, (int)size);
    return Fios2FHReadSync(attr, fh, buf, size);
}

int32_t FL_SYSV_ABI SceFiosFHWriteSync(const void* attr, Fios2Fh fh, const void* buf,
                                       int32_t size) {
    return Fios2FHWriteSync(attr, fh, buf, size);
}

int64_t FL_SYSV_ABI SceFiosFHSeek(Fios2Fh fh, int64_t offset,
                                  int32_t whence) {
    return Fios2FHSeek(fh, offset, whence);
}

int64_t FL_SYSV_ABI SceFiosFHTell(Fios2Fh fh) { return Fios2FHTell(fh); }

int64_t FL_SYSV_ABI SceFiosFHGetSize(Fios2Fh fh) {
    return Fios2FHGetSize(fh);
}

int32_t FL_SYSV_ABI SceFiosFHClose(const void* attr, Fios2Fh fh) {
    Fios2PumpCompletions();  // deferred-completion delivery point (ADR-014 rev)
    return Fios2SubmitClose(attr, fh);
}

Fios2Op FL_SYSV_ABI SceFiosFHPread(const void* attr, Fios2Fh fh, void* buf,
                                   int32_t size, int64_t offset) {
    Fios2PumpCompletions();  // deferred-completion delivery point (ADR-014 rev)
    FL_LOG("fios2: pread fh=%u size=%d off=%lld", (unsigned)fh, (int)size,
           (long long)offset);
    return Fios2SubmitPread(attr, fh, buf, size, offset);
}

int32_t FL_SYSV_ABI SceFiosFHCloseSync(const void* attr, Fios2Fh fh) {
    return Fios2FHCloseSync(attr, fh);
}

int32_t FL_SYSV_ABI SceFiosOpWait(Fios2Op op) {
    // The natural completion-delivery point: the game waits here, so any
    // queued completion for this op lands before we answer (ADR-014 rev).
    Fios2PumpCompletions();
    return Fios2OpWait(op);
}

int32_t FL_SYSV_ABI SceFiosOpDelete(Fios2Op op) { return Fios2OpDelete(op); }

int64_t FL_SYSV_ABI SceFiosOpGetActualCount(Fios2Op op) { return Fios2OpGetActualCount(op); }

int32_t FL_SYSV_ABI SceFiosOpCancel(Fios2Op op) { return Fios2OpCancel(op); }

// IO filters: the boot installs the psarc dearchiver filter. Our host FS
// resolves plain paths only; the filter layer is recorded as ids and the
// archive path (sceFiosArchiveMount) stays unregistered until call-site
// evidence pins its shapes (ADR-006).
int32_t g_nextFilter = 1;

int32_t FL_SYSV_ABI SceFiosIOFilterAdd(void* outFilter, void* callback, void* context,
                                       int32_t priority) {
    (void)callback;
    (void)context;
    (void)priority;
    const int32_t id = g_nextFilter++;
    if (outFilter != nullptr) *static_cast<int32_t*>(outFilter) = id;
    FL_LOG("fios2: ioFilterAdd -> %d", id);
    return id;
}

int32_t FL_SYSV_ABI SceFiosIOFilterRemove(int32_t filter) {
    (void)filter;
    return 0;
}

}  // namespace

void InstallLibFios2(fl::nids::Registry* reg) {
    const char* mod = "libSceFios2";
    const char* lib = "libSceFios2";
    auto r = [reg, mod, lib](const char* name, void* fn) {
        reg->RegisterFn({mod, lib, nids::NidValue(name)},
                        reinterpret_cast<nids::StubFn>(fn));
    };
    r("sceFiosInitialize", reinterpret_cast<void*>(&SceFiosInitialize));
    r("sceFiosTerminate", reinterpret_cast<void*>(&SceFiosTerminate));
    r("sceFiosTimeGetCurrent", reinterpret_cast<void*>(&SceFiosTimeGetCurrent));
    r("sceFiosTimeIntervalFromNanoseconds",
      reinterpret_cast<void*>(&SceFiosTimeIntervalFromNanoseconds));
    r("sceFiosFHOpen", reinterpret_cast<void*>(&SceFiosFHOpen));
    r("sceFiosFHOpenSync", reinterpret_cast<void*>(&SceFiosFHOpenSync));
    r("sceFiosFHReadSync", reinterpret_cast<void*>(&SceFiosFHReadSync));
    r("sceFiosFHWriteSync", reinterpret_cast<void*>(&SceFiosFHWriteSync));
    r("sceFiosFHSeek", reinterpret_cast<void*>(&SceFiosFHSeek));
    r("sceFiosFHTell", reinterpret_cast<void*>(&SceFiosFHTell));
    r("sceFiosFHGetSize", reinterpret_cast<void*>(&SceFiosFHGetSize));
    r("sceFiosFHClose", reinterpret_cast<void*>(&SceFiosFHClose));
    r("sceFiosFHPread", reinterpret_cast<void*>(&SceFiosFHPread));
    r("sceFiosFHCloseSync", reinterpret_cast<void*>(&SceFiosFHCloseSync));
    r("sceFiosOpWait", reinterpret_cast<void*>(&SceFiosOpWait));
    r("sceFiosOpDelete", reinterpret_cast<void*>(&SceFiosOpDelete));
    r("sceFiosOpGetActualCount", reinterpret_cast<void*>(&SceFiosOpGetActualCount));
    r("sceFiosOpCancel", reinterpret_cast<void*>(&SceFiosOpCancel));
    r("sceFiosIOFilterAdd", reinterpret_cast<void*>(&SceFiosIOFilterAdd));
    r("sceFiosIOFilterRemove", reinterpret_cast<void*>(&SceFiosIOFilterRemove));
}

}  // namespace fl::hle
