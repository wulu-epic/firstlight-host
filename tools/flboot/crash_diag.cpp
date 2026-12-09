#include <chrono>
#include "crash_diag.h"

#include <cstdio>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#endif

#include "host/crash_guard.h"
#include "sse4a.h"
#include "host/tp.h"
#include "host/tp_heal.h"
#include "nids/nid_db.h"
#include "nids/nid_derive.h"
#include "nids/import_registry.h"
#include "safe_read.h"

namespace fl::bootdiag {
#ifdef _WIN32
// One unwind step in its own no-unwind function (skill §7: contain the
// blast radius): RtlVirtualUnwind dereferences frame slots unguarded and
// FAULTS on a dying stack - the E34 "second crash" inside the report IS
// this walk faulting, which truncated the chain to one frame. SEH here
// keeps the frames printed so far and stops cleanly. EstablisherFrame
// must be a real out-param: RtlVirtualUnwind WRITES it (NULL = write-0,
// the exact fault signature of the old walk).
static bool StepUnwind(CONTEXT* ctx, DWORD64* imageBase) {
    const uint64_t ip = ctx->Rip;
    __try {
        RUNTIME_FUNCTION* rf =
            RtlLookupFunctionEntry(static_cast<DWORD64>(ip), imageBase, nullptr);
        if (rf == nullptr) {
            // Leaf: its return address is at [rsp].
            MEMORY_BASIC_INFORMATION m{};
            if (ctx->Rsp < 0x10000 ||
                VirtualQuery(reinterpret_cast<const void*>(ctx->Rsp), &m,
                             sizeof m) == 0 ||
                m.State != MEM_COMMIT) {
                return false;
            }
            ctx->Rip = *reinterpret_cast<uint64_t*>(ctx->Rsp);
            ctx->Rsp += 8;
        } else {
            ctx->Rip = 0;
            DWORD64 establisher = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, *imageBase, ip, rf, ctx,
                             nullptr, &establisher, nullptr);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;  // walk faulted on the dying stack; frames so far stand
    }
    return ctx->Rip != 0 && ctx->Rip != ip;
}
#endif

// G7-53: wall-clock seconds since process start (crash timing).
double CrashSeconds() {
    static const std::chrono::steady_clock::time_point t0 =
        std::chrono::steady_clock::now();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0)
        .count();
}

namespace {

bool TryEmulateFsRead(PCONTEXT c, void* tcb);  // defined below

const fl::nids::Registry* g_reg = nullptr;
uint64_t g_tlsTcb = 0;
uint64_t g_loadBias = 0x10000;  // guest vaddr = runtime address - bias (main.cpp kLoadBias)
fl::host::CrashReportGuard g_reportGuard;  // report-once per thread; never
                                           // a report inside a report (E34)


#ifdef _WIN32
// Label a runtime address as "module+0xoff" so stack-slot dumps name
// their frames instead of presenting raw addresses (the slot scan used
// to leave flboot/ucrt frames indistinguishable from guest data).
static std::string DescribeAddr(uint64_t addr) {
    HMODULE mod = nullptr;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCSTR>(addr), &mod)) {
        char g[32];
        std::snprintf(g, sizeof g, "guest:0x%llx",
                      static_cast<unsigned long long>(addr - g_loadBias));
        return g;
    }
    char path[MAX_PATH] = "?";
    GetModuleFileNameA(mod, path, MAX_PATH);
    const char* slash = std::strrchr(path, '\\');
    const char* name = slash != nullptr ? slash + 1 : path;
    char out[96];
    std::snprintf(out, sizeof out, "%s+0x%llx", name,
                  static_cast<unsigned long long>(addr -
                                                  reinterpret_cast<uint64_t>(mod)));
    return out;
}
// Crash forensics: report WHERE the guest died (code + fault address +
// the guest registers at the fault) instead of a silent process death.
// Vectored (first-chance) because the unhandled filter misses deep
// faults such as stack overflows. Identifies WHICH HLE stub faulted by
// matching the faulting address against the registry.
LONG WINAPI CrashFilter(EXCEPTION_POINTERS* ex) {
    CONTEXT* c = ex->ContextRecord;  // handlers may adjust the context
    // BENIGN PASS-THROUGHS (E113/E114): Windows debugger services raise
    // DBG_PRINTEXCEPTION_C (0x4001000a), DBG_PRINTEXCEPTION_WIDE_C
    // (0x40010006) and the thread-name exception (0x406d1388) on every
    // printf/thread churn; the diag's report machinery walked stacks for
    // each one, interleaved hundreds of dump blocks into the run log and
    // drowned the game evidence (g6_pump3). They are not faults and not
    // ours: hand them straight back to the OS dispatch.
    {
        const unsigned long code = ex->ExceptionRecord->ExceptionCode;
        if (code == 0x4001000aul || code == 0x40010006ul ||
            code == 0x406d1388ul) {
            return EXCEPTION_CONTINUE_SEARCH;
        }
        // Gate C (G7-54): SSE4a bit-field instructions (EXTRQ/INSERTQ)
        // are undefined on the Intel host CPU and #UD as 0xC000001D -
        // the PS4's AMD Jaguar CPU has them. Emulate on the CONTEXT and
        // resume; anything else falls through to the real report.
        if (code == 0xC000001Dul &&
            fl::bootdiag::TryEmulateSse4a(ex)) {
            return EXCEPTION_CONTINUE_EXECUTION;
        }
    }
    const char* stub = "?";
    std::string stubInfo;
    char modulePath[MAX_PATH] = "?";
    HMODULE mod = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(c->Rip), &mod)) {
        GetModuleFileNameA(mod, modulePath, MAX_PATH);
    }
    const char* slash = std::strrchr(modulePath, '\\');
    const char* moduleName = slash != nullptr ? slash + 1 : modulePath;
    const uint64_t modBase = reinterpret_cast<uint64_t>(mod);
    const void* accessAddr =
        ex->ExceptionRecord->NumberParameters >= 2
            ? reinterpret_cast<const void*>(ex->ExceptionRecord->ExceptionInformation[1])
            : nullptr;
    const int accessWrite = ex->ExceptionRecord->NumberParameters >= 1
                                ? static_cast<int>(ex->ExceptionRecord->ExceptionInformation[0])
                                : -1;
    if (g_reg != nullptr) {
        for (const auto& key : g_reg->Registered()) {
            const uint64_t fn = reinterpret_cast<uint64_t>(g_reg->Resolve(key));
            if (c->Rip >= fn && c->Rip < fn + 0x800) {
                const std::string nid = fl::nids::NidString11(key.nid);
                stubInfo = key.module + "#" + key.library + "#" + nid;
                stub = stubInfo.c_str();
                break;
            }
        }
    }
    // SELF-HEALING TP RECOVERY: waitable transitions (and likely APC/user
    // callbacks) destroy a wrfsbase-set FS.base on Windows asynchronously,
    // so guest TLS reads (fs:[N]) can fault with a linear address near 0
    // even though every HLE call is shim-restored (nids/tp_shim). When the
    // faulting instruction is FS-prefixed and we own a TCB, re-establish
    // the thread pointer and retry: the fault is spurious by construction.
    // Guard: a NULL/unmapped Rip means the fault is a bad jump target — the
    // code bytes are unreadable and dereferencing them here would replace
    // the real crash with a nested fault in this filter (learned the hard
    // way: a call through a null pointer once masked itself this way).
    const auto ripVal = static_cast<uint64_t>(c->Rip);
    const bool ripReadable = ripVal >= 0x10000 && ripVal < 0x800000000000ull;
    if (ex->ExceptionRecord->ExceptionCode == 0xC0000005ul && ripReadable) {
        const auto* healCode = reinterpret_cast<const unsigned char*>(c->Rip);
        const bool fsPrefixed = fl::host::IsFsPrefixedCode(healCode);
        if (fsPrefixed) {
            // Restore the FAULTING thread's own recorded TCB — never the
            // boot TCB: applying it to a worker made guest TLS reads land
            // in the main thread's slots (the shader-cache NULL-slot
            // crash class). No recorded TCB = a real fault; report it.
            void* healed = fl::host::HealThreadPointer();
            if (healed != nullptr) {
                // LOOP GUARD + VERIFICATION: a wrfsbase-set FS.base can
                // fail to survive the exception resume (observed: one
                // run refaulted `mov rcx, fs:[0]` 49k times while the
                // heal kept claiming success).  Verify the write took
                // and bound same-site retries so a stuck heal reports
                // once instead of spamming.
                static unsigned long heals = 0;
                heals += 1;
                static uint64_t lastRip = 0;
                static unsigned sameSite = 0;
                if (c->Rip == lastRip) {
                    ++sameSite;
                } else {
                    lastRip = c->Rip;
                    sameSite = 0;
                }
                const bool verified =
                    fl::host::GetThreadPointer() == healed;
                if (!verified || sameSite > 8) {
                    // The readback discriminator (E69): a matching
                    // readback with a refaulting retry proves the
                    // EXCEPTION RESUME clobbers FS.base (observed live:
                    // fs_readback==expected but the retry faulted again).
                    // Emulate the fs:[disp] read instead of retrying -
                    // immune to the resume clobber. L126: the emulation
                    // must NOT be gated on `verified`: g165 showed a
                    // thread whose heal writeback itself failed to stick
                    // (fs_readback=0 after the wrfsbase) - emulation
                    // touches no machine state, so it is the right
                    // fallback for BOTH failure shapes.
                    if (TryEmulateFsRead(c, healed)) {
                        return EXCEPTION_CONTINUE_EXECUTION;
                    }
                    std::fprintf(stderr,
                                 "flboot: [tp-heal STUCK] rip=%016llx(g=0x%llx) "
                                 "fs_readback=%p expected=%p sameSite=%u heals=%lu "
                                 "- not retrying; report follows\n",
                                 static_cast<unsigned long long>(c->Rip),
                                 static_cast<unsigned long long>(c->Rip - g_loadBias),
                                 fl::host::GetThreadPointer(), healed, sameSite,
                                 heals);
                    std::fflush(stderr);
                    // fall through to the normal fault report
                } else {
                    if (heals <= 5 || heals % 25 == 0) {
                        std::fprintf(stderr,
                                     "flboot: [tp-heal #%lu] fs access fault at rip=%016llx(g=0x%llx) "
                                     "access=%p; restored tcb=%p tid=%lu%s\n",
                                     heals, static_cast<unsigned long long>(c->Rip),
                                     static_cast<unsigned long long>(c->Rip - g_loadBias),
                                     accessAddr, healed,
                                     static_cast<unsigned long>(GetCurrentThreadId()),
                                     heals == 5 ? " (further heals log every 25th)" : "");
                    }
                    return EXCEPTION_CONTINUE_EXECUTION;  // retry the instruction
                }
            }
        }
    }
    // REPORT ADMISSION (session 28e, E34): a fault inside this report path
    // (unwinding a dying stack) re-entered this vectored filter and the
    // reports recurred down the stack until the process died of the storm.
    // The guard refuses nested and repeat reports for this thread; the
    // refused exception keeps searching and the first report stands.
    const unsigned long reportTid = static_cast<unsigned long>(GetCurrentThreadId());
    if (!g_reportGuard.TryBegin(reportTid)) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    std::fprintf(stderr,
                 "flboot: GUEST CRASH t=%.1fs code=0x%08lx addr=%p rip=%016llx(g=0x%llx) "
                 "rsp=%016llx rax=%016llx rbx=%016llx rcx=%016llx "
                 "rdi=%016llx rsi=%016llx rdx=%016llx "
                 "stub=%s in=%s off=0x%llx access=%s%p tid=%lu\n",
                 CrashSeconds(),
                 ex->ExceptionRecord->ExceptionCode,
                 ex->ExceptionRecord->ExceptionAddress,
                 static_cast<unsigned long long>(c->Rip),
                 static_cast<unsigned long long>(c->Rip - g_loadBias),
                 static_cast<unsigned long long>(c->Rsp),
                 static_cast<unsigned long long>(c->Rax),
                 static_cast<unsigned long long>(c->Rbx),
                 static_cast<unsigned long long>(c->Rcx),
                 static_cast<unsigned long long>(c->Rdi),
                 static_cast<unsigned long long>(c->Rsi),
                 static_cast<unsigned long long>(c->Rdx), stub, moduleName,
                 static_cast<unsigned long long>(c->Rip - modBase),
                 accessWrite == 1 ? "write " : "read ", accessAddr,
                 static_cast<unsigned long>(GetCurrentThreadId()));
    {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<const void*>(c->Rip), &mbi, sizeof mbi) != 0 &&
            mbi.State == MEM_COMMIT) {
        if (ripReadable) {
            std::fprintf(stderr, "flboot: code@rip:");
            // G7 (E113 law): VirtualQuery passed the rip's page, but the
            // 48-byte window (rip-32..rip+16) can cross into an unmapped
            // neighbor page; a corrupted rip region (0x7ffcffffffff) can
            // also race the query. Every byte goes through ReadProcessMemory.
            const auto* code = reinterpret_cast<const unsigned char*>(c->Rip);
            for (int i = -32; i < 16; ++i) {
                unsigned char b = 0;
                SIZE_T got = 0;
                if (ReadProcessMemory(GetCurrentProcess(), code + i, &b, 1,
                                      &got) && got == 1) {
                    std::fprintf(stderr, " %02x", b);
                } else {
                    std::fprintf(stderr, " ??");
                }
            }
            std::fprintf(stderr, "\n");
        }
        }
    }
    // E104 probe (revert with investigation 8): hexdump the driver's
    // host-heap object at rdi/rcx to locate the field holding the baked
    // 0x0000000F00000000-class value, and probe-read at rax.
    {
        auto safeDump = [&](const char* tag, unsigned long long p, unsigned n) {
            if (p < 0x10000 || (p & 0xFFFF000000000000ull) != 0) return;
            MEMORY_BASIC_INFORMATION m{};
            if (VirtualQuery(reinterpret_cast<const void*>(p), &m, sizeof m)) {
                std::fprintf(stderr,
                             "flboot: dump %s @%016llx [state=%lx type=%lx "
                             "prot=%lx regionbase=%016llx]",
                             tag, p, m.State, m.Type, m.Protect,
                             (unsigned long long)(uintptr_t)m.AllocationBase);
            } else {
                std::fprintf(stderr, "flboot: dump %s @%016llx [query failed]",
                             tag, p);
            }
            __try {
                const auto* b = reinterpret_cast<const unsigned char*>(p);
                for (unsigned i = 0; i < n; ++i) {
                    if (i % 8 == 0) std::fprintf(stderr, "\nflboot:   +%03u:", i);
                    std::fprintf(stderr, " %02x", b[i]);
                }
                std::fprintf(stderr, "\n");
            } __except (1) {
                std::fprintf(stderr, " unreadable\n");
            }
            std::fflush(stderr);
        };
        safeDump("rdi(rcx-obj)", c->Rdi, 0x300);
        safeDump("rbx", c->Rbx, 0x100);
        safeDump("rax-field", c->Rax, 0x40);
    }
    std::fprintf(stderr, "flboot: fsbase now=%016llx tcb=%016llx tid=%lu\n",
                 static_cast<unsigned long long>(
                     reinterpret_cast<uint64_t>(fl::host::GetThreadPointer())),
                 static_cast<unsigned long long>(g_tlsTcb),
                 static_cast<unsigned long>(GetCurrentThreadId()));
    // TLS slot state (the game's per-thread objects at TCB-32/-16/-24/-48)
    // and the runtime offset table — splits "init never ran" from "reader
    // computed a different address" when the NULL-slot class fires.
    if (g_tlsTcb != 0) {
        const auto* t = reinterpret_cast<const uint64_t*>(g_tlsTcb);
        std::fprintf(stderr,
                     "flboot: tls slots @tcb: -32=%016llx -16=%016llx "
                     "-24=%016llx -48=%016llx\n",
                     static_cast<unsigned long long>(t[-4]),
                     static_cast<unsigned long long>(t[-2]),
                     static_cast<unsigned long long>(t[-3]),
                     static_cast<unsigned long long>(t[-6]));
    }
    std::fprintf(stderr, "flboot: stack slots:");
    const auto* slot = reinterpret_cast<const uint64_t*>(c->Rsp);
    // L141: raw window below/around rsp - the symbolized walk mis-attributes
    // folded code, so the first frames' raw return chain is the ground truth.
    std::fprintf(stderr, "\nflboot: rsp-window:");
    {
        const auto* w = reinterpret_cast<const uint64_t*>(
            (c->Rsp - 0x20) & ~7ull);
        for (int i = 0; i < 40; ++i) {
            uint64_t v = 0;
            if (!fl::bootdiag::SafeReadU64(
                    reinterpret_cast<uint64_t>(w + i), &v)) {
                break;  // past the region end: stop (E113/G6-24)
            }
            std::fprintf(stderr, " %016llx",
                         static_cast<unsigned long long>(v));
        }
    }
    std::fprintf(stderr, "\nflboot: stack slots:");
    for (int i = 0; i < 24; ++i) {
        uint64_t v = 0;
        if (!fl::bootdiag::SafeReadU64(
                reinterpret_cast<uint64_t>(slot + i), &v)) {
            break;
        }
        std::fprintf(stderr, " %016llx[%s]",
                     static_cast<unsigned long long>(v),
                     DescribeAddr(v).c_str());
    }
    std::fprintf(stderr, "\nflboot: guest rets:");
    for (int i = 0; i < 200; ++i) {
        uint64_t v = 0;
        if (!fl::bootdiag::SafeReadU64(
                reinterpret_cast<uint64_t>(slot + i), &v)) {
            break;
        }
        if (v >= 0x20000 && v < 0x9000000) {
            std::fprintf(stderr, " %016llx(+%d)",
                         static_cast<unsigned long long>(v - g_loadBias), i);
        }
    }
    std::fprintf(stderr, "\nflboot: unwind:");
    {
        CONTEXT ctxCopy = *c;
        DWORD64 imageBase = 0;
        for (int frame = 0; frame < 24; ++frame) {
            const uint64_t ip = ctxCopy.Rip;
            const HMODULE hm = reinterpret_cast<HMODULE>(
                RtlPcToFileHeader(reinterpret_cast<void*>(ip),
                                  reinterpret_cast<void**>(&imageBase)));
            char modName[64] = "?";
            if (hm != nullptr) {
                GetModuleBaseNameA(GetCurrentProcess(), hm, modName, sizeof modName);
            }
            std::fprintf(stderr, " %s+0x%llx", modName,
                         static_cast<unsigned long long>(ip - imageBase));
            if (!StepUnwind(&ctxCopy, &imageBase)) {
                std::fprintf(stderr, " <walk-stop>");
                break;
            }
        }
        std::fprintf(stderr, "\n");
    }
    std::fflush(stderr);
    g_reportGuard.Finish(reportTid);
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

// Emulate `mov r64/r32, fs:[disp32]` in the exception handler (E69:
// the exception resume clobbers a wrfsbase-set FS.base, proven by the
// readback discriminator, so a plain retry can refault forever).
// Pattern: 64 [REX] 8B ModRM(mod=00,rm=100) SIB=0x25 disp32.
// The result is read from the REAL TCB memory at tcb+disp, so the
// emulation is faithful even for fields beyond the self-pointer.
bool TryEmulateFsRead(PCONTEXT c, void* tcb) {
    const auto* b = reinterpret_cast<const unsigned char*>(c->Rip);
    int i = 0;
    if (b[i] != 0x64) return false;  // fs prefix
    ++i;
    unsigned rex = 0;
    if ((b[i] & 0xF0) == 0x40) {
        rex = b[i];
        ++i;
    }
    if (b[i] != 0x8B) return false;  // mov r, r/m
    ++i;
    const unsigned modrm = b[i];
    if ((modrm & 0xC7) != 0x04) return false;  // mod=00, rm=100 (SIB)
    ++i;
    if (b[i] != 0x25) return false;  // SIB: base=disp32, index=none
    ++i;
    int32_t disp = 0;
    std::memcpy(&disp, b + i, sizeof(disp));
    i += 4;
    uint64_t value = 0;
    __try {
        if (rex & 0x08) {  // REX.W: 64-bit read
            value = *reinterpret_cast<const uint64_t*>(
                reinterpret_cast<uintptr_t>(tcb) + disp);
        } else {  // 32-bit mov zero-extends
            value = *reinterpret_cast<const uint32_t*>(
                reinterpret_cast<uintptr_t>(tcb) + disp);
        }
    } __except (1) {
        return false;
    }
    const unsigned reg = ((modrm >> 3) & 7) | ((rex & 0x04) ? 8 : 0);
    switch (reg) {
        case 0: c->Rax = value; break;
        case 1: c->Rcx = value; break;
        case 2: c->Rdx = value; break;
        case 3: c->Rbx = value; break;
        case 4: c->Rsp = value; break;
        case 5: c->Rbp = value; break;
        case 6: c->Rsi = value; break;
        case 7: c->Rdi = value; break;
        case 8: c->R8 = value; break;
        case 9: c->R9 = value; break;
        case 10: c->R10 = value; break;
        case 11: c->R11 = value; break;
        case 12: c->R12 = value; break;
        case 13: c->R13 = value; break;
        case 14: c->R14 = value; break;
        case 15: c->R15 = value; break;
    }
    c->Rip += i;
    return true;
}

}  // namespace

void InstallCrashFilter(const fl::nids::Registry* reg, uint64_t tlsTcb,
                        uint64_t loadBias) {
    fl::bootdiag::SetSse4aLoadBias(loadBias);
    g_reg = reg;
    g_tlsTcb = tlsTcb;
    g_loadBias = loadBias;
#ifdef _WIN32
    AddVectoredExceptionHandler(1, &CrashFilter);  // first-chance (deep faults)
    SetUnhandledExceptionFilter(&CrashFilter);     // last resort
#endif
}

}  // namespace fl::bootdiag
