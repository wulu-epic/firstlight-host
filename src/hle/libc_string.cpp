// libc string/memory surface (C99 signatures, direct host forwarding).
// Portability: strcasecmp is POSIX-only (no MSVC) — local implementations.
#include <atomic>
#include <cctype>
#include <cstring>
#include <cwchar>

#include "base/sysv.h"
#include "hle/libc_all.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

int CaseCmp(const char* a, const char* b, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        const unsigned char ca = static_cast<unsigned char>(a[i]);
        const unsigned char cb = static_cast<unsigned char>(b[i]);
        if (ca == 0 || cb == 0) return ca - cb;
        const int d = tolower(ca) - tolower(cb);
        if (d != 0) return d;
    }
    return 0;
}

void* FL_SYSV_ABI LcMemcpy(void* d, const void* s, size_t n) {
    // L120: the movie read-path's chunk copies (1MB) crash on a NULL
    // source - log every large memcpy with the guest return address to
    // pinpoint the caller and the struct field it passes as src.
    if (n >= 0x40000) {
        static std::atomic<uint32_t> nBig{0};
        if (nBig.fetch_add(1) < 16) {
            std::fprintf(stderr,
                         "fl: [memtrace] memcpy d=%p s=%p n=%#zx "
                         "ret=%p\n",
                         d, s, n, _ReturnAddress());
        }
    }
    return memcpy(d, s, n);
}
void* FL_SYSV_ABI LcMemmove(void* d, const void* s, size_t n) { return memmove(d, s, n); }
void* FL_SYSV_ABI LcMemset(void* d, int c, size_t n) { return memset(d, c, n); }
int32_t FL_SYSV_ABI LcMemcmp(const void* a, const void* b, size_t n) {
    return memcmp(a, b, n);
}
size_t FL_SYSV_ABI LcStrlen(const char* s) { return strlen(s); }
char* FL_SYSV_ABI LcStrcpy(char* d, const char* s) { return strcpy(d, s); }
char* FL_SYSV_ABI LcStrncpy(char* d, const char* s, size_t n) { return strncpy(d, s, n); }
char* FL_SYSV_ABI LcStrcat(char* d, const char* s) { return strcat(d, s); }
char* FL_SYSV_ABI LcStrncat(char* d, const char* s, size_t n) { return strncat(d, s, n); }
int32_t FL_SYSV_ABI LcStrcmp(const char* a, const char* b) { return strcmp(a, b); }
int32_t FL_SYSV_ABI LcStrncmp(const char* a, const char* b, size_t n) {
    return strncmp(a, b, n);
}
int32_t FL_SYSV_ABI LcStrcasecmp(const char* a, const char* b) {
    return CaseCmp(a, b, static_cast<size_t>(-1));
}
int32_t FL_SYSV_ABI LcStrncasecmp(const char* a, const char* b, size_t n) {
    return CaseCmp(a, b, n);
}
char* FL_SYSV_ABI LcStrchr(const char* s, int c) {
    return const_cast<char*>(strchr(s, c));
}
char* FL_SYSV_ABI LcStrrchr(const char* s, int c) {
    return const_cast<char*>(strrchr(s, c));
}
char* FL_SYSV_ABI LcStrstr(const char* h, const char* n) {
    return const_cast<char*>(strstr(h, n));
}
size_t FL_SYSV_ABI LcStrcspn(const char* s, const char* rej) { return strcspn(s, rej); }
size_t FL_SYSV_ABI LcWcslen(const wchar_t* s) { return wcslen(s); }
size_t FL_SYSV_ABI LcWcsrtombs(char* d, const wchar_t** src, size_t n, void* /*mbstate*/) {
    mbstate_t st{};
    return wcsrtombs(d, src, n, &st);
}

}  // namespace

void InstallLibcString(fl::nids::Registry* reg) {
    auto r = [reg](const char* name, void* fn) {
        reg->RegisterFn({"libc", "libc", nids::NidValue(name)},
                        reinterpret_cast<nids::StubFn>(fn));
    };
    r("memcpy", &LcMemcpy);
    r("memmove", &LcMemmove);
    r("memset", &LcMemset);
    r("memcmp", &LcMemcmp);
    r("strlen", &LcStrlen);
    r("strcpy", &LcStrcpy);
    r("strncpy", &LcStrncpy);
    r("strcat", &LcStrcat);
    r("strncat", &LcStrncat);
    r("strcmp", &LcStrcmp);
    r("strncmp", &LcStrncmp);
    r("strcasecmp", &LcStrcasecmp);
    r("strncasecmp", &LcStrncasecmp);
    r("strchr", &LcStrchr);
    r("strrchr", &LcStrrchr);
    r("strstr", &LcStrstr);
    r("strcspn", &LcStrcspn);
    r("wcslen", &LcWcslen);
    r("wcsrtombs", &LcWcsrtombs);
}

}  // namespace fl::hle
