// libSceGnmDriver queue-kick stub - the "instant GPU" fence executor.
// See libgnm_queue.h for the pinned anatomy (PROGRESS.md E66).
#include "libgnm_queue.h"

#include <cstdio>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "base/log.h"
#include "base/sysv.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

uint64_t g_writerRuntime = 0;

// Honest guard: only write through addresses that are committed host
// memory and dword-aligned (a fence writes a u32; the engine's counter
// table slots are 8-byte stride but the store requirement is 4).
bool WritableCounterAddr(uint64_t addr) {
    if (addr < 0x10000 || (addr & 3) != 0) return false;
#ifdef _WIN32
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<const void*>(addr), &mbi, sizeof mbi) == 0)
        return false;
    if (mbi.State != MEM_COMMIT) return false;
    const DWORD prot = mbi.Protect & 0xFF;
    return prot == PAGE_READWRITE || prot == PAGE_EXECUTE_READWRITE ||
           prot == PAGE_WRITECOPY || prot == PAGE_EXECUTE_WRITECOPY;
#else
    return true;
#endif
}

}  // namespace

int ExecuteFencePackets(uint32_t* begin, uint32_t* end) {
    if (begin == nullptr || end == nullptr || end <= begin) return 0;
    int executed = 0;
    for (uint32_t* p = begin; p + 7 <= end; ++p) {
        if (p[0] != kPm4FenceHeader) continue;
        // d1 carries the 0x500/0x600 selector above the 6-bit type
        // (live ring dump E67: 0x62f = 0x600 | type 0x2f).
        if ((p[1] & 0xF00) != 0x500 && (p[1] & 0xF00) != 0x600) continue;
        const uint64_t addr = static_cast<uint64_t>(p[3]) |
                              (static_cast<uint64_t>(p[4]) << 32);
        if (!WritableCounterAddr(addr)) {
            FL_LOG("fl: gnm fence SKIP addr=%llx (not a writable counter) "
                   "- packet left as-is",
                   static_cast<unsigned long long>(addr));
            continue;
        }
        *reinterpret_cast<uint32_t*>(addr) = p[5];
        p[0] = kPm4NopHeader;  // consumed: idempotent rescans
        FL_LOG("fl: gnm fence EXEC *%llx = %x (instant GPU)",
               static_cast<unsigned long long>(addr), p[5]);
        ++executed;
        p += 6;  // skip the rest of the 7-dword packet
    }
    return executed;
}

void SetGnmQueueWriterRuntime(uint64_t writerRuntimeAddr) {
    g_writerRuntime = writerRuntimeAddr;
}

uint64_t FL_SYSV_ABI GnmDingDong(int64_t queueId, int64_t ringUsedDwords,
                                 int64_t mainUsedDwords, int64_t unused1,
                                 int64_t unused2, int64_t unused3) {
    (void)ringUsedDwords;
    (void)mainUsedDwords;
    (void)unused1;
    (void)unused2;
    (void)unused3;
    int fences = 0;
    if (g_writerRuntime != 0) {
        // Writer layout (probe-pinned): begin@+0, end@+8, cursor@+0x10.
        const auto* w = reinterpret_cast<const uint64_t*>(g_writerRuntime);
        auto* begin = reinterpret_cast<uint32_t*>(w[0]);
        auto* end = reinterpret_cast<uint32_t*>(w[1]);
        auto* cursor = reinterpret_cast<uint32_t*>(w[2]);
        if (begin != nullptr && cursor > begin && cursor <= end) {
            fences = ExecuteFencePackets(begin, cursor);
        }
    }
    FL_LOG("fl: sceGnmDingDong queue=%lld kick -> %d fences executed "
           "(instant GPU)",
           static_cast<long long>(queueId), fences);
    return 0;  // kicked; the call-site return is not consumed (E66)
}

void InstallLibgnmQueue(nids::Registry* reg) {
    // nid bX5IbRvECXk = the slot-0xe97ea8 import record (never guessed).
    uint64_t nid = 0;
    if (nids::NidValueFrom11("bX5IbRvECXk", &nid)) {
        reg->RegisterFn({"libSceGnmDriver", "libSceGnmDriver", nid},
                        &GnmDingDong);
    }
}

}  // namespace fl::hle
