#include "hle/libfios2.h"

#include <atomic>
#include <cstdint>
#include <cstdio>

#include "base/log.h"
#include "host/tp.h"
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
    fl::host::HostFsScope flHostFsScope;
    FL_LOG("fios2: initialize (params=%p)", params);
    return Fios2Init(params);
}

void FL_SYSV_ABI SceFiosTerminate() {
    fl::host::HostFsScope flHostFsScope; Fios2Terminate(); }

uint64_t FL_SYSV_ABI SceFiosTimeGetCurrent() {
    fl::host::HostFsScope flHostFsScope;
    return Fios2TimeGetCurrent();
}

uint64_t FL_SYSV_ABI SceFiosTimeIntervalFromNanoseconds(uint64_t ns) {
    fl::host::HostFsScope flHostFsScope;
    return Fios2TimeIntervalFromNs(ns);
}

int32_t FL_SYSV_ABI SceFiosFHOpen(const void* attr, Fios2Fh* outFh, const char* path,
                                  const void* params) {
    fl::host::HostFsScope flHostFsScope;
    FL_LOG("fios2: open '%s'", path != nullptr ? path : "(null)");
    return Fios2SubmitOpen(attr, outFh, path, params);
}

int32_t FL_SYSV_ABI SceFiosFHOpenSync(const void* attr, Fios2Fh* outFh, const char* path,
                                      const void* params) {
    fl::host::HostFsScope flHostFsScope;
    FL_LOG("fios2: openSync '%s'", path != nullptr ? path : "(null)");
    return Fios2FHOpenSync(attr, outFh, path, params);
}

int32_t FL_SYSV_ABI SceFiosFHReadSync(const void* attr, Fios2Fh fh, void* buf, int32_t size) {
    fl::host::HostFsScope flHostFsScope;
    FL_LOG("fios2: readSync fh=%u size=%d", (unsigned)fh, (int)size);
    return Fios2FHReadSync(attr, fh, buf, size);
}


// L141: bounded entry tracer - the decoder thread's fios2 call sequence
// right before the 0x631a1-class crash must be visible (every silent
// export logs its first calls; the cap keeps the log readable).
namespace {
void TraceEnter(const char* fn, unsigned long long a, unsigned long long b) {
    static std::atomic<uint32_t> n{0};
    if (n.fetch_add(1) < 48) {
        std::fprintf(stderr, "fl: [fios2-enter] %s a=%llx b=%llx\n", fn, a, b);
    }
}
}  // namespace

int32_t FL_SYSV_ABI SceFiosFHWriteSync(const void* attr, Fios2Fh fh, const void* buf,
                                       int32_t size) {
    fl::host::HostFsScope flHostFsScope;
    TraceEnter("FHWriteSync", fh, (unsigned long long)buf);
    return Fios2FHWriteSync(attr, fh, buf, size);
}

int64_t FL_SYSV_ABI SceFiosFHSeek(Fios2Fh fh, int64_t offset,
                                  int32_t whence) {
    fl::host::HostFsScope flHostFsScope;
    TraceEnter("FHSeek", fh, (unsigned long long)offset);
    return Fios2FHSeek(fh, offset, whence);
}

int64_t FL_SYSV_ABI SceFiosFHTell(Fios2Fh fh) {
    fl::host::HostFsScope flHostFsScope;
    TraceEnter("FHTell", fh, 0);
    return Fios2FHTell(fh);
}

int64_t FL_SYSV_ABI SceFiosFHGetSize(Fios2Fh fh) {
    fl::host::HostFsScope flHostFsScope;
    TraceEnter("FHGetSize", fh, 0);
    return Fios2FHGetSize(fh);
}

int32_t FL_SYSV_ABI SceFiosFHClose(const void* attr, Fios2Fh fh) {
    fl::host::HostFsScope flHostFsScope;
    TraceEnter("FHClose", fh, (unsigned long long)attr);
    return Fios2SubmitClose(attr, fh);
}

Fios2Op FL_SYSV_ABI SceFiosFHPread(const void* attr, Fios2Fh fh, void* buf,
                                   int32_t size, int64_t offset) {
    fl::host::HostFsScope flHostFsScope;
    FL_LOG("fios2: pread fh=%u size=%d off=%lld", (unsigned)fh, (int)size,
           (long long)offset);
    return Fios2SubmitPread(attr, fh, buf, size, offset);
}

Fios2Op FL_SYSV_ABI SceFiosStat(const void* attr, const char* path, Fios2Stat* output) {
    fl::host::HostFsScope flHostFsScope;
    FL_LOG("fios2: stat '%s'", path != nullptr ? path : "(null)");
    return Fios2SubmitStat(attr, path, output);
}

int32_t FL_SYSV_ABI SceFiosFHCloseSync(const void* attr, Fios2Fh fh) {
    fl::host::HostFsScope flHostFsScope;
    TraceEnter("FHCloseSync", fh, (unsigned long long)attr);
    return Fios2FHCloseSync(attr, fh);
}

int32_t FL_SYSV_ABI SceFiosOpWait(Fios2Op op) {
    fl::host::HostFsScope flHostFsScope;
    TraceEnter("OpWait", (unsigned long long)op, 0);
    // Delivery is NOT a side effect of waiting: completions run on the
    // completion worker thread only (PROGRESS session 28 - a callback
    // delivered inside a stub wedges the engine's lock dance).
    return Fios2OpWait(op);
}

int32_t FL_SYSV_ABI SceFiosOpDelete(Fios2Op op) {
    fl::host::HostFsScope flHostFsScope;
    TraceEnter("OpDelete", (unsigned long long)op, 0);
    return Fios2OpDelete(op);
}

int64_t FL_SYSV_ABI SceFiosOpGetActualCount(Fios2Op op) {
    fl::host::HostFsScope flHostFsScope;
    TraceEnter("OpGetActualCount", (unsigned long long)op, 0);
    return Fios2OpGetActualCount(op);
}

int32_t FL_SYSV_ABI SceFiosOpCancel(Fios2Op op) {
    fl::host::HostFsScope flHostFsScope;
    TraceEnter("OpCancel", (unsigned long long)op, 0);
    return Fios2OpCancel(op);
}

// IO filters: the boot installs the psarc dearchiver filter. Our host FS
// resolves plain paths AND archive mounts (hle/psarc + Fios2Mount::
// AddArchiveMount, G12-214): a mounted psarc's entries extract to host
// temp files so the fh layer reads real bytes. The filter layer is
// recorded as ids - the mounts make the filter redundant for reading.
int32_t g_nextFilter = 1;

int32_t FL_SYSV_ABI SceFiosIOFilterAdd(void* outFilter, void* callback, void* context,
                                       int32_t priority) {
    fl::host::HostFsScope flHostFsScope;
    (void)callback;
    (void)context;
    (void)priority;
    const int32_t id = g_nextFilter++;
    if (outFilter != nullptr) *static_cast<int32_t*>(outFilter) = id;
    FL_LOG("fios2: ioFilterAdd -> %d", id);
    return id;
}

int32_t FL_SYSV_ABI SceFiosIOFilterRemove(int32_t filter) {
    fl::host::HostFsScope flHostFsScope;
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
    fl::host::HostFsScope flHostFsScope;
    (void)fh;
    if (path == nullptr) return 0;
    const bool e = Fios2GetMount().Exists(path);
    FL_LOG("fios2: fileExists '%s' -> %d", path, e ? 1 : 0);
    return e ? 1 : 0;
}

// G12-283/285: guest 0x9f756 passes attr, outArchive, archivePath,
// mountPath, buffer, size and params. Both calls return async op handles;
// GetMountBufferSize's size reaches the guest via OpGetActualCount.
// The chosen 0x1000 size remains the existing HLE convention.
constexpr int64_t kArchiveMountBufferSize = 0x1000;
}  // namespace

int32_t FL_SYSV_ABI SceFiosArchiveGetMountBufferSize(const void* attr, const char* path,
                                                     const void* params) {
    fl::host::HostFsScope flHostFsScope;
    (void)path;
    (void)params;
    FL_LOG("fios2: archiveGetMountBufferSize actual=0x%llx (deterministic)",
           static_cast<unsigned long long>(kArchiveMountBufferSize));
    return Fios2SubmitCompleted(attr, 0, kArchiveMountBufferSize);
}

int32_t FL_SYSV_ABI SceFiosArchiveMount(const void* attr, int32_t* outArchive,
                                        const char* archivePath, const char* mountPath,
                                        void* buffer, int64_t bufferSize, const void* params) {
    fl::host::HostFsScope flHostFsScope;
    (void)buffer;
    (void)bufferSize;
    (void)params;
    // Investigation 13: the archive's contents become addressable at the
    // mount path (the splash's audio /in_archive/dialogue/*.wem lives in
    // the dialogue psarcs). Real parse or honest failure - no silent stub.
    int32_t rc = 0;
    if (outArchive != nullptr) *outArchive = 0;
    if (mountPath != nullptr && archivePath != nullptr) {
        std::string host, err;
        if (Fios2GetMount().Resolve(archivePath, &host, &err)) {
            if (!Fios2GetMount().AddArchiveMount(mountPath, host, &err, outArchive)) {
                FL_LOG("fios2: archiveMount '%s' <- '%s' PARSE-FAIL %s", mountPath,
                       archivePath, err.c_str());
                rc = static_cast<int32_t>(0x80820005u);  // enoent class
            } else {
                FL_LOG("fios2: archiveMount '%s' <- '%s' -> 0 handle=%d",
                       mountPath, archivePath, outArchive != nullptr ? *outArchive : 0);
            }
        } else {
            FL_LOG("fios2: archiveMount '%s' <- '%s' RESOLVE-FAIL %s", mountPath,
                   archivePath, err.c_str());
            rc = static_cast<int32_t>(0x80820005u);
        }
    } else {
        FL_LOG("fios2: archiveMount (null path) -> 0x80820006");
        rc = static_cast<int32_t>(0x80820006u);
    }
    return Fios2SubmitCompleted(attr, rc, 0);
}

int32_t FL_SYSV_ABI SceFiosArchiveUnmount(const void* attr, int32_t archiveHandle) {
    fl::host::HostFsScope flHostFsScope;
    const int32_t status = Fios2GetMount().RemoveArchiveMount(archiveHandle)
        ? 0 : static_cast<int32_t>(0x80820006u);
    FL_LOG("fios2: archiveUnmount handle=%d -> 0x%08x", archiveHandle,
           static_cast<uint32_t>(status));
    return Fios2SubmitCompleted(attr, status, 0);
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
    r("sceFiosStat", reinterpret_cast<void*>(&SceFiosStat));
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
