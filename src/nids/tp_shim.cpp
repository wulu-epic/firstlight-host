#include "nids/tp_shim.h"

#include <cstring>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "host/tp.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/mman.h>
#endif

namespace fl::nids {
namespace {

constexpr size_t kShimSize = 48;  // padded slot size

// One shim: push rax; rdfsbase rax; xchg [rsp],rax; mov rax,gs:[0x30]
// (the REAL TEB - GS-relative is valid whatever FS holds);
// wrfsbase rax; movabs r11,target; call r11; xchg rax,[rsp];
// wrfsbase rax; pop rax; ret.
//
// L141 (the HLE-TLS contract): the host callee runs with FS = the REAL
// TEB, not the guest TCB. Guest-emulated threads keep FS = the emulated
// TCB for guest code; host CRT/TLS code invoked in that state (locale
// magic statics, the vendored ffmpeg) read MSVC thread-local storage
// through the wrong base - the locale::id::_Get_index crash class
// (g187-g192). Guest-code callbacks made inside a host callee must
// re-enter via EnsureThreadPointer (the existing contract).
void EmitShim(unsigned char* p, StubFn target) {
    size_t i = 0;
    p[i++] = 0x50;                                // push rax
    std::memcpy(p + i, "\xf3\x48\x0f\xae\xc0", 5);  // rdfsbase rax
    i += 5;
    std::memcpy(p + i, "\x48\x87\x04\x24", 4);    // xchg rax, [rsp]
    i += 4;
    // mov rax, gs:[0x30] = NtTib.Self (the real TEB; the SIB form is
    // required - ModRM rm=101 without SIB = RIP-relative, g193);
    // wrfsbase rax: the host callee gets valid MSVC TLS (L141).
    std::memcpy(p + i, "\x65\x48\x8b\x04\x25\x30\x00\x00\x00", 9);
    i += 9;
    std::memcpy(p + i, "\xf3\x48\x0f\xae\xd0", 5);  // wrfsbase rax
    i += 5;
    p[i++] = 0x49;                                // movabs r11, imm64
    p[i++] = 0xbb;
    const uint64_t addr = reinterpret_cast<uint64_t>(target);
    std::memcpy(p + i, &addr, 8);
    i += 8;
    std::memcpy(p + i, "\x41\xff\xd3", 3);        // call r11
    i += 3;
    std::memcpy(p + i, "\x48\x87\x04\x24", 4);    // xchg rax, [rsp]
    i += 4;
    std::memcpy(p + i, "\xf3\x48\x0f\xae\xd0", 5);  // wrfsbase rax
    i += 5;
    p[i++] = 0x58;                                // pop rax
    p[i++] = 0xc3;                                // ret
}

struct Pool {
    std::mutex m;
    std::vector<unsigned char*> pages;
    std::unordered_map<uint64_t, uint64_t> byTarget;  // idempotent: one shim per target
    size_t used = 0;
};

unsigned char* AllocatePage(size_t bytes) {
#ifdef _WIN32
    return static_cast<unsigned char*>(
        VirtualAlloc(nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
#else
    void* p = mmap(nullptr, bytes, PROT_READ | PROT_WRITE | PROT_EXEC,
                   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return p == MAP_FAILED ? nullptr : static_cast<unsigned char*>(p);
#endif
}

}  // namespace

StubFn TpShimPool::Wrap(StubFn target) {
    if (target == nullptr || !host::SupportsThreadPointer()) return target;
    static Pool pool;
    std::lock_guard<std::mutex> lk(pool.m);
    const uint64_t targetAddr = reinterpret_cast<uint64_t>(target);
    auto it = pool.byTarget.find(targetAddr);
    if (it != pool.byTarget.end()) return reinterpret_cast<StubFn>(it->second);
    constexpr size_t kPageBytes = 64 * 1024;
    if (pool.pages.empty() || pool.used + kShimSize > kPageBytes) {
        unsigned char* page = AllocatePage(kPageBytes);
        if (page == nullptr) return target;  // degrade: direct call
        pool.pages.push_back(page);
        pool.used = 0;
    }
    unsigned char* slot = pool.pages.back() + pool.used;
    pool.used += kShimSize;
    EmitShim(slot, target);
    const uint64_t shimAddr = reinterpret_cast<uint64_t>(slot);
    pool.byTarget[targetAddr] = shimAddr;
    return reinterpret_cast<StubFn>(shimAddr);
}

}  // namespace fl::nids
