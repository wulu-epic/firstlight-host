// libSceGnmDriver queue-kick stub - the "instant GPU" fence executor.
// See libgnm_queue.h for the pinned anatomy (PROGRESS.md E66).
#include "libgnm_pm4_census.h"
#include "libgnm_regs.h"
#include "libgnm_queue.h"

#include <cstdio>
#include <cstring>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "base/log.h"
#include "base/sysv.h"
#include "nids/nid_derive.h"
#include "nids/trap_map.h"

namespace fl::hle {
namespace {

uint64_t g_writerRuntime = 0;
uint64_t g_tableCellRuntime = 0;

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

bool ReadableRange(uint64_t addr, uint64_t bytes) {
    if (addr == 0 || bytes == 0) return false;
#ifdef _WIN32
    uint64_t a = addr;
    const uint64_t end = addr + bytes;
    while (a < end) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<const void*>(a), &mbi, sizeof mbi) ==
            0)
            return false;
        if (mbi.State != MEM_COMMIT) return false;
        const DWORD prot = mbi.Protect & 0xFF;
        if (prot == PAGE_NOACCESS || prot == PAGE_EXECUTE) return false;
        a = reinterpret_cast<uint64_t>(mbi.BaseAddress) + mbi.RegionSize;
    }
    return true;
#else
    (void)addr;
    (void)bytes;
    return true;
#endif
}

int ExecuteFencePackets(uint32_t* begin, uint32_t* end) {
    return ExecuteCounterPackets(begin, end);
}

int ExecuteCounterPackets(uint32_t* begin, uint32_t* end) {
    if (begin == nullptr || end == nullptr || end <= begin) return 0;
    int executed = 0;
    for (uint32_t* p = begin; p < end; ++p) {
        uint64_t addr = 0;
        uint64_t value = 0;
        int size = 0;
        if (p[0] == kPm4FenceHeader && p + 7 <= end) {
            // d1 carries the 0x500/0x600 selector above the 6-bit type
            // (live ring dump E67: 0x62f = 0x600 | type 0x2f).
            if ((p[1] & 0xF00) != 0x500 && (p[1] & 0xF00) != 0x600) continue;
            addr = static_cast<uint64_t>(p[3]) |
                   (static_cast<uint64_t>(p[4]) << 32);
            value = static_cast<uint64_t>(p[5]) |
                    (static_cast<uint64_t>(p[6]) << 32);
            size = 7;
            FL_LOG("fl: gnm fence kFence addr=%llx val=%llx",
                   static_cast<unsigned long long>(addr),
                   static_cast<unsigned long long>(value));
        } else if (p[0] == 0xC0044700u && p + 6 <= end) {
            // Event-write (6d).  d3's top 16 bits are flag bits; the
            // address high dword is its low 16 bits (live frame cb:
            // d2=0x48000000 d3=0x40000001 -> addr 0x148000000).
            addr = static_cast<uint64_t>(p[2]) |
                   ((static_cast<uint64_t>(p[3]) & 0xFFFFu) << 32);
            value = static_cast<uint64_t>(p[4]) |
                    (static_cast<uint64_t>(p[5]) << 32);
            size = 6;
            FL_LOG("fl: gnm fence evt-write addr=%llx val=%llx",
                   static_cast<unsigned long long>(addr),
                   static_cast<unsigned long long>(value));
        } else if (p[0] == 0xC0055000u && p + 7 <= end) {
            // EOP-write (7d): d2:d3=addr, d4:d5=value (emitter stores
            // decoded at guest 0x7053a5).  d6 is control, not value.
            addr = static_cast<uint64_t>(p[2]) |
                   (static_cast<uint64_t>(p[3]) << 32);
            value = static_cast<uint64_t>(p[4]) |
                    (static_cast<uint64_t>(p[5]) << 32);
            size = 7;
            FL_LOG("fl: gnm fence eop-write addr=%llx val=%llx",
                   static_cast<unsigned long long>(addr),
                   static_cast<unsigned long long>(value));
        } else if ((p[0] & 0xFFFFu) == 0x6900u && (p[0] >> 30) == 3 && p + 2 <= end) {
 // SET_x_REG (0xC00x6900, count = (h>>16)): {base, values...}
 // burst-write into the register file (libgnm_regs).
 const int n = static_cast<int>((p[0] >> 16) & 0x3FFFu);
 if (n < 1 || p + n + 1 > end) continue;
 const uint32_t base = p[1];
 for (int r = 0; r < n; ++r) GnmRegWrite(base + r, p[2 + r]);
 p += n;
 continue;
 } else if ((p[0] & 0xFFFFu) == 0x7600u && (p[0] >> 30) == 3) {
 // SET_CONTEXT_REG (0xC00x7600): same burst contract.
 const int n = static_cast<int>((p[0] >> 16) & 0x3FFFu);
 if (n < 1 || p + n + 1 > end) continue;
 const uint32_t base = p[1];
 for (int r = 0; r < n; ++r) GnmRegWrite(base + r, p[2 + r]);
 p += n;
 continue;
 } else if (p[0] == 0xC0034800u && p + 5 <= end) {
 // REG-WRITE (4d: {ctrl, addr, flags, value}) - the census pair
 // shows this feeding the register key the next WAIT_REG_MEM
 // polls (chapter 33: the writer of the boot wait).
 GnmRegWrite(p[2], p[4]);
 p += 4;
 continue;
 } else if (p[0] == 0xC0055800u && p + 7 <= end) {
 // RELEASE_MEM (7d, same layout as EOP): d2:d3 = addr, d4:d5 =
 // value, d6 = ctrl. addr != 0 is the GPU counter write the flow
 // waits on; addr == 0 is an event-only signal.
 addr = static_cast<uint64_t>(p[2]) |
 (static_cast<uint64_t>(p[3]) << 32);
 value = static_cast<uint64_t>(p[4]) |
 (static_cast<uint64_t>(p[5]) << 32);
 size = 7;
 if (addr == 0) {
 FL_LOG("fl: gnm RELEASE_MEM event-only ctrl=%x - not a counter",
 p[1]);
 continue;
 }
 } else if (p[0] == 0xC0053C00u && p + 7 <= end) {
 // WAIT_REG_MEM (7d): d2:d3 = addr (register-space), d4:d5 =
 // ref, d6 = mask. The instant-GPU world completes all prior work
 // in order; a register file model is Phase 3. Log, do not block.
 if (GnmRegWaitSatisfied(p[2], p[4], 0xFFFFFFFFu)) {
 FL_LOG("fl: gnm WAIT_REG_MEM addr=%x satisfied by register file",
 p[2]);
 } else {
 FL_LOG("fl: gnm WAIT_REG_MEM addr=%x ref=%x treated complete",
 p[2], p[4]);
 }
 continue;
 } else {
            // ADR-006: an unhandled PM4 type-3 family is a hole in the
            // instant-GPU, never silence. Census it (log on first
            // sight) so tools and boot logs can surface it.
            static unsigned hotHits = 0;
 const bool hot = (p[0] == 0xC0055800u || p[0] == 0xC0053C00u) &&
 hotHits++ < 4;
 if (hot || Pm4CensusRecord(p[0])) {
                FL_LOG("fl: gnm unknown PM4 family 0x%x - not executed"
                       " (instant GPU)",
                       p[0]);
                if (p + 8 <= end) {
                    FL_LOG("fl: gnm unknown family words: %x %x %x %x %x %x %x",
                           p[1], p[2], p[3], p[4], p[5], p[6], p[7]);
                }
            }
            continue;
        }
        if (!WritableCounterAddr(addr)) {
            FL_LOG("fl: gnm counter SKIP *%llx (not writable) - packet "
                   "left as-is",
                   static_cast<unsigned long long>(addr));
            continue;
        }
        *reinterpret_cast<uint64_t*>(addr) = value;
        p[0] = kPm4NopHeader;  // consumed: idempotent rescans
        FL_LOG("fl: gnm counter EXEC *%llx = %llx (instant GPU)",
               static_cast<unsigned long long>(addr),
               static_cast<unsigned long long>(value));
        ++executed;
        p += size - 1;  // the loop's ++p steps the last dword
    }
    return executed;
}

int GnmExecuteCommandBuffers(const uint64_t* cbPtrs, const uint32_t* cbSizes,
                             int count) {
    if (cbPtrs == nullptr || count <= 0) return 0;
    if (!ReadableRange(reinterpret_cast<uint64_t>(cbPtrs),
                       static_cast<uint64_t>(count) * 8)) {
        FL_LOG("fl: gnm submit cb array %p unreadable - skipped",
               static_cast<const void*>(cbPtrs));
        return 0;
    }
    int executed = 0;
    for (int i = 0; i < count; ++i) {
        const uint64_t cbHost = cbPtrs[i];
        // Sizes are BYTES (verified against the live frame buffer: the
        // writer cursor span 2104 bytes for the same cbSizes value).
        // Bound the scan defensively.
        const uint32_t sizeBytes = cbSizes != nullptr ? cbSizes[i] : 0;
        if (cbHost == 0 || sizeBytes == 0 || sizeBytes > 0x100000 ||
            !ReadableRange(cbHost, sizeBytes)) {
            FL_LOG("fl: gnm submit cb[%d] SKIP ptr=%llx size=%u bytes",
                   i, static_cast<unsigned long long>(cbHost), sizeBytes);
            continue;
        }
        auto* b = reinterpret_cast<uint32_t*>(cbHost);
        const int n =
            ExecuteCounterPackets(b, b + (sizeBytes / sizeof(uint32_t)));
        if (n > 0) {
            FL_LOG("fl: gnm submit cb[%d] %llx +%u bytes -> %d counters "
                   "executed",
                   i, static_cast<unsigned long long>(cbHost), sizeBytes, n);
        }
        executed += n;
    }
    return executed;
}

void SetGnmQueueWriterRuntime(uint64_t writerRuntimeAddr) {
    g_writerRuntime = writerRuntimeAddr;
}

void SetGnmFenceTableCellRuntime(uint64_t tableCellRuntimeAddr) {
    g_tableCellRuntime = tableCellRuntimeAddr;
}

namespace {

// The queue object sits 0x10 below the writer (writer = obj+0x10, E66).
// Wait-contract fields (L133, FUN_002388c0 decode): slot@+0x124,
// wait-target@+0x130; the frame cmd-buffer writer pointer@+0x1dca0
// (its writer triplet lives at fobj+8, same {begin,end,cursor}).
constexpr uint64_t kQoSlot = 0x124;
constexpr uint64_t kQoTarget = 0x130;
constexpr uint64_t kQoFrameWriterPtr = 0x1dca0;

// Executes the frame writer's counter packets - the fence the wait fn
// emits lands there, targeting the completion table.  Returns true if
// a writer with a non-empty stream was found and scanned.
bool ExecuteFrameWriter(const uint8_t* obj) {
    uint64_t fobj = 0;
    std::memcpy(&fobj, obj + kQoFrameWriterPtr, sizeof fobj);
    if (fobj == 0) return false;
    const auto* w = reinterpret_cast<const uint64_t*>(fobj + 8);
    if (!ReadableRange(fobj + 8, 24)) return false;
    auto* begin = reinterpret_cast<uint32_t*>(w[0]);
    auto* end = reinterpret_cast<uint32_t*>(w[1]);
    auto* cursor = reinterpret_cast<uint32_t*>(w[2]);
    if (begin == nullptr || cursor <= begin || cursor > end) return false;
    if (static_cast<uint64_t>(cursor - begin) * 4 > 0x20000) return false;
    if (!ReadableRange(reinterpret_cast<uint64_t>(begin),
                       static_cast<uint64_t>(cursor - begin) * 4)) {
        return false;
    }
    ExecuteFencePackets(begin, cursor);
    return true;
}

// The L133 instant-GPU completion contract: a kicked queue's completion
// counter reaches the value the object wrote.  After the packet
// execution pass, if table[slot] is still below the wait target
// (obj+0x130), advance it there - the honest CPU-only equivalent of the
// GPU command processor finishing the queue's fences.
void SatisfyFenceWaitContract() {
    // The contract is only armed when the table-pointer cell anchor is
    // wired (flboot main.cpp).  Without it (bare-executor tests, other
    // hosts) the object below the writer is not a real queue object.
    if (g_writerRuntime == 0 || g_tableCellRuntime == 0) return;
    const uint64_t objAddr = g_writerRuntime - 0x10;
    if (!ReadableRange(objAddr + kQoTarget, 8)) return;
    auto* obj = reinterpret_cast<const uint8_t*>(objAddr);
    ExecuteFrameWriter(obj);

    // Ring-consumption contract (FUN_0018da50 decode, L137): the frame
    // submitter spins until the GPU ring read pointer
    // (**(int**)(obj+0x1ba0)) has consumed the written dwords (minus a
    // 7-dword window).  A kicked queue's ring is fully consumed.
    uint64_t rpHolder = 0;
    std::memcpy(&rpHolder, obj + 0x1ba0, sizeof rpHolder);
    if (rpHolder != 0 && ReadableRange(rpHolder, 4)) {
        uint64_t ringBase = 0;
        uint64_t writeCur = 0;
        std::memcpy(&ringBase, obj + 0x1bb0, sizeof ringBase);
        std::memcpy(&writeCur, obj + 0x1bc0, sizeof writeCur);
        if (ringBase != 0 && writeCur >= ringBase &&
            writeCur - ringBase < 0x100000) {
            // Keep a healthy consumer lag: the engine's wrap-safe check
            // (uVar5 = fetchPtr - written; spin while (uVar5-1)+
            // ((uVar5>>18)&0x2000) < 7) proceeds when the GPU fetch
            // pointer lags the write cursor by 1..0x1FF8 dwords and
            // spins at lag 0 or lag >= 0x1FF9 (g174/g176 live-verified
            // both sides).  Park the pointer half a window behind.
            const uint32_t written =
                static_cast<uint32_t>((writeCur - ringBase) >> 2);
            if (written > 0x1000) {
                const uint32_t target = written - 0x1000;
                uint32_t cur = 0;
                std::memcpy(&cur, reinterpret_cast<const void*>(rpHolder),
                            sizeof cur);
                if (cur < target) {
                    std::memcpy(reinterpret_cast<void*>(rpHolder), &target,
                                sizeof target);
                    FL_LOG("fl: gnm ring read ptr %u -> %u dwords (written "
                           "%u; instant GPU consumed, L137)",
                           cur, target, written);
                }
            }
        }
    }

    if (!ReadableRange(g_tableCellRuntime, 8)) {
        return;
    }
    uint64_t table = 0;
    std::memcpy(&table, reinterpret_cast<const void*>(g_tableCellRuntime),
                sizeof table);
    if (table == 0) return;
    int slot = 0;
    std::memcpy(&slot, obj + kQoSlot, sizeof slot);
    uint64_t target = 0;
    std::memcpy(&target, obj + kQoTarget, sizeof target);
    const uint64_t cell = table + static_cast<uint64_t>(slot) * 8;
    if (!WritableCounterAddr(cell)) return;
    uint64_t cur = 0;
    std::memcpy(&cur, reinterpret_cast<const void*>(cell), sizeof cur);
    if (cur < target) {
        std::memcpy(reinterpret_cast<void*>(cell), &target, sizeof target);
        FL_LOG("fl: gnm fence-wait table[%d] %lld -> %lld (instant GPU "
               "completion, L133)",
               slot, static_cast<long long>(cur),
               static_cast<long long>(target));
    }
}

}  // namespace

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
    SatisfyFenceWaitContract();
    return 0;  // kicked; the call-site return is not consumed (E66)
}

void GnmQueueProcessPending() {
    if (g_writerRuntime == 0) return;
    const auto* w = reinterpret_cast<const uint64_t*>(g_writerRuntime);
    auto* begin = reinterpret_cast<uint32_t*>(w[0]);
    auto* end = reinterpret_cast<uint32_t*>(w[1]);
    auto* cursor = reinterpret_cast<uint32_t*>(w[2]);
    if (begin != nullptr && cursor > begin && cursor <= end) {
        ExecuteFencePackets(begin, cursor);
    }
    SatisfyFenceWaitContract();
}

namespace {

void TrapHook(const char* module) {
    if (module != nullptr && std::strstr(module, "GnmDriver") != nullptr) {
        GnmQueueProcessPending();
    }
}

}  // namespace

void GnmQueueInstallTrapHook() {
    nids::TrapMap::SetPreRecordHook(&TrapHook);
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
