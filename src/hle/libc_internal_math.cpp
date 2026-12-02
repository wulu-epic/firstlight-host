#include "hle/libc_internal_math.h"

#include <cmath>

#include "base/sysv.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

// Float flavor ("_F" prefix): argument and result in xmm0 as float.
float FL_SYSV_ABI ImFSin(float x) { return std::sin(x); }
float FL_SYSV_ABI ImFSinh(float x) { return std::sinh(x); }
float FL_SYSV_ABI ImFLog(float x) { return std::log(x); }

// Bare names: double flavor.
double FL_SYSV_ABI ImSin(double x) { return std::sin(x); }
double FL_SYSV_ABI ImLog(double x) { return std::log(x); }

}  // namespace

// __isfinitef: C99 float isfinite probe (trap log showed ~15 calls per
// frame; a pure classification is all the callers use).
int32_t FL_SYSV_ABI IsFiniteF(float x) { return std::isfinite(x) ? 1 : 0; }

void InstallLibcInternalMath(nids::Registry* registry) {
    struct Entry {
        const char* name;
        void* fn;
    };
    const Entry entries[] = {
        {"_FSin", reinterpret_cast<void*>(&ImFSin)},
        {"_FSinh", reinterpret_cast<void*>(&ImFSinh)},
        {"_FLog", reinterpret_cast<void*>(&ImFLog)},
        {"_Sin", reinterpret_cast<void*>(&ImSin)},
        {"_Log", reinterpret_cast<void*>(&ImLog)},
        {"__isfinitef", reinterpret_cast<void*>(&IsFiniteF)},
    };
    for (const Entry& e : entries) {
        registry->RegisterFn({"libc", "libc", nids::NidValue(e.name)}, e.fn);
    }
}

}  // namespace fl::hle
