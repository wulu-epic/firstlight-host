#include "loader/tls_template.h"

#include <cstring>

#include "host/tp.h"
#include "loader/bootstrap.h"

namespace fl::loader {
namespace {

std::vector<uint8_t> g_tpl;
uint64_t g_tplMemSize = 0;
uint64_t g_tplAlign = 1;

uint64_t RoundUp(uint64_t v, uint64_t a) { return (v + a - 1) & ~(a - 1); }

struct SpawnCtx {
    SpawnedEntry fn = nullptr;
    void* arg = nullptr;
    ThreadTls tls;
    bool haveTls = false;
};

// SysV guest-entry wrapper: establish THIS thread's TLS, run the guest
// entry, then release the block. The block lives exactly as long as the
// entry call, which covers every fs-relative access the entry can make.
// G12-270: save and restore the host FS.base around the entry - without
// the restore the thread's EXIT path (the CRT's thread-detach: its own
// TLS/locale maps) runs with FS = the guest TCB and crashes in the
// CRT's unordered_map destructor (the G12-265/268/269 SIGSEGVs: the
// one-shot kick/poll threads exit; the never-exiting worker couldn't).
void* FL_SYSV_ABI SpawnedWithTls(void* raw) {
    auto* ctx = static_cast<SpawnCtx*>(raw);
    void* hostFs = fl::host::GetThreadPointer();
    if (ctx->haveTls) fl::host::SetThreadPointer(ctx->tls.tcb);
    void* r = ctx->fn != nullptr ? ctx->fn(ctx->arg) : nullptr;
    if (hostFs != nullptr) fl::host::SetThreadPointer(hostFs);  // the CRT's exit needs its own base
    if (ctx->haveTls) FreeThreadTls(&ctx->tls);
    delete ctx;
    return r;
}

}  // namespace

bool BuildThreadTls(std::span<const uint8_t> templateBytes, uint64_t memSize,
                    uint64_t align, ThreadTls* out, std::string* err) {
    *out = ThreadTls{};
    if (align == 0 || (align & (align - 1)) != 0 || align > 0x10000) {
        *err = "thread TLS: alignment must be a power of two";
        return false;
    }
    if (memSize < templateBytes.size()) {
        *err = "thread TLS: template larger than memory size";
        return false;
    }
    // Layout invariant — same math as BuildTlsBlock (bootstrap.cpp):
    // data occupies [block, block+RoundUp(memSize,align)), the Tcb sits at
    // RoundUp(block+dataSize, 16).
    const uint64_t dataSize = RoundUp(memSize, align);
    if (dataSize < memSize) {
        *err = "thread TLS: size overflow";
        return false;
    }
    const uint64_t pad = 16;
    const size_t total = static_cast<size_t>(dataSize) + pad + sizeof(Tcb);
    void* block = std::calloc(1, total);
    if (block == nullptr) {
        *err = "thread TLS: out of memory";
        return false;
    }
    if (!templateBytes.empty()) std::memcpy(block, templateBytes.data(), templateBytes.size());
    const uintptr_t tp = (reinterpret_cast<uintptr_t>(block) + dataSize + 15) & ~uintptr_t(15);
    auto* tcb = reinterpret_cast<Tcb*>(tp);
    tcb->self = tcb;
    out->tcb = tcb;
    out->block = block;
    return true;
}

void FreeThreadTls(ThreadTls* t) {
    if (t != nullptr && t->block != nullptr) std::free(t->block);
    if (t != nullptr) *t = ThreadTls{};
}

void SetTlsTemplate(std::vector<uint8_t> templateBytes, uint64_t memSize,
                    uint64_t align) {
    g_tpl = std::move(templateBytes);
    g_tplMemSize = memSize;
    g_tplAlign = align == 0 ? 1 : align;
}

bool HasTlsTemplate() { return g_tplMemSize > 0; }

void GetTlsTemplate(std::vector<uint8_t>* outBytes, uint64_t* outMemSize,
                    uint64_t* outAlign) {
    *outBytes = g_tpl;
    *outMemSize = g_tplMemSize;
    *outAlign = g_tplAlign;
}

void MakeTlsEntry(SpawnedEntry fn, void* arg, SpawnedEntry* outFn, void** outArg) {
    *outFn = fn;
    *outArg = arg;
    if (!HasTlsTemplate() || !fl::host::SupportsThreadPointer()) return;
    auto* ctx = new SpawnCtx();
    ctx->fn = fn;
    ctx->arg = arg;
    std::string err;
    if (BuildThreadTls(g_tpl, g_tplMemSize, g_tplAlign, &ctx->tls, &err)) {
        ctx->haveTls = true;
    }
    *outFn = &SpawnedWithTls;
    *outArg = ctx;
}

}  // namespace fl::loader
