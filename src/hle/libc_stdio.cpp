// libc stdio surface (C99 signatures): FILE* forwarding + printf family.
// Variadic functions capture the SysV register args as named parameters
// (VA_ARGS pattern, third_party/shad_printf) — clang-cl rejects va_start
// in sysv_abi functions; the engine walks a reconstructed SysV va_list.
// The game's FILE* values are host FILE* (our fopen wraps host fopen);
// _Stdout/_Stderr are DATA imports: slots hold the address of a FILE*.
#include <cstdio>
#include <cstring>

#include "base/sysv.h"
#include "hle/libc_all.h"
#include "hle/printf_engine.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

FILE* g_stdoutObj = nullptr;  // data imports: slot -> &g_stdoutObj -> FILE*
FILE* g_stderrObj = nullptr;

void* FL_SYSV_ABI LcFopen(const char* path, const char* mode) { return fopen(path, mode); }
int32_t FL_SYSV_ABI LcFclose(void* f) { return fclose(static_cast<FILE*>(f)); }
size_t FL_SYSV_ABI LcFread(void* p, size_t sz, size_t n, void* f) {
    return fread(p, sz, n, static_cast<FILE*>(f));
}
size_t FL_SYSV_ABI LcFwrite(const void* p, size_t sz, size_t n, void* f) {
    return fwrite(p, sz, n, static_cast<FILE*>(f));
}
int32_t FL_SYSV_ABI LcFseek(void* f, long off, int whence) {
    return fseek(static_cast<FILE*>(f), off, whence);
}
long FL_SYSV_ABI LcFtell(void* f) { return ftell(static_cast<FILE*>(f)); }
int32_t FL_SYSV_ABI LcFeof(void* f) { return feof(static_cast<FILE*>(f)); }
int32_t FL_SYSV_ABI LcFerror(void* f) { return ferror(static_cast<FILE*>(f)); }
int32_t FL_SYSV_ABI LcFflush(void* f) { return fflush(static_cast<FILE*>(f)); }
int32_t FL_SYSV_ABI LcFputc(int c, void* f) { return fputc(c, static_cast<FILE*>(f)); }
int32_t FL_SYSV_ABI LcFputs(const char* s, void* f) { return fputs(s, static_cast<FILE*>(f)); }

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
