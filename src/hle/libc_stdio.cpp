// libc stdio surface (C99 signatures): FILE* forwarding + printf family.
// Variadic functions capture the SysV register args as named parameters
// (VA_ARGS pattern, third_party/shad_printf) — clang-cl rejects va_start
// in sysv_abi functions; the engine walks a reconstructed SysV va_list.
// The game's FILE* values are host FILE* (our fopen wraps host fopen);
// _Stdout/_Stderr are DATA imports: slots hold the address of a FILE*.
#include <cstdio>
#include <atomic>
#include <cstring>
#include <mutex>
#include <unordered_set>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <intrin.h>

#include "hle/diag_hooks.h"
#include <windows.h>
#endif

#include "base/log.h"
#include "base/sysv.h"
#include "hle/libc_all.h"
#include "hle/printf_engine.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

FILE* g_stdoutObj = nullptr;  // data imports: slot -> &g_stdoutObj -> FILE*
FILE* g_stderrObj = nullptr;

// --- FILE-handle guard (session 29, E49) ---
// The engine reached a state where a FILE stub was called with a
// garbage string pointer and one with an unknown handle; forwarding
// either into the host CRT faults deep inside ntdll (fopen widens its
// strings via MultiByteToWideChar) and kills the process. Every FILE
// stub validates its inputs first and answers honestly (ADR-006), with
// a §7.4 log carrying the guest caller and the observed pointers.

std::mutex& FileGuardMutex() {
    static std::mutex m;
    return m;
}
std::unordered_set<FILE*>& IssuedFiles() {
    static std::unordered_set<FILE*> s;
    return s;
}

bool ReadableCString(const char* p) {
#ifdef _WIN32
    if (p == nullptr) return false;
    uintptr_t a = reinterpret_cast<uintptr_t>(p);
    for (int page = 0; page < 4096; ++page) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<void*>(a), &mbi, sizeof mbi) == 0) return false;
        if (mbi.State != MEM_COMMIT) return false;
        const DWORD prot = mbi.Protect & 0xffu;
        const bool readable = prot == PAGE_READONLY || prot == PAGE_READWRITE ||
                              prot == PAGE_EXECUTE_READ || prot == PAGE_EXECUTE_READWRITE;
        if (!readable || (mbi.Protect & PAGE_GUARD) != 0) return false;
        const uintptr_t end = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
        for (uintptr_t b = a; b < end; ++b) {
            if (*reinterpret_cast<const char*>(b) == '\0') return true;
        }
        a = end;
    }
    return false;
#else
    return p != nullptr;  // best effort off-Windows
#endif
}

void Reject(const char* fn, const char* what, const void* observed, const void* caller) {
    FL_LOG("fl: FILE-guard %s REJECT %s=%p caller=%p", fn, what, observed, caller);
    // G7-50 (revert with investigation 9): the death window's precursor
    // - dump all threads so the corrupting writer's other activity is
    // visible at the same instant. Bounded to the first 3 rejects.
    static std::atomic<uint32_t> n{0};
    if (n.fetch_add(1) < 3 && g_threadDumpFn != nullptr) g_threadDumpFn();
    // G7-50 (revert with investigation 9): the rejecting thread's own
    // stack - DumpThreadsNow cannot suspend the caller, yet the EH-trap
    // chain (ret pointing into heap blocks) lives exactly here. Read
    // 24 qwords at the caller's rsp (ReadProcessMemory never faults).
    static std::atomic<uint32_t> m{0};
    if (m.fetch_add(1) < 3) {
        const void* retAddrSlot = _AddressOfReturnAddress();
        const uintptr_t rsp = reinterpret_cast<uintptr_t>(retAddrSlot);
        std::fprintf(stderr, "fl: FILE-guard reject rsp=%llx slots:",
                     static_cast<unsigned long long>(rsp));
        for (int i = 0; i < 24; ++i) {
            uint64_t q = 0;
            SIZE_T got = 0;
            if (ReadProcessMemory(GetCurrentProcess(),
                                  reinterpret_cast<const void*>(rsp + i * 8),
                                  &q, sizeof q, &got) && got == sizeof q) {
                std::fprintf(stderr, " %016llx",
                             static_cast<unsigned long long>(q));
            } else {
                std::fprintf(stderr, " ??");
            }
        }
        std::fprintf(stderr, "\n");
        std::fflush(stderr);
    }
}

bool Issued(void* f) {
    if (f == nullptr) return false;
    std::lock_guard<std::mutex> lock(FileGuardMutex());
    return IssuedFiles().count(static_cast<FILE*>(f)) != 0;
}

void NoteIssued(FILE* f) {
    std::lock_guard<std::mutex> lock(FileGuardMutex());
    IssuedFiles().insert(f);
    // G7-46 probe (revert with investigation 9): correlate the fprintf
    // REJECT address with the file's lifecycle - was it ever issued, and
    // was it closed (freed -> CRT heap reuse makes stale guest FILE*
    // handles point at unrelated objects)? Bounded to 32 events.
    static std::atomic<uint32_t> n{0};
    if (n.fetch_add(1) < 32) {
        FL_LOG("fl: FILE-guard ISSUE file=%p", static_cast<void*>(f));
    }
}
void NoteClosed(FILE* f) {
    std::lock_guard<std::mutex> lock(FileGuardMutex());
    IssuedFiles().erase(f);
    static std::atomic<uint32_t> n{0};
    if (n.fetch_add(1) < 32) {
        FL_LOG("fl: FILE-guard CLOSE file=%p", static_cast<void*>(f));
    }
}

const void* Caller() {
#if defined(_MSC_VER) && !defined(__clang__)
    return _ReturnAddress();
#else
    return __builtin_return_address(0);
#endif
}

void* FL_SYSV_ABI LcFopen(const char* path, const char* mode) {
    const void* caller = Caller();
    if (!ReadableCString(path)) {
        Reject("fopen", "path", path, caller);
        return nullptr;
    }
    if (!ReadableCString(mode)) {
        Reject("fopen", "mode", mode, caller);
        return nullptr;
    }
    FILE* f = fopen(path, mode);
    if (f != nullptr) NoteIssued(f);
    return f;
}
int32_t FL_SYSV_ABI LcFclose(void* fp) {
    if (!Issued(fp)) {
        Reject("fclose", "file", fp, Caller());
        return EOF;
    }
    NoteClosed(static_cast<FILE*>(fp));
    return fclose(static_cast<FILE*>(fp));
}
size_t FL_SYSV_ABI LcFread(void* p, size_t sz, size_t n, void* fp) {
    if (!Issued(fp)) {
        Reject("fread", "file", fp, Caller());
        return 0;
    }
    return fread(p, sz, n, static_cast<FILE*>(fp));
}
size_t FL_SYSV_ABI LcFwrite(const void* p, size_t sz, size_t n, void* fp) {
    if (!Issued(fp)) {
        Reject("fwrite", "file", fp, Caller());
        return 0;
    }
    return fwrite(p, sz, n, static_cast<FILE*>(fp));
}
int32_t FL_SYSV_ABI LcFseek(void* fp, long off, int whence) {
    if (!Issued(fp)) {
        Reject("fseek", "file", fp, Caller());
        return -1;
    }
    return fseek(static_cast<FILE*>(fp), off, whence);
}
long FL_SYSV_ABI LcFtell(void* fp) {
    if (!Issued(fp)) {
        Reject("ftell", "file", fp, Caller());
        return -1;
    }
    return ftell(static_cast<FILE*>(fp));
}
int32_t FL_SYSV_ABI LcFeof(void* fp) {
    if (!Issued(fp)) {
        Reject("feof", "file", fp, Caller());
        return 1;
    }
    return feof(static_cast<FILE*>(fp));
}
int32_t FL_SYSV_ABI LcFerror(void* fp) {
    if (!Issued(fp)) {
        Reject("ferror", "file", fp, Caller());
        return 1;
    }
    return ferror(static_cast<FILE*>(fp));
}
int32_t FL_SYSV_ABI LcFflush(void* fp) {
    if (!Issued(fp)) {
        Reject("fflush", "file", fp, Caller());
        return EOF;
    }
    return fflush(static_cast<FILE*>(fp));
}
int32_t FL_SYSV_ABI LcFputc(int c, void* fp) {
    if (!Issued(fp)) {
        Reject("fputc", "file", fp, Caller());
        return EOF;
    }
    return fputc(c, static_cast<FILE*>(fp));
}
int32_t FL_SYSV_ABI LcFputs(const char* s, void* fp) {
    const void* caller = Caller();
    if (!Issued(fp)) {
        Reject("fputs", "file", fp, caller);
        return EOF;
    }
    if (!ReadableCString(s)) {
        Reject("fputs", "str", s, caller);
        return EOF;
    }
    return fputs(s, static_cast<FILE*>(fp));
}

// --- variadic family (SysV register capture) ---
#define VA_PARAMS                                                                      \
    uint64_t rdi, uint64_t rsi, uint64_t rdx, uint64_t rcx, uint64_t r8, uint64_t r9,   \
        uint64_t overflow_arg_area, __m128 xmm0, __m128 xmm1, __m128 xmm2, __m128 xmm3, \
        __m128 xmm4, __m128 xmm5, __m128 xmm6, __m128 xmm7

int32_t FL_SYSV_ABI LcPrintf(VA_PARAMS) {
    VA_CTX(ctx);
    const char* fmt = vaArgPtr<const char>(&ctx.va_list);
    char buf[4096];
    const int r = SysvFormat(buf, sizeof buf, fmt, &ctx.va_list);
    fputs(buf, stdout);
    return r;
}

int32_t FL_SYSV_ABI LcFprintf(VA_PARAMS) {
    VA_CTX(ctx);
    auto* f = vaArgPtr<FILE>(&ctx.va_list);
    const char* fmt = vaArgPtr<const char>(&ctx.va_list);
    if (!Issued(f)) {
        // Session 29, E50: the engine reached fprintf with a stream that
        // is not a host FILE*; fputs(stream) crashed inside the DEBUG
        // CRT's file-lock path. Reject honestly with the guest caller.
        // G7-52 (revert with investigation 9): the rejected write is the
        // engine's OWN error report - the format string and first args
        // name what failed. Read them through ReadProcessMemory (never
        // faults) and bound the dump.
        Reject("fprintf", "file", f, Caller());
        {
            static std::atomic<uint32_t> n{0};
            if (n.fetch_add(1) < 8) {
                auto safeStr = [](uint64_t p) {
                    if (p == 0) return std::string("(null)");
                    char b[96] = {};
                    SIZE_T got = 0;
                    if (!ReadProcessMemory(GetCurrentProcess(),
                                           reinterpret_cast<const void*>(p),
                                           b, sizeof b - 1, &got) ||
                        got == 0)
                        return std::string("(unreadable)");
                    b[got] = 0;
                    for (size_t i = 0; i < got; ++i) {
                        if (b[i] == 0) break;
                        if ((unsigned char)b[i] < 0x20 || (unsigned char)b[i] > 0x7e)
                            b[i] = '?';
                    }
                    return std::string(b);
                };
                // SysV: file in rdi, fmt in rsi, integer args in rdx,rcx,r8,r9.
                std::fprintf(stderr,
                             "fl: fprintf-reject fmt=\"%s\" args=%llx %llx %llx "
                             "%llx\n",
                             safeStr(rsi).c_str(),
                             (unsigned long long)rdx, (unsigned long long)rcx,
                             (unsigned long long)r8, (unsigned long long)r9);
                std::fflush(stderr);
            }
        }
        return -1;
    }
    char buf[4096];
    const int r = SysvFormat(buf, sizeof buf, fmt, &ctx.va_list);
    fputs(buf, f);
    return r;
}

int32_t FL_SYSV_ABI LcSprintf(VA_PARAMS) {
    VA_CTX(ctx);
    char* out = vaArgPtr<char>(&ctx.va_list);
    const char* fmt = vaArgPtr<const char>(&ctx.va_list);
    return SysvFormat(out, 65536, fmt, &ctx.va_list);  // unbounded like sprintf
}

int32_t FL_SYSV_ABI LcSnprintf(VA_PARAMS) {
    VA_CTX(ctx);
    char* out = vaArgPtr<char>(&ctx.va_list);
    const uint64_t n = vaArgLongLong(&ctx.va_list);
    const char* fmt = vaArgPtr<const char>(&ctx.va_list);
    return SysvFormat(out, static_cast<size_t>(n), fmt, &ctx.va_list);
}

// v* family: the guest passes its own SysV va_list pointer directly.
int32_t FL_SYSV_ABI LcVfprintf(void* f, const char* fmt, void* ap) {
    if (!Issued(f)) {
        Reject("vfprintf", "file", f, Caller());
        return -1;
    }
    char buf[4096];
    const int r = SysvFormat(buf, sizeof buf, fmt, static_cast<SysvVaList*>(ap));
    fputs(buf, static_cast<FILE*>(f));
    return r;
}

int32_t FL_SYSV_ABI LcVsprintf(char* out, const char* fmt, void* ap) {
    return SysvFormat(out, 65536, fmt, static_cast<SysvVaList*>(ap));
}

int32_t FL_SYSV_ABI LcVsnprintf(char* out, size_t n, const char* fmt, void* ap) {
    return SysvFormat(out, n, fmt, static_cast<SysvVaList*>(ap));
}

int32_t FL_SYSV_ABI LcPuts(const char* s) { return puts(s); }
void FL_SYSV_ABI LcPerror(const char* s) { perror(s); }

}  // namespace

void InstallLibcStdio(fl::nids::Registry* reg) {
    if (g_stdoutObj == nullptr) {
        static FILE* out = stdout;
        static FILE* err = stderr;
        g_stdoutObj = out;
        g_stderrObj = err;
    }
    NoteIssued(g_stdoutObj);
    NoteIssued(g_stderrObj);
    auto r = [reg](const char* name, void* fn) {
        reg->RegisterFn({"libc", "libc", nids::NidValue(name)},
                        reinterpret_cast<nids::StubFn>(fn));
    };
    r("fopen", &LcFopen);
    r("fclose", &LcFclose);
    r("fread", &LcFread);
    r("fwrite", &LcFwrite);
    r("fseek", &LcFseek);
    r("ftell", &LcFtell);
    r("feof", &LcFeof);
    r("ferror", &LcFerror);
    r("fflush", &LcFflush);
    r("fputc", &LcFputc);
    r("fputs", &LcFputs);
    r("printf", &LcPrintf);
    r("fprintf", &LcFprintf);
    r("sprintf", &LcSprintf);
    r("snprintf", &LcSnprintf);
    r("vfprintf", &LcVfprintf);
    r("vsprintf", &LcVsprintf);
    r("vsnprintf", &LcVsnprintf);
    r("puts", &LcPuts);
    r("perror", &LcPerror);
    // DATA imports: the slot holds the ADDRESS of the FILE* object.
    reg->RegisterFn({"libc", "libc", nids::NidValue("_Stdout")},
                    reinterpret_cast<nids::StubFn>(&g_stdoutObj));
    reg->RegisterFn({"libc", "libc", nids::NidValue("_Stderr")},
                    reinterpret_cast<nids::StubFn>(&g_stderrObj));
}

}  // namespace fl::hle
