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
    return Fios2TimeGetCurrent();
}

uint64_t FL_SYSV_ABI SceFiosTimeIntervalFromNanoseconds(uint64_t ns) {
    return Fios2TimeIntervalFromNs(ns);
}

int32_t FL_SYSV_ABI SceFiosFHOpen(const void* attr, Fios2Fh* outFh, const char* path,
                                  const void* params) {
    FL_LOG("fios2: open '%s'", path != nullptr ? path : "(null)");
    return Fios2SubmitOpen(attr, outFh, path, params);
}

int32_t FL_SYSV_ABI SceFiosFHOpenSync(const void* attr, Fios2Fh* outFh, const char* path,
                                      const void* params) {
    FL_LOG("fios2: openSync '%s'", path != nullptr ? path : "(null)");
    return Fios2FHOpenSync(attr, outFh, path, params);
}

int32_t FL_SYSV_ABI SceFiosFHReadSync(const void* attr, Fios2Fh fh, void* buf, int32_t size) {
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
    return Fios2SubmitClose(attr, fh);
}

Fios2Op FL_SYSV_ABI SceFiosFHPread(const void* attr, Fios2Fh fh, void* buf,
                                   int32_t size, int64_t offset) {
    FL_LOG("fios2: pread fh=%u size=%d off=%lld", (unsigned)fh, (int)size,
           (long long)offset);
    return Fios2SubmitPread(attr, fh, buf, size, offset);
}

int32_t FL_SYSV_ABI SceFiosFHCloseSync(const void* attr, Fios2Fh fh) {
    return Fios2FHCloseSync(attr, fh);
}

int32_t FL_SYSV_ABI SceFiosOpWait(Fios2Op op) {
    // Delivery is NOT a side effect of waiting: completions run on the
    // completion worker thread only (PROGRESS session 28 - a callback
    // delivered inside a stub wedges the engine's lock dance).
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

// sceFiosFileExistsSync(fh, path) -> AL-read boolean (nonzero = exists).
// Contract pinned from the engine's own call sites (0x21bac3, 0x21bba7,
// 0x3872dd, all "xor edi,edi; call" with the path in rsi): the caller
// reads AL as a boolean and only then opens. The trap's 0xFFFFFFFF
// answered "exists" for every path, so the engine opened candidates that
// do not exist. fh is always 0 at the observed sites.
int32_t FL_SYSV_ABI SceFiosFileExistsSync(Fios2Fh fh, const char* path) {
    (void)fh;
    if (path == nullptr) return 0;
    const bool e = Fios2GetMount().Exists(path);
    FL_LOG("fios2: fileExists '%s' -> %d", path, e ? 1 : 0);
    return e ? 1 : 0;
}

// Archive mount family (session 30, E60).  Contracts pinned from the
// call site at guest 0x9f756..0x9f7a3: rdi=out rsi=mountPath
// rdx=archivePath rcx=buffer r8/r9=params [rsp]=&struct{+0:dword=1};
// the return lands at [rsp+0x1c] and the flow continues (checked later).
// sceFiosArchiveGetMountBufferSize's return feeds the engine's buffer
// allocation - its trap-fallback garbage fragmented the direct-memory
// pool and made every run wobble (session 30) - so it is deterministic.
constexpr int64_t kArchiveMountBufferSize = 0x1000;
}  // namespace

int64_t FL_SYSV_ABI SceFiosArchiveGetMountBufferSize(void* params) {
    (void)params;
    FL_LOG("fios2: archiveGetMountBufferSize -> 0x%llx (deterministic)",
           static_cast<unsigned long long>(kArchiveMountBufferSize));
    return kArchiveMountBufferSize;
}

int32_t FL_SYSV_ABI SceFiosArchiveMount(void* out, const char* mountPath,
                                        const char* archivePath, void* buffer,
                                        int64_t p8, int64_t p9, void* params) {
    (void)buffer;
    (void)p8;
    (void)p9;
    (void)params;
    FL_LOG("fios2: archiveMount '%s' <- '%s' -> 0 (ADR-015 boot-advance; "
           "psarc contents NOT yet exposed)",
           mountPath ? mountPath : "(null)", archivePath ? archivePath : "(null)");
    if (out != nullptr) *static_cast<int32_t*>(out) = 0;
    return 0;
}

int32_t FL_SYSV_ABI SceFiosArchiveUnmount(void* a, void* b) {
    (void)a;
    (void)b;
    FL_LOG("fios2: archiveUnmount -> 0");
    return 0;
}

namespace {
// (remaining file-local helpers continue below)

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
    r("sceFiosFileExistsSync", reinterpret_cast<void*>(&SceFiosFileExistsSync));
    r("sceFiosArchiveGetMountBufferSize",
      reinterpret_cast<void*>(&SceFiosArchiveGetMountBufferSize));
    r("sceFiosArchiveMount", reinterpret_cast<void*>(&SceFiosArchiveMount));
    r("sceFiosArchiveUnmount", reinterpret_cast<void*>(&SceFiosArchiveUnmount));
}

}  // namespace fl::hle
