#include <cerrno>
#include "hle/fios2_handles.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <map>
#include <mutex>
#include <string>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "base/log.h"
#include "hle/fios2_core.h"
#include "hle/fios2_completion.h"
#include "hle/fios2_mount.h"
#include "host/tp.h"

namespace fl::hle {
namespace {

std::map<Fios2Fh, std::FILE*>& Table() {
    static std::map<Fios2Fh, std::FILE*> t;
    return t;
}

Fios2Fh g_nextFh = 1;
// Protect the handle table and each stdio cursor transaction. In
// particular, a positional read must keep seek/read/restore indivisible.
std::mutex g_fhMutex;

struct OpRecord {
    int32_t error = 0;
    int64_t actualCount = 0;
};

std::map<Fios2Op, OpRecord>& Ops() {
    static std::map<Fios2Op, OpRecord> o;
    return o;
}

Fios2Op g_nextOp = 1;
std::mutex g_opMutex;

Fios2Op MakeOp(int32_t error, int64_t actualCount) {
    std::lock_guard lock(g_opMutex);
    const Fios2Op op = g_nextOp++;
    Ops()[op] = OpRecord{error, actualCount};
    return op;
}

// Completion guard: every public entry routes its return through Done(),
// which fires the attr's completion callback exactly once with the op
// status (negative = error, else 0). The op handle is delivered as the
// callback's arg2 (ADR-016 revision: the end consumer feeds it to
// sceFiosOpGetActualCount / sceFiosOpDelete); a plain synchronous call
// carries op = 0. ABI pinned from the game's own trampoline (see
// fios2_types.h Fios2Callback).
struct Completion {
    const void* attr;
    Fios2Op op = 0;
    int64_t Done(int64_t rc, int64_t count = 0) const {
        const int32_t status = rc < 0 ? static_cast<int32_t>(rc) : 0;
        if (op != 0) {
            std::lock_guard lock(g_opMutex);
            Ops()[op] = OpRecord{status, status == 0 ? count : 0};
        }
        Fios2FireCallback(attr, op, status);
        return rc;
    }
};

std::FILE*& Slot(Fios2Fh fh) { return Table()[fh]; }

int64_t UnixNanoseconds(FILETIME time) {
    const uint64_t ticks = (uint64_t{time.dwHighDateTime} << 32) | time.dwLowDateTime;
    if (ticks == 0) return 0;
    constexpr int64_t kUnixEpoch = 116444736000000000LL;
    constexpr uint64_t kEarliest = kUnixEpoch + std::numeric_limits<int64_t>::min() / 100;
    constexpr uint64_t kLatest = kUnixEpoch + std::numeric_limits<int64_t>::max() / 100;
    return (static_cast<int64_t>(std::clamp(ticks, kEarliest, kLatest)) - kUnixEpoch) * 100;
}

}  // namespace

void Fios2FireCallback(const void* attr, Fios2Op op, int32_t status) {
    if (attr == nullptr) return;
    const auto* a = static_cast<const Fios2OpAttr*>(attr);
    // ADR-014 revision: completion delivery is DEFERRED (the async
    // contract). The callback is enqueued here and delivered later by
    // the completion worker thread (or an explicit test pump) - never
    // inline: the engine's fios2 lock dance assumes non-nested use
    // (PROGRESS session 28).
    Fios2EnqueueCompletion(a->callback, a->userPtr, op, status);
}

Fios2Op Fios2SubmitCompleted(const void* attr, int32_t status, int64_t actualCount) {
    const Fios2Op op = MakeOp(status, status == 0 ? actualCount : 0);
    Fios2FireCallback(attr, op, status);
    return op;
}

void Fios2HandlesReset() {
    std::lock_guard fhLock(g_fhMutex);
    for (auto& [fh, f] : Table()) {
        if (f != nullptr) std::fclose(f);
    }
    Table().clear();
    g_nextFh = 1;
    std::lock_guard lock(g_opMutex);
    Ops().clear();
    g_nextOp = 1;
}

int32_t Fios2FHOpenSync(const void* attr, Fios2Fh* outFh, const char* path,
                        const void* params, Fios2Op op) {
    std::lock_guard fhLock(g_fhMutex);
    const Completion c{attr, op};
    if (outFh == nullptr || path == nullptr) return static_cast<int32_t>(c.Done(kFiosErrorEinval));
    *outFh = 0;
    uint32_t flags = kFiosOpenRead;
    if (params != nullptr) flags = static_cast<const Fios2OpenParams*>(params)->openFlags;
    std::string resolved, err;
    if (!Fios2GetMount().Resolve(path, &resolved, &err)) {
        // G7-53 (keep): a failed resolve silently starved the shader-cache
        // load (all_shaders.xpps), which failed the boot gate and quit the
        // engine into the teardown race. Name the resolve failure.
        FL_LOG("fios2: open RESOLVE-FAIL '%s' err=%s", path, err.c_str());
        return static_cast<int32_t>(c.Done(kFiosErrorEnoent));
    }
    std::FILE* f = std::fopen(resolved.c_str(), (flags & kFiosOpenWrite) ? "r+b" : "rb");
    if (f == nullptr) {
        FL_LOG("fios2: open FOPEN-FAIL '%s' -> '%s' errno=%d", path,
               resolved.c_str(), errno);
        return static_cast<int32_t>(c.Done(kFiosErrorEnoent));
    }
    const Fios2Fh fh = g_nextFh++;
    Slot(fh) = f;
    *outFh = fh;
    const auto* openAttr = static_cast<const Fios2OpAttr*>(attr);
    FL_LOG("fios2: opened fh=%u path='%s' op=%d cb=%p user=%p",
           static_cast<unsigned>(fh), path, op,
           openAttr ? reinterpret_cast<void*>(openAttr->callback) : nullptr,
           openAttr ? openAttr->userPtr : nullptr);
    return static_cast<int32_t>(c.Done(0, 1));
}

int32_t Fios2FHReadSync(const void* attr, Fios2Fh fh, void* buf, int32_t size) {
    std::lock_guard fhLock(g_fhMutex);
    const Completion c{attr};
    if (buf == nullptr || size < 0) return static_cast<int32_t>(c.Done(kFiosErrorEinval));
    auto it = Table().find(fh);
    if (it == Table().end() || it->second == nullptr) return static_cast<int32_t>(c.Done(kFiosErrorEbadf));
    const size_t got = std::fread(buf, 1, static_cast<size_t>(size), it->second);
    if (static_cast<size_t>(size) >= (1u << 20)) {
        const unsigned char* p = static_cast<const unsigned char*>(buf);
        FL_LOG("fios2: BIGREAD fh=%u off=%lld size=%d got=%zu head=%02x%02x%02x%02x%02x%02x%02x%02x",
               static_cast<unsigned>(fh), static_cast<long long>(std::ftell(it->second)) - got,
               size, got, p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7]);
    }
    return static_cast<int32_t>(c.Done(static_cast<int64_t>(got)));
}

int32_t Fios2FHWriteSync(const void* attr, Fios2Fh fh, const void* buf, int32_t size) {
    std::lock_guard fhLock(g_fhMutex);
    const Completion c{attr};
    if (buf == nullptr || size < 0) return static_cast<int32_t>(c.Done(kFiosErrorEinval));
    auto it = Table().find(fh);
    if (it == Table().end() || it->second == nullptr) return static_cast<int32_t>(c.Done(kFiosErrorEbadf));
    return static_cast<int32_t>(c.Done(static_cast<int64_t>(
        std::fwrite(buf, 1, static_cast<size_t>(size), it->second))));
}

// sceFiosFHSeek/FHTell/FHGetSize are FH-first and ATTR-LESS (pinned from
// the game's own call sites: `mov edi, [obj+0xc]; movsxd rsi, esi; mov
// edx, 1; call seek`, and `mov edi, [r15+0x78]; call getsize`). An
// attr-first shape shifts every argument (session 21: attr = fh = 1 ->
// EBADF -> the completion callback fired on the handle value and
// dereferenced it as an attr). These are synchronous queries: no
// completion callback.
int64_t Fios2FHSeek(Fios2Fh fh, int64_t offset, int32_t whence) {
    std::lock_guard fhLock(g_fhMutex);
    auto it = Table().find(fh);
    if (it == Table().end() || it->second == nullptr) return kFiosErrorEbadf;
    int mode = SEEK_SET;
    if (whence == 1) mode = SEEK_CUR;
    else if (whence == 2) mode = SEEK_END;
    else if (whence != 0) return kFiosErrorEinval;
    // 64-bit seek/tell: std::fseek/ftell take 32-bit long on Windows and
    // truncate SILENTLY past 2^31 (TDD: fios2_offsets_round_trip_above_2gb).
    if (_fseeki64(it->second, offset, mode) != 0) return kFiosErrorEinval;
    return _ftelli64(it->second);
}

int64_t Fios2FHTell(Fios2Fh fh) {
    std::lock_guard fhLock(g_fhMutex);
    auto it = Table().find(fh);
    if (it == Table().end() || it->second == nullptr) return kFiosErrorEbadf;
    return _ftelli64(it->second);
}

int64_t Fios2FHGetSize(Fios2Fh fh) {
    std::lock_guard fhLock(g_fhMutex);
    auto it = Table().find(fh);
    if (it == Table().end() || it->second == nullptr) return kFiosErrorEbadf;
    std::FILE* f = it->second;
    const int64_t cur = _ftelli64(f);
    _fseeki64(f, 0, SEEK_END);
    const int64_t size = _ftelli64(f);
    _fseeki64(f, cur, SEEK_SET);
    return size;
}

int32_t Fios2FHCloseSync(const void* attr, Fios2Fh fh, Fios2Op op) {
    std::lock_guard fhLock(g_fhMutex);
    const Completion c{attr, op};
    auto it = Table().find(fh);
    if (it == Table().end() || it->second == nullptr) return static_cast<int32_t>(c.Done(kFiosErrorEbadf));
    static const bool traceClose = std::getenv("FL_DIAG_FIOS_OP_TRACE") != nullptr;
    if (traceClose) FL_LOG("fios2: closing fh=%u op=%d", static_cast<unsigned>(fh), op);
    std::fclose(it->second);
    Table().erase(it);
    return static_cast<int32_t>(c.Done(0, 1));
}

Fios2Op Fios2SubmitOpen(const void* attr, Fios2Fh* outFh, const char* path,
                        const void* params) {
    // The op handle must exist BEFORE the callback fires (the callback
    // receives it as arg2 - ADR-016 revision).
    const Fios2Op op = MakeOp(0, 0);
    Fios2FHOpenSync(attr, outFh, path, params, op);
    return op;
}

Fios2Op Fios2SubmitClose(const void* attr, Fios2Fh fh) {
    const Fios2Op op = MakeOp(0, 0);
    Fios2FHCloseSync(attr, fh, op);
    return op;
}

Fios2Op Fios2SubmitStat(const void* attr, const char* path, Fios2Stat* output) {
    constexpr auto kStatNotFound = static_cast<int32_t>(0x80820005u);
    constexpr auto kStatInvalid = static_cast<int32_t>(0x80820006u);
    std::string resolved;
    WIN32_FILE_ATTRIBUTE_DATA data{};
    int32_t status = 0;
    if (path == nullptr || output == nullptr) {
        status = kStatInvalid;
    } else if (!Fios2GetMount().Resolve(path, &resolved, nullptr) ||
               !GetFileAttributesExW(std::filesystem::path(resolved).c_str(),
                                     GetFileExInfoStandard, &data)) {
        status = kStatNotFound;
    } else {
        const bool writable = (data.dwFileAttributes & FILE_ATTRIBUTE_READONLY) == 0;
        Fios2Stat info{};
        info.size = (uint64_t{data.nFileSizeHigh} << 32) | data.nFileSizeLow;
        info.accessedNs = UnixNanoseconds(data.ftLastAccessTime);
        info.modifiedNs = UnixNanoseconds(data.ftLastWriteTime);
        info.createdNs = UnixNanoseconds(data.ftCreationTime);
        info.flags = writable ? 6u : 2u;  // Fios readability and writability
        info.mode = writable ? 0100666 : 0100444;
        *output = info;
    }
    const Fios2Op op = MakeOp(status, 0);
    Fios2FireCallback(attr, op, status);
    return op;
}

// sceFiosFHPread is attr-first 5-arg WITH a callback (pinned at the
// game's own call site 0x20488a: lea rdi,[rsp+0x40] = the attr;
// esi=[r8+0x78] = the fh; rdx = the buffer; rcx = the size; r8 = the
// offset). Positional read: the fh cursor must not move (pread
// semantics). The completion fires exactly once with code == status.
Fios2Op Fios2SubmitPread(const void* attr, Fios2Fh fh, void* buf,
                         int32_t size, int64_t offset) {
    std::lock_guard fhLock(g_fhMutex);
    // Handle first: the completion callback receives it as arg2.
    const Fios2Op op = MakeOp(0, 0);
    const Completion c{attr, op};
    auto it = Table().find(fh);
    if (it == Table().end() || it->second == nullptr) {
        c.Done(kFiosErrorEbadf);
        return op;
    }
    std::FILE* f = it->second;
    const int64_t cur = _ftelli64(f);
    if (_fseeki64(f, offset, SEEK_SET) != 0) {
        c.Done(kFiosErrorEinval);
        return op;
    }
    const size_t n = std::fread(buf, 1, static_cast<size_t>(size), f);
    if (static_cast<size_t>(size) >= (1u << 20)) {
        const unsigned char* p = static_cast<const unsigned char*>(buf);
        FL_LOG("fios2: BIGREAD pread fh=%u off=%lld size=%d got=%zu head=%02x%02x%02x%02x%02x%02x%02x%02x",
               static_cast<unsigned>(fh), static_cast<long long>(offset), size, n,
               p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7]);
    }
    _fseeki64(f, cur, SEEK_SET);  // pread semantics: cursor unmoved
    c.Done(0, static_cast<int64_t>(n));
    return op;
}

int32_t Fios2OpWait(Fios2Op op) {
    // synchronous completion: every op is already done
    std::lock_guard lock(g_opMutex);
    auto it = Ops().find(op);
    if (it == Ops().end()) return kFiosErrorEinval;
    return it->second.error;
}

int32_t Fios2OpDelete(Fios2Op op) {
    std::lock_guard lock(g_opMutex);
    Ops().erase(op);
    return 0;
}

int64_t Fios2OpGetActualCount(Fios2Op op) {
    std::lock_guard lock(g_opMutex);
    auto it = Ops().find(op);
    if (it == Ops().end()) return kFiosErrorEinval;
    return it->second.actualCount;
}

int32_t Fios2OpCancel(Fios2Op op) {
    (void)op;
    return 0;  // synchronous completion: nothing left to cancel
}

}  // namespace fl::hle
