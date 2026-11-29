#include "hle/fios2_handles.h"

#include <cstdio>
#include <map>
#include <string>

#include "hle/fios2_core.h"
#include "hle/fios2_mount.h"

namespace fl::hle {
namespace {

std::map<Fios2Fh, std::FILE*>& Table() {
    static std::map<Fios2Fh, std::FILE*> t;
    return t;
}

Fios2Fh g_nextFh = 1;

struct OpRecord {
    int32_t error = 0;
    int64_t actualCount = 0;
};

std::map<Fios2Op, OpRecord>& Ops() {
    static std::map<Fios2Op, OpRecord> o;
    return o;
}

Fios2Op g_nextOp = 1;

Fios2Op MakeOp(int32_t error, int64_t actualCount) {
    const Fios2Op op = g_nextOp++;
    Ops()[op] = OpRecord{error, actualCount};
    return op;
}

std::FILE*& Slot(Fios2Fh fh) { return Table()[fh]; }

}  // namespace

void Fios2HandlesReset() {
    for (auto& [fh, f] : Table()) {
        if (f != nullptr) std::fclose(f);
    }
    Table().clear();
    Ops().clear();
    g_nextFh = 1;
    g_nextOp = 1;
}

int32_t Fios2FHOpenSync(const void* attr, Fios2Fh* outFh, const char* path,
                        const void* params) {
    (void)attr;
    if (outFh == nullptr || path == nullptr) return kFiosErrorEinval;
    *outFh = 0;
    uint32_t flags = kFiosOpenRead;
    if (params != nullptr) flags = static_cast<const Fios2OpenParams*>(params)->openFlags;
    std::string resolved, err;
    if (!Fios2GetMount().Resolve(path, &resolved, &err)) {
        return kFiosErrorEnoent;
    }
    std::FILE* f = std::fopen(resolved.c_str(), (flags & kFiosOpenWrite) ? "r+b" : "rb");
    if (f == nullptr) return kFiosErrorEnoent;
    const Fios2Fh fh = g_nextFh++;
    Slot(fh) = f;
    *outFh = fh;
    return 0;
}

int32_t Fios2FHReadSync(const void* attr, Fios2Fh fh, void* buf, int32_t size) {
    (void)attr;
    if (buf == nullptr || size < 0) return kFiosErrorEinval;
    auto it = Table().find(fh);
    if (it == Table().end() || it->second == nullptr) return kFiosErrorEbadf;
    const size_t got = std::fread(buf, 1, static_cast<size_t>(size), it->second);
    return static_cast<int32_t>(got);
}

int32_t Fios2FHWriteSync(const void* attr, Fios2Fh fh, const void* buf, int32_t size) {
    (void)attr;
    if (buf == nullptr || size < 0) return kFiosErrorEinval;
    auto it = Table().find(fh);
    if (it == Table().end() || it->second == nullptr) return kFiosErrorEbadf;
    return static_cast<int32_t>(
        std::fwrite(buf, 1, static_cast<size_t>(size), it->second));
}

int64_t Fios2FHSeek(const void* attr, Fios2Fh fh, int64_t offset, int32_t whence) {
    (void)attr;
    auto it = Table().find(fh);
    if (it == Table().end() || it->second == nullptr) return kFiosErrorEbadf;
    int mode = SEEK_SET;
    if (whence == 1) mode = SEEK_CUR;
    else if (whence == 2) mode = SEEK_END;
    else if (whence != 0) return kFiosErrorEinval;
    if (std::fseek(it->second, static_cast<long>(offset), mode) != 0) return kFiosErrorEinval;
    return std::ftell(it->second);
}

int64_t Fios2FHTell(const void* attr, Fios2Fh fh) {
    (void)attr;
    auto it = Table().find(fh);
    if (it == Table().end() || it->second == nullptr) return kFiosErrorEbadf;
    return std::ftell(it->second);
}

int64_t Fios2FHGetSize(const void* attr, Fios2Fh fh) {
    (void)attr;
    auto it = Table().find(fh);
    if (it == Table().end() || it->second == nullptr) return kFiosErrorEbadf;
    std::FILE* f = it->second;
    const long cur = std::ftell(f);
    std::fseek(f, 0, SEEK_END);
    const long size = std::ftell(f);
    std::fseek(f, cur, SEEK_SET);
    return size;
}

int32_t Fios2FHCloseSync(const void* attr, Fios2Fh fh) {
    (void)attr;
    auto it = Table().find(fh);
    if (it == Table().end() || it->second == nullptr) return kFiosErrorEbadf;
    std::fclose(it->second);
    Table().erase(it);
    return 0;
}

Fios2Op Fios2SubmitOpen(const void* attr, Fios2Fh* outFh, const char* path,
                        const void* params) {
    const int32_t rc = Fios2FHOpenSync(attr, outFh, path, params);
    return MakeOp(rc == 0 ? 0 : rc, rc == 0 ? 1 : 0);
}

Fios2Op Fios2SubmitClose(const void* attr, Fios2Fh fh) {
    const int32_t rc = Fios2FHCloseSync(attr, fh);
    return MakeOp(rc == 0 ? 0 : rc, rc == 0 ? 1 : 0);
}

int32_t Fios2OpWait(const void* attr, Fios2Op op, uint64_t timeout) {
    (void)attr;
    (void)timeout;  // synchronous completion: every op is already done
    auto it = Ops().find(op);
    if (it == Ops().end()) return kFiosErrorEinval;
    return it->second.error;
}

int32_t Fios2OpDelete(Fios2Op op) {
    Ops().erase(op);
    return 0;
}

int64_t Fios2OpGetActualCount(Fios2Op op) {
    auto it = Ops().find(op);
    if (it == Ops().end()) return kFiosErrorEinval;
    return it->second.actualCount;
}

int32_t Fios2OpCancel(Fios2Op op) {
    (void)op;
    return 0;  // synchronous completion: nothing left to cancel
}

}  // namespace fl::hle
