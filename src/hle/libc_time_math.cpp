// libc time + math surface. struct tm layouts differ between Orbis
// (FreeBSD: tm_gmtoff/tm_zone) and the host CRT — the guest tm is
// converted field-by-field, never forwarded as raw bytes.
#include <cmath>
#include <cstdint>
#include <ctime>

#include "base/sysv.h"
#include "hle/libc_all.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

// FreeBSD/Orbis struct tm: 9 x i32, then tm_gmtoff (i64) + tm_zone (ptr).
struct GuestTm {
    int32_t sec, min, hour, mday, mon, year, wday, yday, isdst;
    int64_t gmtoff;
    char* zone;
};

void ToHost(const GuestTm& g, struct tm* h) {
    *h = {};
    h->tm_sec = g.sec;
    h->tm_min = g.min;
    h->tm_hour = g.hour;
    h->tm_mday = g.mday;
    h->tm_mon = g.mon;
    h->tm_year = g.year;
    h->tm_wday = g.wday;
    h->tm_yday = g.yday;
    h->tm_isdst = g.isdst;
}

void FromHost(const struct tm& h, GuestTm* g) {
    g->sec = h.tm_sec;
    g->min = h.tm_min;
    g->hour = h.tm_hour;
    g->mday = h.tm_mday;
    g->mon = h.tm_mon;
    g->year = h.tm_year;
    g->wday = h.tm_wday;
    g->yday = h.tm_yday;
    g->isdst = h.tm_isdst;
    g->gmtoff = 0;
    g->zone = nullptr;
}

int64_t FL_SYSV_ABI LcTime(int64_t* out) {
    const int64_t t = static_cast<int64_t>(std::time(nullptr));
    if (out != nullptr) *out = t;
    return t;
}

int64_t FL_SYSV_ABI LcMktime(GuestTm* g) {
    if (g == nullptr) return -1;
    struct tm h;
    ToHost(*g, &h);
    const std::time_t t = mktime(&h);
    if (t != static_cast<std::time_t>(-1)) FromHost(h, g);  // normalized
    return static_cast<int64_t>(t);
}

int32_t FL_SYSV_ABI LcGmtimeS(GuestTm* out, const int64_t* in) {
    if (out == nullptr || in == nullptr) return 22;  // EINVAL
    const std::time_t t = static_cast<std::time_t>(*in);
    struct tm h{};
#ifdef _WIN32
    if (gmtime_s(&h, &t) != 0) return 22;
#else
    if (gmtime_r(&t, &h) == nullptr) return 22;
#endif
    FromHost(h, out);
    return 0;
}

size_t FL_SYSV_ABI LcStrftime(char* buf, size_t max, const char* fmt, const GuestTm* g) {
    if (buf == nullptr || fmt == nullptr || g == nullptr) return 0;
    struct tm h;
    ToHost(*g, &h);
    return strftime(buf, max, fmt, &h);
}

float FL_SYSV_ABI LcAcosf(float x) { return acosf(x); }
float FL_SYSV_ABI LcAsinf(float x) { return asinf(x); }
float FL_SYSV_ABI LcAtanf(float x) { return atanf(x); }
double FL_SYSV_ABI LcAtan2(double y, double x) { return atan2(y, x); }
float FL_SYSV_ABI LcAtan2f(float y, float x) { return atan2f(y, x); }
float FL_SYSV_ABI LcExp2f(float x) { return exp2f(x); }
float FL_SYSV_ABI LcExpf(float x) { return expf(x); }
float FL_SYSV_ABI LcFmodf(float x, float y) { return fmodf(x, y); }
float FL_SYSV_ABI LcFrexpf(float x, int32_t* exp) { return frexpf(x, exp); }
float FL_SYSV_ABI LcLdexpf(float x, int32_t exp) { return ldexpf(x, exp); }
double FL_SYSV_ABI LcPow(double x, double y) { return pow(x, y); }
float FL_SYSV_ABI LcPowf(float x, float y) { return powf(x, y); }
float FL_SYSV_ABI LcTanf(float x) { return tanf(x); }

}  // namespace

void InstallLibcTimeMath(fl::nids::Registry* reg) {
    auto r = [reg](const char* name, void* fn) {
        reg->RegisterFn({"libc", "libc", nids::NidValue(name)},
                        reinterpret_cast<nids::StubFn>(fn));
    };
    r("time", &LcTime);
    r("mktime", &LcMktime);
    r("gmtime_s", &LcGmtimeS);
    r("strftime", &LcStrftime);
    r("acosf", &LcAcosf);
    r("asinf", &LcAsinf);
    r("atanf", &LcAtanf);
    r("atan2", &LcAtan2);
    r("atan2f", &LcAtan2f);
    r("exp2f", &LcExp2f);
    r("expf", &LcExpf);
    r("fmodf", &LcFmodf);
    r("frexpf", &LcFrexpf);
    r("ldexpf", &LcLdexpf);
    r("pow", &LcPow);
    r("powf", &LcPowf);
    r("tanf", &LcTanf);
}

}  // namespace fl::hle
