// P2.6 tests: libc surface — forwarding behavior, FL_SYSV_ABI comparator
// sort/search, time conversions, and the triage policy (unverified
// signatures stay unregistered until call-site evidence, ADR-006).
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "base/sysv.h"
#include "hle/libc_all.h"
#include "hle/printf_engine.h"
#include "seh_op_runner.h"
#include "nids/import_registry.h"
#include "nids/nid_derive.h"
#include "test_harness.h"

namespace {

template <typename T>
T As(fl::nids::StubFn f) {
    return reinterpret_cast<T>(f);
}

struct LibcFixture {
    fl::nids::Registry reg;
    LibcFixture() {
        fl::hle::InstallLibcString(&reg);
        fl::hle::InstallLibcStdio(&reg);
        fl::hle::InstallLibcStdlib(&reg);
        fl::hle::InstallLibcTimeMath(&reg);
    }
    fl::nids::StubFn Fn(const char* n) {
        return reg.Resolve({"libc", "libc", fl::nids::NidValue(n)});
    }
};

int32_t FL_SYSV_ABI IntCmp(const void* a, const void* b) {
    const int x = *static_cast<const int*>(a);
    const int y = *static_cast<const int*>(b);
    return x < y ? -1 : (x > y ? 1 : 0);
}

}  // namespace

TEST(libc_string_surface_works) {
    LibcFixture f;
    using MemcpyFn = void* (FL_SYSV_ABI*)(void*, const void*, size_t);
    using StrlenFn = size_t (FL_SYSV_ABI*)(const char*);
    using StrcmpFn = int32_t (FL_SYSV_ABI*)(const char*, const char*);
    using StrcasecmpFn = int32_t (FL_SYSV_ABI*)(const char*, const char*);
    auto memcpy_fn = As<MemcpyFn>(f.Fn("memcpy"));
    auto strlen_fn = As<StrlenFn>(f.Fn("strlen"));
    auto strcmp_fn = As<StrcmpFn>(f.Fn("strcmp"));
    auto strcasecmp_fn = As<StrcasecmpFn>(f.Fn("strcasecmp"));
    char buf[16] = {0};
    memcpy_fn(buf, "hello", 6);
    CHECK_EQ(strlen_fn(buf), 5u);
    CHECK_EQ(strcmp_fn(buf, "hello"), 0);
    CHECK(strcmp_fn(buf, "world") < 0);
    CHECK_EQ(strcasecmp_fn(buf, "HELLO"), 0);
}

TEST(libc_stdio_formatting_and_files) {
    LibcFixture f;
    using VsnprintfFn = int32_t (FL_SYSV_ABI*)(char*, size_t, const char*, void*);
    using FopenFn = void* (FL_SYSV_ABI*)(const char*, const char*);
    using FwriteFn = size_t (FL_SYSV_ABI*)(const void*, size_t, size_t, void*);
    using FreadFn = size_t (FL_SYSV_ABI*)(void*, size_t, size_t, void*);
    using FcloseFn = int32_t (FL_SYSV_ABI*)(void*);
    auto vsnprintf_fn = As<VsnprintfFn>(f.Fn("vsnprintf"));
    auto fopen_fn = As<FopenFn>(f.Fn("fopen"));
    auto fwrite_fn = As<FwriteFn>(f.Fn("fwrite"));
    auto fread_fn = As<FreadFn>(f.Fn("fread"));
    auto fclose_fn = As<FcloseFn>(f.Fn("fclose"));
    char buf[64];
    // Engine check through the v* family (portable): no register capture.
    fl::hle::SysvVaCtx ctx{};
    ctx.reg_save_area.gp[0] = reinterpret_cast<uint64_t>("x");
    ctx.reg_save_area.gp[1] = 42;
    const double d = 1.5;
    std::memcpy(&ctx.reg_save_area.fp[0], &d, 8);
    ctx.va_list.gp_offset = 0;
    ctx.va_list.fp_offset = offsetof(fl::hle::SysvVaCtx, reg_save_area.fp);
    ctx.va_list.reg_save_area = &ctx.reg_save_area;
    CHECK_EQ(vsnprintf_fn(buf, sizeof buf, "%s-%d-%.2f", &ctx.va_list), 9);
    CHECK_EQ(std::string(buf), std::string("x-42-1.50"));

    const char* path = "fl_libc_test.tmp";
    void* fp = fopen_fn(path, "wb");
    CHECK(fp != nullptr);
    CHECK_EQ(fwrite_fn("data", 1, 4, fp), 4u);
    CHECK_EQ(fclose_fn(fp), 0);
    fp = fopen_fn(path, "rb");
    char back[8] = {0};
    CHECK_EQ(fread_fn(back, 1, 4, fp), 4u);
    CHECK_EQ(fclose_fn(fp), 0);
    CHECK_EQ(std::string(back, 4), std::string("data"));
    std::remove(path);
}

#ifdef __clang__
TEST(libc_capture_variadic_stubs_clang_cl_only) {
    // The register-capture variadic stubs (VA_ARGS) are exercised on the
    // runtime toolchain (clang-cl, SysV). MSVC cannot express the SysV
    // register capture — its calls go through the v* family instead
    // (ADR-003: MSVC is the capability-limited branch).
    LibcFixture f;
    using SnprintfFn = int32_t (FL_SYSV_ABI*)(char*, size_t, const char*, ...);
    auto snprintf_fn = As<SnprintfFn>(f.Fn("snprintf"));
    char buf[64];
    CHECK_EQ(snprintf_fn(buf, sizeof buf, "%s-%d-%.2f", "x", 42, 1.5), 9);
    CHECK_EQ(std::string(buf), std::string("x-42-1.50"));
    CHECK_EQ(snprintf_fn(buf, 16, "%s", "0123456789abcdef"), 16);
}
#endif

TEST(libc_qsort_bsearch_use_guest_abi_comparators) {
    LibcFixture f;
    using QsortFn = void (FL_SYSV_ABI*)(void*, size_t, size_t, int32_t(FL_SYSV_ABI*)(const void*, const void*));
    using BsearchFn = void* (FL_SYSV_ABI*)(const void*, const void*, size_t, size_t,
                                           int32_t(FL_SYSV_ABI*)(const void*, const void*));
    auto qsort_fn = As<QsortFn>(f.Fn("qsort"));
    auto bsearch_fn = As<BsearchFn>(f.Fn("bsearch"));
    int v[64];
    for (int i = 0; i < 64; ++i) v[i] = (i * 37 + 11) % 64;
    qsort_fn(v, 64, sizeof(int), &IntCmp);
    for (int i = 1; i < 64; ++i) CHECK(v[i - 1] <= v[i]);
    const int key = v[33];
    int* hit = static_cast<int*>(bsearch_fn(&key, v, 64, sizeof(int), &IntCmp));
    CHECK(hit != nullptr);
    CHECK_EQ(*hit, key);
    const int missing = 1000;
    CHECK(bsearch_fn(&missing, v, 64, sizeof(int), &IntCmp) == nullptr);
}

TEST(libc_cxx_guards_and_memalign) {
    LibcFixture f;
    using GuardFn = int32_t (FL_SYSV_ABI*)(uint64_t*);
    using GuardRelFn = void (FL_SYSV_ABI*)(uint64_t*);
    using MemalignFn = void* (FL_SYSV_ABI*)(size_t, size_t);
    using FreeFn = void (FL_SYSV_ABI*)(void*);
    auto acquire = As<GuardFn>(f.Fn("__cxa_guard_acquire"));
    auto release = As<GuardRelFn>(f.Fn("__cxa_guard_release"));
    auto memalign = As<MemalignFn>(f.Fn("memalign"));
    auto free_fn = As<FreeFn>(f.Fn("free"));
    uint64_t guard = 0;
    CHECK_EQ(acquire(&guard), 1);   // first: run init
    release(&guard);
    CHECK_EQ(acquire(&guard), 0);   // done: skip init
    void* p = memalign(64, 1000);
    CHECK(p != nullptr);
    CHECK_EQ(reinterpret_cast<uint64_t>(p) % 64, 0u);
    std::memset(p, 1, 1000);
    free_fn(p);
}

TEST(libc_time_conversions_use_guest_tm_layout) {
    LibcFixture f;
    using TimeFn = int64_t (FL_SYSV_ABI*)(int64_t*);
    using GmtimeFn = int32_t (FL_SYSV_ABI*)(void*, const int64_t*);
    using StrftimeFn = size_t (FL_SYSV_ABI*)(char*, size_t, const char*, const void*);
    auto time_fn = As<TimeFn>(f.Fn("time"));
    auto gmtime_fn = As<GmtimeFn>(f.Fn("gmtime_s"));
    auto strftime_fn = As<StrftimeFn>(f.Fn("strftime"));
    int64_t now = 0;
    CHECK(time_fn(&now) > 1700000000);
    // GuestTm: 9 x i32 + i64 gmtoff + char* zone (FreeBSD layout).
    struct GuestTm {
        int32_t sec, min, hour, mday, mon, year, wday, yday, isdst;
        int64_t gmtoff;
        char* zone;
    } gt{};
    CHECK_EQ(gmtime_fn(&gt, &now), 0);
    CHECK(gt.year > 120);
    char out[64];
    CHECK(strftime_fn(out, sizeof out, "%Y", &gt) == 4);
    CHECK(std::atoi(out) >= 2023);
}

TEST(libc_math_forwarding) {
    LibcFixture f;
    using PowfFn = float (FL_SYSV_ABI*)(float, float);
    using PowFn = double (FL_SYSV_ABI*)(double, double);
    auto powf_fn = As<PowfFn>(f.Fn("powf"));
    auto pow_fn = As<PowFn>(f.Fn("pow"));
    CHECK(std::fabs(powf_fn(2.0f, 10.0f) - 1024.0f) < 0.01f);
    CHECK(std::fabs(pow_fn(2.0, 0.5) - 1.4142135623730951) < 1e-12);
}

TEST(libc_vfamily_consumes_guest_sysv_valist) {
    // The v* family reads the guest's own SysV va_list (gp/fp register
    // save area + overflow) — build one exactly as the ABI lays it out.
    LibcFixture f;
    using VsnprintfFn = int32_t (FL_SYSV_ABI*)(char*, size_t, const char*, void*);
    auto vsnprintf_fn = As<VsnprintfFn>(f.Fn("vsnprintf"));
    CHECK(vsnprintf_fn != nullptr);
    fl::hle::SysvVaCtx ctx{};
    ctx.reg_save_area.gp[0] = reinterpret_cast<uint64_t>("w");
    ctx.reg_save_area.gp[1] = 7;
    const double d = 2.5;
    std::memcpy(&ctx.reg_save_area.fp[0], &d, 8);
    ctx.va_list.gp_offset = 0;
    ctx.va_list.fp_offset = offsetof(fl::hle::SysvVaCtx, reg_save_area.fp);
    ctx.va_list.overflow_arg_area = nullptr;
    ctx.va_list.reg_save_area = &ctx.reg_save_area;
    char buf[64];
    CHECK_EQ(vsnprintf_fn(buf, sizeof buf, "%s-%d-%.1f", &ctx.va_list), 7);
    CHECK_EQ(std::string(buf), std::string("w-7-2.5"));
}

TEST(libc_triage_unverified_stay_unregistered) {
    // ADR-006: ambiguous signatures are resolved at the trap-stub smoke
    // with call-site evidence, never guessed. These must NOT resolve.
    // (_init_env left this list when flboot call-site evidence landed.)
    LibcFixture f;
    const char* unverified[] = {"_Sin", "_Log", "_Dbl", "_Flt", "_FLog", "_FSin",
                                "_FSinh", "_Getpctype", "_Getptolower", "_Getptoupper",
                                "_Iswctype", "_Stod", "_Stoll", "_Stoul", "_Stoull",
                                "catchReturnFromMain", "sscanf",
                                "sceLibcMspaceCreate",
                                "sceLibcMspaceDestroy", "sceLibcMspaceFree",
                                "sceLibcMspaceMemalign", "sceLibcMspaceReallocalign",
                                "sceLibcMspaceUsableSize", "sceLibcMspaceMallocStats",
                                "sceLibcMspaceMallocStatsFast"};
    for (const char* n : unverified) CHECK(f.Fn(n) == nullptr);
}

TEST(libc_exit_handlers_reentrancy) {
    // Regression for the first real-eboot smoke crash: a handler that
    // registered another handler invalidated the iteration (freed
    // element load). Contract: LIFO per batch; handlers registered
    // during the run execute in a follow-up batch.
    static std::string order;
    order.clear();
    struct Ctx {
        static void FL_SYSV_ABI Late(void*) { order += 'C'; }
        static void FL_SYSV_ABI A(void*) {
            order += 'A';
            fl::hle::RegisterExitHandler(&Late, nullptr);
        }
        static void FL_SYSV_ABI B(void*) { order += 'B'; }
    };
    CHECK_EQ(fl::hle::RegisterExitHandler(&Ctx::A, nullptr), 0);
    CHECK_EQ(fl::hle::RegisterExitHandler(&Ctx::B, nullptr), 0);
    fl::hle::RunExitHandlers();
    CHECK_EQ(order, std::string("BAC"));
    fl::hle::RunExitHandlers();  // second run: empty, no-op
    CHECK_EQ(order, std::string("BAC"));
}

TEST(libc_crt_hooks_resolve_and_answer) {
    // flboot call-site evidence: the CRT init path calls _init_env then
    // atexit(exitFn) before main. _init_env returns a valid empty env
    // vector (safe under status-or-envp readings); atexit routes guest
    // handlers through the SysV dtor list.
    LibcFixture f;
    using InitEnvFn = void*(FL_SYSV_ABI*)();
    using AtexitFn = int32_t(FL_SYSV_ABI*)(void (FL_SYSV_ABI*)(void));
    auto initEnv = reinterpret_cast<InitEnvFn>(f.Fn("_init_env"));
    auto atexit = reinterpret_cast<AtexitFn>(f.Fn("atexit"));
    CHECK(initEnv != nullptr);
    CHECK(atexit != nullptr);
    void* env = initEnv();
    CHECK(env != nullptr);
    CHECK_EQ(*static_cast<void**>(env), nullptr);  // empty vector
    CHECK_EQ(atexit(nullptr) != 0, true);   // NULL handlers refused honestly
}

TEST(libc_registration_complete_for_verified_set) {
    LibcFixture f;
    const char* names[] = {
        "memcpy", "memmove", "memset", "memcmp", "strlen", "strcpy", "strncpy", "strcat",
        "strncat", "strcmp", "strncmp", "strcasecmp", "strncasecmp", "strchr", "strrchr",
        "strstr", "strcspn", "wcslen", "wcsrtombs", "fopen", "fclose", "fread", "fwrite",
        "fseek", "ftell", "feof", "ferror", "fflush", "fputc", "fputs", "printf",
        "fprintf", "vfprintf", "sprintf", "vsprintf", "snprintf", "vsnprintf", "puts",
        "perror", "_Stdout", "_Stderr", "free", "memalign", "exit", "atexit",
        "__cxa_atexit", "__cxa_guard_acquire", "__cxa_guard_release", "__cxa_pure_virtual",
        "rand", "srand", "bsearch", "qsort", "Need_sceLibc", "time", "mktime", "gmtime_s",
        "strftime", "acosf", "asinf", "atanf", "atan2", "atan2f", "exp2f", "expf", "fmodf",
        "frexpf", "ldexpf", "pow", "powf", "tanf",
    };
    for (const char* n : names) CHECK(f.Fn(n) != nullptr);
}

TEST(libc_vsnprintf_enforces_the_buffer_cap) {
    // Contract (session 29, E50): the format engine must ENFORCE the
    // caller's cap. The vendored engine's _vsnprintf hardcodes
    // maxlen=(size_t)-1 and our SysvFormat dropped its `n` entirely, so
    // every local `char buf[4096]` format in the stubs was unbounded: a
    // long format smashed the printf engine's own frames (the saved
    // `out` callback slot under _ntoa_format) and the next callback
    // jump went through garbage (boot_29d: the crash inside `call rax`
    // under _ntoa_format). The cap holds, output is NUL-terminated at
    // the cap, and the return is the untruncated length (C99 snprintf).
    LibcFixture f;
    using VsnprintfFn = int32_t (FL_SYSV_ABI*)(char*, size_t, const char*, void*);
    auto vsnprintf_fn = As<VsnprintfFn>(f.Fn("vsnprintf"));
    char buf[8];
    std::memset(buf, 0xAA, sizeof buf);
    fl::hle::SysvVaCtx ctx{};
    ctx.va_list.gp_offset = 0;
    ctx.va_list.fp_offset = offsetof(fl::hle::SysvVaCtx, reg_save_area.fp);
    ctx.va_list.reg_save_area = &ctx.reg_save_area;
    CHECK_EQ(vsnprintf_fn(buf, 4, "AAAAAAAA", &ctx.va_list), 8);  // true length
    CHECK_EQ(buf[3], '\0');                                       // NUL at the cap
    CHECK_EQ(static_cast<unsigned char>(buf[4]), 0xAAu);          // untouched past cap
    CHECK_EQ(static_cast<unsigned char>(buf[7]), 0xAAu);
}


namespace {
struct FileOpArgs {
    void* fn;
    void* a;
    void* b;
    void* c;
    void* d;
    int kind = 0;  // 0 open/read, 1 vfprintf
    unsigned long long ret;
};
void runFileOp(void* v) {
    auto* x = static_cast<FileOpArgs*>(v);
    using OpenFn = void* (FL_SYSV_ABI*)(const char*, const char*);
    using RdFn = unsigned long long (FL_SYSV_ABI*)(void*, unsigned long long,
                                                   unsigned long long, void*);
    using VfFn = int (FL_SYSV_ABI*)(void*, const char*, void*);
    // dispatch by the slot the test filled: a=first arg, b=second, d=fourth
    if (x->kind == 1) {
        x->ret = static_cast<unsigned long long>(reinterpret_cast<VfFn>(x->fn)(
            x->a, static_cast<const char*>(x->b), x->c));
    } else if (x->c == nullptr) {
        x->ret = reinterpret_cast<unsigned long long>(
            reinterpret_cast<OpenFn>(x->fn)(static_cast<const char*>(x->a),
                                            static_cast<const char*>(x->b)));
    } else {
        x->ret = reinterpret_cast<RdFn>(x->fn)(x->a, reinterpret_cast<unsigned long long>(x->b),
                                               reinterpret_cast<unsigned long long>(x->c), x->d);
    }
}
}  // namespace

TEST(libc_file_stubs_reject_garbage_pointers_honestly) {
    // Contract (session 29, E49): a FILE stub reached with a garbage
    // string or an unknown handle must answer honestly - reject with an
    // error and a log carrying the guest caller and observed pointers
    // (skill §7.4) - and must never forward garbage into the host CRT.
    // Observed failure (boot_29c.log): fopen(path, mode) with one
    // unmapped pointer faults inside the host CRT's
    // MultiByteToWideChar and kills the process. A fault inside the
    // probe is itself the RED result (RunOpSeh contains it).
    LibcFixture f;
    auto* bogus = reinterpret_cast<void*>(static_cast<uintptr_t>(0xbb4923feull));
    {
        FileOpArgs x{};
        x.fn = f.Fn("fopen");
        x.a = const_cast<char*>("ok.txt");
        x.b = bogus;
        CHECK(fl::test::RunOpSeh(&runFileOp, &x));  // must not fault
        CHECK_EQ(x.ret, 0ull);                     // honest NULL
    }
    {
        FileOpArgs x{};
        x.fn = f.Fn("fopen");
        x.a = bogus;
        x.b = const_cast<char*>("rb");
        CHECK(fl::test::RunOpSeh(&runFileOp, &x));
        CHECK_EQ(x.ret, 0ull);
    }
    {
        FileOpArgs x{};
        x.fn = f.Fn("fread");
        x.a = const_cast<char*>("buf8bytes");
        x.b = reinterpret_cast<void*>(1);
        x.c = reinterpret_cast<void*>(8);
        x.d = reinterpret_cast<void*>(static_cast<uintptr_t>(0x1234));  // unknown handle
        CHECK(fl::test::RunOpSeh(&runFileOp, &x));
        CHECK_EQ(x.ret, 0ull);  // honest zero-count
    }
}

TEST(libc_vfprintf_rejects_unknown_streams_honestly) {
    // Contract (session 29, E50): the printf family's FILE-taking
    // entries carry the same guard as the plain FILE ops. Observed
    // failure (boot_29g.log, RtlVirtualUnwind chain: LcFprintf ->
    // ucrtbased x6 -> ntdll refcount crash): the engine calls fprintf
    // with a stream that is not a host FILE*; LcFprintf's fputs(stream)
    // crashed inside the DEBUG CRT's file-lock path (the "FILE" fields
    // read as code bytes). The guard rejects and logs the guest caller
    // (skill §7.4) instead of forwarding garbage into the CRT.
    LibcFixture f;
    using VfprintfFn = int (FL_SYSV_ABI*)(void*, const char*, void*);
    fl::hle::SysvVaCtx ctx{};
    ctx.va_list.gp_offset = 0;
    ctx.va_list.fp_offset = offsetof(fl::hle::SysvVaCtx, reg_save_area.fp);
    ctx.va_list.reg_save_area = &ctx.reg_save_area;
    FileOpArgs x{};
    x.fn = f.Fn("vfprintf");
    x.a = reinterpret_cast<void*>(static_cast<uintptr_t>(0x1234));  // unknown stream
    x.b = const_cast<char*>("ok");
    x.c = &ctx.va_list;
    x.d = reinterpret_cast<void*>(1);  // marks the vfprintf shape
    x.kind = 1;
    CHECK(fl::test::RunOpSeh(&runFileOp, &x));  // must not fault
    CHECK(x.ret != 0ull);                      // nonzero = honest error (sign-agnostic)
}
