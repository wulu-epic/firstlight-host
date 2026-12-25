#include "thread_dump.h"

#ifdef _WIN32

#include <windows.h>
#include <tlhelp32.h>

#include <cstdio>
#include <string>
#include <vector>

#include <dbghelp.h>

#include "nids/import_registry.h"
#include "nids/nid_derive.h"
#include "safe_read.h"

namespace fl::bootdiag {
namespace {

const fl::nids::Registry* g_reg = nullptr;

std::string StubAt(const fl::nids::Registry* reg, uint64_t addr) {
    if (reg == nullptr) return {};
    for (const auto& key : reg->Registered()) {
        const uint64_t fn = reinterpret_cast<uint64_t>(reg->Resolve(key));
        if (addr >= fn && addr < fn + 0x800) {
            return key.module + "#" + key.library + "#" +
                   fl::nids::NidString11(key.nid);
        }
    }
    return {};
}

// POD-only (no unwinding): __try is legal here under clang-cl.
// G6-24: SafeReadSlots/SafeReadU64 moved to tools/flboot/safe_read.h
// (ReadProcessMemory-based, fault-free) - the SEH version's vectorized
// copy killed the process when the read fault nested inside exception
// dispatch (g6_pump9).

// G12-151: stack capture depth. 96 slots (768 bytes) never reached the
// flboot caller frames in the g12_thdump_run1 park dump (the main thread
// sat deep in vendor DLLs); 512 slots (4 KiB) covers the deep-call case.
// Prefix-tolerant: a guard page at the stack's committed end stops the
// walk without losing the earlier slots (SafeReadSlots is all-or-nothing).
constexpr int kStackSlots = 512;
constexpr DWORD kuPathMax = 1024;

// Guest code range (non-PIE image at kLoadBias=0x10000 + entry code).
constexpr uint64_t kGuestLo = 0x11000;
constexpr uint64_t kGuestHi = 0x11000 + 0x1000000;

// The frame-loop wait spin (guest 0x60bb40: rdtsc backoff) - a thread
// parked here is in `while (tbl[slot] < target) spin(0x32)`, decoded at
// guest 0x239190: slot=[r12+0x124], target=[r12+0x130], tbl=*r13.
constexpr uint64_t kWaitSpinLo = 0x61bb00;
constexpr uint64_t kWaitSpinHi = 0x61bc00;

// L128: the NAL scanner's start-code scan loop (guest FUN_002ff5c0,
// host 0x30f5e0-0x30f680): a thread resident here is scanning bytes
// at [r11]/[r11+1]/[r11+2] with a jbe back-edge. g166 showed a thread
// resident across 34 samples = the read-freeze suspect. Dump the scan
// registers (r11 = the cursor, rbx = the base, r9/r10 = the end/limit
// candidates) plus the bytes at the cursor.
constexpr uint64_t kNalScanLo = 0x30f5e0;
constexpr uint64_t kNalScanHi = 0x30f680;

// G6-24: moved to tools/flboot/safe_read.h.

// G12-151: name the file/pipe a blocked-in-syscall thread is writing.
// The Zw* stub moves rcx (the first syscall argument - the HANDLE) into
// r10 before the syscall, so a thread blocked inside ZwWriteFile/
// ZwReadFile carries the target handle in r10. Resolve it read-only:
// duplicate our own process's handle and ask for its type/name. Any
// failure (not a handle, not a file/pipe) degrades to a short type code.
std::string DescribeHandle(uint64_t raw) {
    if (raw == 0 || raw == ~0ull) return {};
    const HANDLE h = reinterpret_cast<HANDLE>(static_cast<uintptr_t>(raw));
    HANDLE dup = nullptr;
    if (!DuplicateHandle(GetCurrentProcess(), h, GetCurrentProcess(), &dup,
                         0, FALSE, DUPLICATE_SAME_ACCESS))
        return {};
    std::string out;
    switch (GetFileType(dup) & 0xf) {
        case FILE_TYPE_DISK: out = "disk"; break;
        case FILE_TYPE_CHAR: out = "char"; break;
        case FILE_TYPE_PIPE: out = "pipe"; break;
        default: out = "unknown"; break;
    }
    wchar_t path[kuPathMax]{};
    const DWORD n = GetFinalPathNameByHandleW(dup, path, kuPathMax, 0);
    if (n > 0 && n < kuPathMax) {
        char narrow[kuPathMax]{};
        const int m = WideCharToMultiByte(CP_UTF8, 0, path, -1, narrow,
                                          sizeof(narrow), nullptr, nullptr);
        if (m > 0) out += std::string(" ") + narrow;
    }
    CloseHandle(dup);
    return out;
}

// G12-151: print the loaded module list once per process, so dumped
// stack slots that point into non-system DLLs (the 0x7ffb5xxxxxxxx
// vendor frames) classify exactly, offline.
void DumpModuleList() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if (snap == INVALID_HANDLE_VALUE) return;
    MODULEENTRY32W me{};
    me.dwSize = sizeof(me);
    if (Module32FirstW(snap, &me)) {
        do {
            char name[512]{};
            WideCharToMultiByte(CP_UTF8, 0, me.szModule, -1, name,
                                sizeof(name), nullptr, nullptr);
            std::fprintf(stderr, "watchdog: module base=0x%p size=0x%lx %s\n",
                         static_cast<void*>(me.modBaseAddr),
                         static_cast<unsigned long>(me.modBaseSize), name);
        } while (Module32NextW(snap, &me));
    }
    CloseHandle(snap);
}

void DumpThread(HANDLE th, DWORD tid) {
    if (tid == GetCurrentThreadId()) {
        std::fprintf(stderr, "watchdog:   tid %lu = the calling thread (not suspended)\n",
                     static_cast<unsigned long>(tid));
        return;
    }
    if (SuspendThread(th) == static_cast<DWORD>(-1)) return;
    CONTEXT ctx{};
    ctx.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
    if (!GetThreadContext(th, &ctx)) {
        ResumeThread(th);
        return;
    }
    const uint64_t rip = ctx.Rip;
    const uint64_t rsp = ctx.Rsp;
    // Capture only the context and raw stack while suspended. Formatting,
    // symbol lookup, and stderr output must happen after resume: the target
    // may own a CRT/heap lock that the watchdog would otherwise wait on.
    // G12-151: prefix-tolerant deep capture (see kStackSlots).
    static std::vector<uint64_t> slots(static_cast<size_t>(kStackSlots), 0);
    int haveCount = 0;
    while (haveCount < kStackSlots &&
           SafeReadU64(rsp + static_cast<uint64_t>(haveCount) * sizeof(uint64_t),
                       &slots[static_cast<size_t>(haveCount)])) {
        ++haveCount;
    }
    // G12-451: real x64 unwind walk (STACKFRAME64 uses the PE unwind data,
    // no PDB needed) - raw slots held stale frames, this gives the true
    // return chain. Capture frame PCs while suspended, print after resume.
    static std::vector<uint64_t> walkPcs;
    walkPcs.clear();
    {
        CONTEXT wctx = ctx;
        wctx.ContextFlags = CONTEXT_FULL;
        STACKFRAME64 sf{};
        sf.AddrPC.Mode = AddrModeFlat;
        sf.AddrPC.Offset = ctx.Rip;
        sf.AddrFrame.Mode = AddrModeFlat;
        sf.AddrFrame.Offset = ctx.Rbp;
        sf.AddrStack.Mode = AddrModeFlat;
        sf.AddrStack.Offset = ctx.Rsp;
        const HANDLE proc = GetCurrentProcess();
        for (int f = 0; f < 24; ++f) {
            if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, proc, th, &sf, &wctx,
                             nullptr, SymFunctionTableAccess64,
                             SymGetModuleBase64, nullptr))
                break;
            if (sf.AddrPC.Offset == 0) break;
            walkPcs.push_back(sf.AddrPC.Offset);
        }
    }
    ResumeThread(th);
    // Print the unwound chain: module+offset always, symbol name when a
    // PDB is available for the module.
    {
        static std::vector<MODULEENTRY32W> mods;
        if (mods.empty()) {
            HANDLE msnap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,
                                                    GetCurrentProcessId());
            if (msnap != INVALID_HANDLE_VALUE) {
                MODULEENTRY32W me2{};
                me2.dwSize = sizeof(me2);
                if (Module32FirstW(msnap, &me2)) {
                    do {
                        mods.push_back(me2);
                    } while (Module32NextW(msnap, &me2));
                }
                CloseHandle(msnap);
            }
        }
        int fi = 0;
        for (const uint64_t pc : walkPcs) {
            const char* mod = nullptr;
            uint64_t mb = 0;
            for (const auto& m : mods) {
                const uint64_t base = reinterpret_cast<uint64_t>(m.modBaseAddr);
                if (pc >= base && pc < base + m.modBaseSize) {
                    mod = nullptr;
                    static char nameBuf[256];
                    WideCharToMultiByte(CP_UTF8, 0, m.szModule, -1, nameBuf,
                                        sizeof(nameBuf), nullptr, nullptr);
                    mod = nameBuf;
                    mb = base;
                    break;
                }
            }
            if (mod != nullptr) {
                std::fprintf(stderr, "watchdog:   frame[%02d] pc=0x%llx %s+0x%llx",
                             fi, static_cast<unsigned long long>(pc), mod,
                             static_cast<unsigned long long>(pc - mb));
            } else {
                std::fprintf(stderr, "watchdog:   frame[%02d] pc=0x%llx",
                             fi, static_cast<unsigned long long>(pc));
            }
            char symBuf[sizeof(SYMBOL_INFO) + 256]{};
            SYMBOL_INFO* si = reinterpret_cast<SYMBOL_INFO*>(symBuf);
            si->SizeOfStruct = sizeof(SYMBOL_INFO);
            si->MaxNameLen = 255;
            DWORD64 disp = 0;
            if (SymFromAddr(GetCurrentProcess(), pc, &disp, si)) {
                std::fprintf(stderr, "  %s+0x%llx", si->Name,
                             static_cast<unsigned long long>(disp));
            }
            std::fprintf(stderr, "\n");
            ++fi;
        }
    }
    // Wait-state introspection (frame-loop stall analysis): when the
    // thread is in the decoded wait spin, dump slot/target + the
    // counter table entries - the exact discriminator for what the
    // loop is waiting on.
    if (rip >= kNalScanLo && rip < kNalScanHi) {
        std::fprintf(stderr,
                     "watchdog:   NALSCAN cursor=0x%llx base=0x%llx "
                     "rax=0x%llx rdx=0x%llx r8=0x%llx r9=0x%llx r10=0x%llx r14=0x%llx r15=0x%llx "
                     "rdi=0x%llx rsi=0x%llx rcx=0x%llx\n",
                     static_cast<unsigned long long>(ctx.R11),
                     static_cast<unsigned long long>(ctx.Rbx),
                     static_cast<unsigned long long>(ctx.Rax),
                     static_cast<unsigned long long>(ctx.Rdx),
                     static_cast<unsigned long long>(ctx.R8),
                     static_cast<unsigned long long>(ctx.R9),
                     static_cast<unsigned long long>(ctx.R10),
                     static_cast<unsigned long long>(ctx.R14),
                     static_cast<unsigned long long>(ctx.R15),
                     static_cast<unsigned long long>(ctx.Rdi),
                     static_cast<unsigned long long>(ctx.Rsi),
                     static_cast<unsigned long long>(ctx.Rcx));
        uint64_t v = 0;
        if (SafeReadU64(ctx.R11, &v)) {
            std::fprintf(stderr, "watchdog:   NALSCAN [cursor]=0x%016llx\n",
                         static_cast<unsigned long long>(v));
        } else {
            std::fprintf(stderr, "watchdog:   NALSCAN [cursor] unreadable\n");
        }
    }
    if (rip >= kWaitSpinLo && rip < kWaitSpinHi) {
        uint64_t slot = 0, target = 0, tbl = 0, obj = ctx.R12;
        const bool gotSlot = SafeReadU64(obj + 0x124, &slot);
        const bool gotTarget = SafeReadU64(obj + 0x130, &target);
        const bool gotTbl = SafeReadU64(ctx.R13, &tbl);
        std::fprintf(stderr,
                     "watchdog:   WAITSPIN obj=0x%llx slot=%lld(u64@0x%llx) "
                     "target=%lld(u64@0x%llx) tblptr=0x%llx\n",
                     static_cast<unsigned long long>(obj),
                     static_cast<long long>(gotSlot ? slot : -1),
                     static_cast<unsigned long long>(obj + 0x124),
                     static_cast<long long>(gotTarget ? target : -1),
                     static_cast<unsigned long long>(obj + 0x130),
                     static_cast<unsigned long long>(gotTbl ? tbl : 0));
        if (gotTbl && tbl != 0) {
            for (int i = 0; i < 6; ++i) {
                uint64_t v = 0;
                if (SafeReadU64(tbl + i * 8, &v)) {
                    std::fprintf(stderr, "watchdog:     tbl[%d]=%lld\n", i,
                                 static_cast<long long>(v));
                }
            }
        }
        // L137: the ring-submit spin (FUN_0018da50 @0x18dc3a) waits for
        // the GPU ring read pointer **(int**)(obj+0x1ba0) to come within
        // 7 dwords of the write cursor.  Dump the whole ring-management
        // block (+0x1b70..+0x1bf0) + the read-pointer deref.
        for (int i = 0x36e; i <= 0x37e; ++i) {
            uint64_t v = 0;
            if (SafeReadU64(obj + i * 8, &v) && v != 0) {
                std::fprintf(stderr, "watchdog:   qring[+%x]=0x%llx\n", i * 8,
                             static_cast<unsigned long long>(v));
            }
        }
        uint64_t rpHolder = 0;
        if (SafeReadU64(obj + 0x1ba0, &rpHolder) && rpHolder != 0) {
            uint64_t rp = 0;
            if (SafeReadU64(rpHolder, &rp)) {
                std::fprintf(stderr,
                             "watchdog:   QRING rpHolder=0x%llx gpuRead=%u\n",
                             static_cast<unsigned long long>(rpHolder),
                             static_cast<unsigned>(rp));
                // G12-152: the PENDING region [fetch, written) of ring B
                // (obj+0x1bb0 base, +0x1bc0 cursor, +0x1be8 cap) - frame
                // N+1's unconsumed submission sits there at the park.
                uint64_t ringBBase = 0, ringBCur = 0, capTmp = 0;
                uint32_t capDwords = 0x2000;
                if (SafeReadU64(obj + 0x1bb0, &ringBBase) &&
                    SafeReadU64(obj + 0x1bc0, &ringBCur) &&
                    SafeReadU64(obj + 0x1be8, &capTmp) &&
                    ringBBase != 0 && ringBCur > ringBBase &&
                    ringBCur - ringBBase < 0x100000) {
                    capDwords = static_cast<uint32_t>(capTmp);
                    if (capDwords < 16) capDwords = 0x2000;
                    const uint32_t written =
                        static_cast<uint32_t>((ringBCur - ringBBase) >> 2);
                    // The L138 contract keeps fetch = (written + cap - 8)
                    // mod cap; the REAL guest fetch pointer is *rpHolder.
                    const uint32_t fetch = static_cast<uint32_t>(rp);
                    std::fprintf(stderr,
                                 "watchdog:   QRING pending fetch=%u written=%u cap=%u\n",
                                 fetch, written,
                                 static_cast<unsigned>(capTmp));
                    int pshown = 0;
                    for (uint32_t k = fetch;
                         k != written && pshown < 256;
                         k = (k + 1) % capDwords, ++pshown) {
                        uint64_t w = 0;
                        if (!SafeReadU64(ringBBase + k * 4ull, &w)) break;
                        if ((pshown % 8) == 0) {
                            std::fprintf(stderr, "watchdog:     pend[%03u]:", k);
                        }
                        std::fprintf(stderr, " %08llx",
                                     static_cast<unsigned long long>(
                                         static_cast<uint32_t>(w)));
                        if ((pshown % 8) == 7) std::fprintf(stderr, "\n");
                    }
                    if ((pshown % 8) != 0) std::fprintf(stderr, "\n");
                }
            }
        }
        // G12-152: the frame-loop wait polls tbl[*r13] at slot r14 (the
        // park observation: tblptr=0xed558000, r14=446, all-zero table).
        // Dump the r14 slot and every nonzero slot (bounded) - the
        // discriminating view of WHICH completions ever landed.
        {
            uint64_t tblPtr = 0;
            if (SafeReadU64(ctx.R13, &tblPtr) && tblPtr != 0 &&
                tblPtr > 0x10000) {
                const uint32_t slotIdx = static_cast<uint32_t>(ctx.R14);
                uint64_t slotVal = 0;
                const bool ok =
                    SafeReadU64(tblPtr + static_cast<uint64_t>(slotIdx) * 8,
                                &slotVal);
                std::fprintf(stderr,
                             "watchdog:   WAITTBL tbl=0x%llx slot(r14)=%u "
                             "val=%lld (readable=%d)\n",
                             static_cast<unsigned long long>(tblPtr), slotIdx,
                             static_cast<long long>(ok ? slotVal : -1),
                             ok ? 1 : 0);
                int nz = 0;
                for (int i = 0; i < 1024 && nz < 16; ++i) {
                    uint64_t v = 0;
                    if (!SafeReadU64(tblPtr + i * 8, &v)) break;
                    if (v != 0) {
                        std::fprintf(stderr,
                                     "watchdog:     tbl[%d]=%lld\n", i,
                                     static_cast<long long>(v));
                        ++nz;
                    }
                }
            }
        }
        // Frame command-buffer dump: the counter-writing event packets
        // (0xc0044700 family) are emitted into the FRAME's cmd-buffer
        // writer at [obj+0x1dca0]+8, not the queue ring.
        // Queue-object field dump: find the frame cmd-buffer writers
        // (the kick's ringUsedDwords/mainUsedDwords imply a second
        // writer alongside the ring writer at +0x10).
        for (int i = 0; i < 16; ++i) {
            uint64_t v = 0;
            if (SafeReadU64(0x7FAA3A0ull + i * 8, &v) && v != 0) {
                std::fprintf(stderr, "watchdog:   qobj[+%02x]=0x%llx\n", i * 8,
                             static_cast<unsigned long long>(v));
            }
        }
        // L132: locate the completion-counter table's field - dump the
        // deep region the fence-wait reads (slot@+0x124, target@+0x130;
        // the table = *r13 must come from one of these fields).
        for (int i = 20; i < 44; ++i) {
            uint64_t v = 0;
            if (SafeReadU64(0x7FAA3A0ull + i * 8, &v) && v != 0) {
                std::fprintf(stderr, "watchdog:   qdeep[+%03x]=0x%llx\n",
                             i * 8, static_cast<unsigned long long>(v));
            }
        }
        uint64_t fobj = 0, fbegin = 0, fcursor = 0;
        if (SafeReadU64(obj + 0x1dca0, &fobj) && fobj != 0 &&
            SafeReadU64(fobj + 8 + 0x00, &fbegin) &&
            SafeReadU64(fobj + 8 + 0x10, &fcursor) && fcursor > fbegin &&
            fcursor - fbegin < 0x20000) {
            std::fprintf(stderr,
                         "watchdog:   FRAMECB writer=0x%llx [0x%llx, 0x%llx) "
                         "%llu bytes\n",
                         static_cast<unsigned long long>(fobj + 8),
                         static_cast<unsigned long long>(fbegin),
                         static_cast<unsigned long long>(fcursor),
                         static_cast<unsigned long long>(fcursor - fbegin));
            int fshown = 0;
            for (uint64_t a = fbegin; a + 4 <= fcursor && fshown < 4096; a += 4) {
                uint64_t w = 0;
                if (!SafeReadU64(a, &w)) break;
                if ((fshown % 8) == 0) {
                    std::fprintf(stderr, "watchdog:     %04x:", fshown * 4);
                }
                std::fprintf(stderr, " %08x", static_cast<uint32_t>(w));
                if ((fshown % 8) == 7) std::fprintf(stderr, "\n");
                ++fshown;
            }
            if ((fshown % 8) != 0) std::fprintf(stderr, "\n");
        }
        // Ring packet scan: the stall moment is the right time to see
        // what packet families wrote (or failed to write) the counters.
        // Writer object at guest 0x7F9A3A0+0x10 = RUNTIME 0x7FAA3B0
        // (data-segment objects map at guest+0x10000, like the code):
        // begin@+0 end@+8 cursor@+0x10.
        uint64_t begin = 0, cursor = 0;
        const uint64_t writer = 0x7FAA3B0ull;
        if (SafeReadU64(writer + 0x00, &begin) &&
            SafeReadU64(writer + 0x10, &cursor) && cursor > begin &&
            cursor - begin < 0x100000) {
            std::fprintf(stderr,
                         "watchdog:   RING [0x%llx, 0x%llx) %llu bytes\n",
                         static_cast<unsigned long long>(begin),
                         static_cast<unsigned long long>(cursor),
                         static_cast<unsigned long long>(cursor - begin));
            int shown = 0;
            // Raw dword dump (E67: decode packet layouts by hand from
            // bytes, never from a guessed size field).
            for (uint64_t a = begin; a + 4 <= cursor && shown < 4096; a += 4) {
                uint64_t w = 0;
                if (!SafeReadU64(a, &w)) break;
                if ((shown % 8) == 0) {
                    std::fprintf(stderr, "watchdog:     %04x:", shown * 4);
                }
                std::fprintf(stderr, " %08x", static_cast<uint32_t>(w));
                if ((shown % 8) == 7) std::fprintf(stderr, "\n");
                ++shown;
            }
            if ((shown % 8) != 0) std::fprintf(stderr, "\n");
        }
    }
    const std::string stub = StubAt(g_reg, rip);
    char line[256];
    std::snprintf(line, sizeof(line), "watchdog: tid=%lu rip=0x%llx rsp=0x%llx %s",
                  static_cast<unsigned long>(tid),
                  static_cast<unsigned long long>(rip),
                  static_cast<unsigned long long>(rsp),
                  stub.empty() ? "" : ("stub=" + stub).c_str());
    std::fprintf(stderr, "%s\n", line);
    // G12-151: the full integer context. For a thread blocked inside a
    // Zw* syscall stub, r10 holds the stub's first argument (the HANDLE
    // for ZwWriteFile/ZwReadFile) - DescribeHandle names it.
    std::fprintf(stderr,
                 "watchdog:   ctx rax=%016llx rbx=%016llx rcx=%016llx rdx=%016llx "
                 "r8=%016llx r9=%016llx r10=%016llx r11=%016llx\n",
                 static_cast<unsigned long long>(ctx.Rax),
                 static_cast<unsigned long long>(ctx.Rbx),
                 static_cast<unsigned long long>(ctx.Rcx),
                 static_cast<unsigned long long>(ctx.Rdx),
                 static_cast<unsigned long long>(ctx.R8),
                 static_cast<unsigned long long>(ctx.R9),
                 static_cast<unsigned long long>(ctx.R10),
                 static_cast<unsigned long long>(ctx.R11));
    std::fprintf(stderr,
                 "watchdog:   ctx rdi=%016llx rsi=%016llx rbp=%016llx r12=%016llx "
                 "r13=%016llx r14=%016llx r15=%016llx\n",
                 static_cast<unsigned long long>(ctx.Rdi),
                 static_cast<unsigned long long>(ctx.Rsi),
                 static_cast<unsigned long long>(ctx.Rbp),
                 static_cast<unsigned long long>(ctx.R12),
                 static_cast<unsigned long long>(ctx.R13),
                 static_cast<unsigned long long>(ctx.R14),
                 static_cast<unsigned long long>(ctx.R15));
    {
        const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        if (ntdll != nullptr) {
            const uint64_t nbase = reinterpret_cast<uint64_t>(ntdll);
            if (rip >= nbase && rip < nbase + 0x200000) {
                const std::string desc = DescribeHandle(ctx.R10);
                if (!desc.empty()) {
                    std::fprintf(stderr, "watchdog:   sysobj r10->%s\n", desc.c_str());
                }
            }
        }
    }
    // Stack-slot scan for stub / guest return addresses (guarded reads).
    // L74: raw slot block first (identifies HLE-internal waits that carry no
    // stub symbol - the registry-consumer hunt needed this).
    if (haveCount > 0) {
        for (int i = 0; i < haveCount; i += 8) {
            std::fprintf(stderr, "watchdog:     raw[%02d]:", i);
            for (int j = 0; j < 8 && i + j < haveCount; ++j)
                std::fprintf(stderr, " %016llx",
                             static_cast<unsigned long long>(slots[static_cast<size_t>(i + j)]));
            std::fprintf(stderr, "\n");
        }
        for (int i = 0; i < haveCount; ++i) {
            const std::string at = StubAt(g_reg, slots[i]);
            if (!at.empty()) {
                std::fprintf(stderr, "watchdog:   stack[%d]=0x%llx -> %s\n", i,
                             static_cast<unsigned long long>(slots[i]), at.c_str());
            } else if (slots[i] >= kGuestLo && slots[i] < kGuestHi) {
                std::fprintf(stderr, "watchdog:   stack[%d]=0x%llx -> guest+0x%llx\n", i,
                             static_cast<unsigned long long>(slots[i]),
                             static_cast<unsigned long long>(slots[i] - 0x10000));
            }
        }
    } else {
        std::fprintf(stderr, "watchdog:   stack scan empty (first slot unreadable)\n");
    }
}

void DumpAllThreads() {
    const DWORD pid = GetCurrentProcessId();
    // G12-451: dbghelp symbol/module tracking for StackWalk64 frames.
    static bool symsInit = false;
    if (!symsInit) {
        SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS |
                      SYMOPT_LOAD_LINES);
        symsInit = SymInitialize(GetCurrentProcess(), nullptr, TRUE) != 0;
    }
    // L108: print the host module base once per dump so offline map-based
    // symbolization of raw stack slots is possible (ASLR).
    static bool basePrinted = false;
    if (!basePrinted) {
        basePrinted = true;
        std::fprintf(stderr, "watchdog: hostBase=0x%llx\n",
                     reinterpret_cast<unsigned long long>(
                         GetModuleHandleW(nullptr)));
    }
    // G12-151: every module (base + size + name) so vendor-DLL stack
    // frames classify exactly offline. EVERY dump: the GPU driver DLLs
    // load lazily at first present, so the first dump's list missed them
    // (g12_thdump2_run1: 47 modules, no nv*/vulkan-1).
    DumpModuleList();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    THREADENTRY32 te{};
    te.dwSize = sizeof(te);
    if (Thread32First(snap, &te)) {
        do {
            if (te.th32OwnerProcessID != pid) continue;
            HANDLE th = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT |
                                       THREAD_QUERY_INFORMATION,
                                   FALSE, te.th32ThreadID);
            if (th == nullptr) continue;
            DumpThread(th, te.th32ThreadID);
            CloseHandle(th);
        } while (Thread32Next(snap, &te));
    }
    CloseHandle(snap);
    std::fflush(stderr);
}

DWORD WINAPI WatchdogMain(LPVOID param) {
    const unsigned seconds = *static_cast<unsigned*>(param);
    for (;;) {
        Sleep(seconds * 1000u);
        std::fprintf(stderr, "watchdog: ---- thread sample ----\n");
        DumpAllThreads();
    }
    return 0;
}

}  // namespace

void DumpThreadsNow() { DumpAllThreads(); }

std::string ResolveStub(uint64_t addr) { return StubAt(g_reg, addr); }

// Names the HLE stub whose function pointer is `realFn` - i.e. the target
// a tp-shim thunk embeds at +0x0c. Empty when no registered stub matches.
std::string NameStubTarget(uint64_t realFn) {
    if (g_reg == nullptr) return {};
    for (const auto& key : g_reg->Registered()) {
        if (reinterpret_cast<uint64_t>(g_reg->Resolve(key)) == realFn) {
            return key.module + "#" + key.library + "#" +
                   fl::nids::NidString11(key.nid);
        }
    }
    return {};
}

void StartWatchdog(const fl::nids::Registry* reg, unsigned seconds) {
    if (seconds == 0) return;
    g_reg = reg;
    static unsigned g_seconds;
    g_seconds = seconds;
    CreateThread(nullptr, 0, &WatchdogMain, &g_seconds, 0, nullptr);
}

}  // namespace fl::bootdiag

#else  // !_WIN32

namespace fl::bootdiag {
void StartWatchdog(const fl::nids::Registry*, unsigned) {}
}  // namespace fl::bootdiag

#endif
