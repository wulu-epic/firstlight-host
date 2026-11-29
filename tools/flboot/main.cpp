// flboot — DEV-ONLY real-eboot smoke (never ships game data; reads the
// user's own extracted eboot.bin at runtime, ADR-004).
//
// Maps the real eboot into the host process, resolves its SCE imports
// against the HLE registry, routes UNRESOLVED imports to trap stubs that
// log the called import and its register arguments (ADR-006 call-site
// evidence — this pins the Fios2 ABI and every unverified shape), sets up
// TLS + the TCB, and transfers control to the guest entry per the
// kernel-style contract. The game runs natively until it calls trapped
// imports (or exits).
//
// Usage: flboot <path-to-eboot.bin> [--max-traps N]
#include <csetjmp>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "base/sysv.h"
#include "elf/elf_image.h"
#include "elf/self_image.h"
#include "hle/libc_all.h"
#include "hle/libc_internal_math.h"
#include "hle/libc_mspace.h"
#include "hle/libkernel_equeue.h"
#include "hle/libkernel_memory.h"
#include "hle/libkernel_pthread.h"
#include "hle/libkernel_sync.h"
#include "hle/libkernel_time.h"
#include "hle/libpad.h"
#include "hle/libposix.h"
#include "hle/libvideo_out.h"
#include "hle/service_error_stubs.h"
#include "host/tp.h"
#include "loader/bootstrap.h"
#include "loader/self_bringup.h"
#include "mem/address_space.h"
#include "nids/import_registry.h"
#include "nids/nid_db.h"
#include "nids/nid_derive.h"
#include "nids/trap_map.h"
#include "nids/worklist.h"

namespace {

jmp_buf g_exitJmp;
uint64_t g_trapBudget = 50;

void FL_SYSV_ABI GameExit() { longjmp(g_exitJmp, 1); }

#ifdef _WIN32
// Crash forensics: report WHERE the guest died (code + fault address +
// the guest registers at the fault) instead of a silent process death.
// Vectored (first-chance) because the unhandled filter misses deep
// faults such as stack overflows. Identifies WHICH HLE stub faulted by
// matching the faulting address against the registry.
const fl::nids::Registry* g_reg = nullptr;
uint64_t g_tlsTcb = 0;

LONG WINAPI CrashFilter(EXCEPTION_POINTERS* ex) {
    const CONTEXT* c = ex->ContextRecord;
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
    if (ex->ExceptionRecord->ExceptionCode == 0xC0000005ul && g_tlsTcb != 0 &&
        g_tlsTcb < 0x800000000000ull) {
        const auto* healCode = reinterpret_cast<const unsigned char*>(c->Rip);
        bool fsPrefixed = false;
        for (int i = 0; i < 4; ++i) {
            const unsigned char b = healCode[i];
            if (b == 0x64) {
                fsPrefixed = true;
                break;
            }
            const bool isPrefix = (b >= 0x40 && b <= 0x4f) || b == 0x66 ||
                                  b == 0xf2 || b == 0xf3;
            if (!isPrefix) break;
        }
        if (fsPrefixed) {
            static unsigned long heals = 0;
            heals += 1;
            std::fprintf(stderr,
                         "flboot: [tp-heal #%lu] fs access fault at rip=%016llx "
                         "access=%p; restoring tp\n",
                         heals, static_cast<unsigned long long>(c->Rip), accessAddr);
            fl::host::SetThreadPointer(reinterpret_cast<void*>(g_tlsTcb));
            return EXCEPTION_CONTINUE_EXECUTION;  // retry the instruction
        }
    }
    std::fprintf(stderr,
                 "flboot: GUEST CRASH code=0x%08lx addr=%p rip=%016llx "
                 "rsp=%016llx rax=%016llx rbx=%016llx rcx=%016llx "
                 "rdi=%016llx rsi=%016llx rdx=%016llx "
                 "stub=%s in=%s off=0x%llx access=%s%p\n",
                 ex->ExceptionRecord->ExceptionCode,
                 ex->ExceptionRecord->ExceptionAddress,
                 static_cast<unsigned long long>(c->Rip),
                 static_cast<unsigned long long>(c->Rsp),
                 static_cast<unsigned long long>(c->Rax),
                 static_cast<unsigned long long>(c->Rbx),
                 static_cast<unsigned long long>(c->Rcx),
                 static_cast<unsigned long long>(c->Rdi),
                 static_cast<unsigned long long>(c->Rsi),
                 static_cast<unsigned long long>(c->Rdx), stub, moduleName,
                 static_cast<unsigned long long>(c->Rip - modBase),
                 accessWrite == 1 ? "write " : "read ", accessAddr);
    {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<const void*>(c->Rip), &mbi, sizeof mbi) != 0 &&
            mbi.State == MEM_COMMIT) {
            std::fprintf(stderr, "flboot: code@rip:");
            const auto* code = reinterpret_cast<const unsigned char*>(c->Rip);
            for (int i = -8; i < 8; ++i) std::fprintf(stderr, " %02x", code[i]);
            std::fprintf(stderr, "\n");
        }
    }
    std::fprintf(stderr, "flboot: fsbase now=%016llx tcb=%016llx tid=%lu\n",
                 static_cast<unsigned long long>(
                     reinterpret_cast<uint64_t>(fl::host::GetThreadPointer())),
                 static_cast<unsigned long long>(g_tlsTcb),
                 static_cast<unsigned long>(GetCurrentThreadId()));
    std::fprintf(stderr, "flboot: stack slots:");
    const auto* slot = reinterpret_cast<const uint64_t*>(c->Rsp);
    for (int i = 0; i < 24; ++i) {
        std::fprintf(stderr, " %016llx", static_cast<unsigned long long>(slot[i]));
    }
    std::fprintf(stderr, "\nflboot: guest rets:");
    for (int i = 0; i < 200; ++i) {
        const uint64_t v = slot[i];
        if (v >= 0x20000 && v < 0x9000000) {
            std::fprintf(stderr, " %016llx(+%d)", static_cast<unsigned long long>(v), i);
        }
    }
    std::fprintf(stderr, "\nflboot: unwind:");
    {
        CONTEXT ctxCopy = *c;
        DWORD64 imageBase = 0;
        for (int frame = 0; frame < 16; ++frame) {
            const uint64_t ip = ctxCopy.Rip;
            std::fprintf(stderr, " %016llx", static_cast<unsigned long long>(ip));
            RUNTIME_FUNCTION* rf =
                RtlLookupFunctionEntry(static_cast<DWORD64>(ip), &imageBase, nullptr);
            if (rf == nullptr) {
                // Leaf: its return address is at [rsp].
                ctxCopy.Rip = *reinterpret_cast<uint64_t*>(ctxCopy.Rsp);
                ctxCopy.Rsp += 8;
            } else {
                ctxCopy.Rip = 0;
                RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, ip, rf, &ctxCopy,
                                 nullptr, nullptr, nullptr);
            }
            if (ctxCopy.Rip == 0 || ctxCopy.Rip == ip) break;
        }
        std::fprintf(stderr, "\n");
    }
    std::fflush(stderr);
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

void InstallAll(fl::nids::Registry* reg) {
    fl::hle::registerLibkernelTime(*reg);
    fl::hle::InstallLibkernelSync(reg);
    fl::hle::InstallLibkernelEqueue(reg);
    fl::hle::InstallLibkernelMemory(reg);
    fl::hle::InstallLibkernelPthread(reg);
    fl::hle::InstallLibposix(reg);
    fl::hle::InstallLibcString(reg);
    fl::hle::InstallLibcStdio(reg);
    fl::hle::InstallLibcMspace(reg);
    fl::hle::InstallLibcInternalMath(reg);
    fl::hle::InstallLibcStdlib(reg);
    fl::hle::InstallLibcTimeMath(reg);
    fl::hle::InstallServiceErrorStubs(reg);
    fl::hle::InstallSmallServices(reg);
    fl::hle::InstallPad(reg);
    fl::hle::InstallVideoOut(reg);
}

}  // namespace

int main(int argc, char** argv) {
    // Unbuffered stderr: trap logs and breadcrumbs must survive a hard
    // guest crash (redirected stderr is fully buffered by default and
    // the tail is lost on process death — cost an instrumented round).
    setvbuf(stderr, nullptr, _IONBF, 0);
#ifdef _WIN32
    AddVectoredExceptionHandler(1, &CrashFilter);
    SetUnhandledExceptionFilter(&CrashFilter);
#endif
    if (argc < 2) {
        std::fprintf(stderr, "usage: flboot <path-to-eboot.bin> [--max-traps N]\n");
        return 2;
    }
    for (int i = 2; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--max-traps") g_trapBudget = std::strtoull(argv[i + 1], nullptr, 10);
    }
    std::ifstream f(argv[1], std::ios::binary);
    if (!f) { std::fprintf(stderr, "cannot open %s\n", argv[1]); return 2; }
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), {});

    std::string err;
    fl::elf::SelfImage self;
    if (!fl::elf::ParseSelf(bytes, &self, &err)) { std::fprintf(stderr, "SELF: %s\n", err.c_str()); return 1; }
    fl::elf::Image elf;
    if (!fl::elf::ParseElf64(std::span<const uint8_t>(bytes).subspan(self.elfOffset), &elf, &err)) {
        std::fprintf(stderr, "ELF: %s\n", err.c_str()); return 1;
    }
    std::fprintf(stderr, "flboot: eboot entry=0x%llx segments=%zu\n",
                 static_cast<unsigned long long>(elf.entry), self.segments.size());
    for (const auto& ph : elf.phdrs) {
        std::fprintf(stderr, "  phdr[%u] type=%u off=0x%llx vaddr=0x%llx filesz=0x%llx memsz=0x%llx\n",
                     ph.index, ph.type, static_cast<unsigned long long>(ph.offset),
                     static_cast<unsigned long long>(ph.vaddr),
                     static_cast<unsigned long long>(ph.fileSize),
                     static_cast<unsigned long long>(ph.memSize));
    }

    fl::nids::Registry reg;
    g_reg = &reg;
    InstallAll(&reg);
    fl::nids::Worklist wl;

    // Load bias: the image is PIE-less but fully relocatable (97810
    // R_X86_64_RELATIVE entries). Bias 0x10000 lifts the CRT init walker
    // (vaddr 0x20) above the Windows-imposed 64KB floor.
    constexpr uint64_t kLoadBias = 0x10000;

    // Probe run: discover unresolved imports (strict: ok stays false).
    std::vector<fl::nids::ImportKey> unresolved;
    fl::nids::TrapMap traps;
    {
        fl::mem::AddressSpace probe;
        fl::loader::SelfBringUpResult r;
        fl::loader::BringUpSelf(bytes, probe, reg, wl, &r, kLoadBias);
        unresolved = r.unresolved;
        for (const auto& key : unresolved) {
            fl::nids::StubFn fn = traps.Assign(key);
            if (fn == nullptr) { std::fprintf(stderr, "trap capacity exceeded\n"); return 1; }
            reg.Register(key, fn);
        }
        std::fprintf(stderr, "flboot: imports resolved=%zu trapped=%zu holes=%zu\n",
                     reg.Registered().size() - traps.Count(), traps.Count(), r.holes.size());
    }

    // Run 2: the real mapping, everything now resolves (real stubs or traps).
    fl::mem::AddressSpace as;
    fl::loader::SelfBringUpResult result;
    if (!fl::loader::BringUpSelf(bytes, as, reg, wl, &result, kLoadBias) || !result.unresolved.empty()) {
        std::fprintf(stderr, "flboot: bring-up failed: %s\n", result.error.c_str());
        return 1;
    }

    // TLS + TCB (Variant II; PT_TLS when declared, bare Tcb otherwise).
    // TLS template: VERIFIED on the real eboot, PT_TLS data lives inside
    // the containing PT_LOAD's file bytes (no chain piece of its own).
    std::vector<uint8_t> templateBytes;
    uint64_t tlsMem = 0;
    constexpr uint64_t tlsAlign = 8;  // Phdr carries no p_align; ELF TLS default
    for (const auto& ph : elf.phdrs) {
        if (ph.type != 7 /* PT_TLS */) continue;
        tlsMem = ph.memSize;
        for (const auto& load : elf.phdrs) {
            if (load.type != 1 /* PT_LOAD */) continue;
            if (ph.offset < load.offset || ph.offset + ph.fileSize > load.offset + load.fileSize) continue;
            const fl::elf::SelfSegment* piece = fl::loader::FindSegmentFor(self, load);
            if (piece == nullptr) break;
            const uint64_t delta = ph.offset - load.offset;
            const auto* base = bytes.data() + piece->fileOffset + delta;
            const size_t n = static_cast<size_t>(ph.fileSize);
            templateBytes.assign(base, base + n);
            break;
        }
    }
    const uint64_t kTlsVaddr = 0x20000000;  // documented fixed TLS block home
    fl::loader::TlsBlock tls;
    if (!fl::loader::BuildTlsBlock(as, kTlsVaddr, 0x20000, templateBytes, tlsMem, tlsAlign, &tls, &err)) {
        std::fprintf(stderr, "flboot: TLS: %s\n", err.c_str());
        return 1;
    }
    g_tlsTcb = reinterpret_cast<uint64_t>(tls.tcbHost);
    if (!fl::host::SetThreadPointer(tls.tcbHost)) {
        std::fprintf(stderr, "flboot: cannot set thread pointer\n");
        return 1;
    }

    fl::loader::EntryParams params{};
    params.argc = 1;
    params.argv[0] = argv[1];
    params.entryAddr = result.entry;
    std::fprintf(stderr, "flboot: entering guest at 0x%llx\n",
                 static_cast<unsigned long long>(result.entry));
    if (!fl::loader::SupportsEntryInvocation()) {
        std::fprintf(stderr, "flboot: entry invocation needs clang-cl/gcc (ADR-003)\n");
        return 1;
    }
    if (setjmp(g_exitJmp) == 0) {
        fl::loader::InvokeEntry(result.entry, &params, &GameExit);
        std::fprintf(stderr, "flboot: guest entry returned\n");
    } else {
        std::fprintf(stderr, "flboot: guest called exit\n");
    }

    std::fprintf(stderr, "flboot: trap summary:\n");
    traps.LogAll();
    return 0;
}
