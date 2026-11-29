// libSceLibcInternal math tests. The float/double flavors are pinned by
// real-eboot call-site evidence: the game loaded the argument with
// `vmovss xmm0` right before calling _FSin and the observed argument bits
// were float constants (0x3fc90fdb = pi/2f, 0x40490fdb = pif).
#include "hle/libc_internal_math.h"
#include "nids/nid_derive.h"
#include "test_harness.h"

#include <cmath>
#include <cstring>

namespace {

template <typename T>
T As(fl::nids::StubFn f) {
    return reinterpret_cast<T>(f);
}

}  // namespace

TEST(libc_math_float_flavor_evidence_pinned) {
    fl::nids::Registry reg;
    fl::hle::InstallLibcInternalMath(&reg);
    using FSinFn = float(FL_SYSV_ABI*)(float);
    auto fsin = As<FSinFn>(reg.Resolve({"libc", "libc", fl::nids::NidValue("_FSin")}));
    CHECK(fsin != nullptr);

    // The exact observed call from the game's math init.
    float halfPi;
    const unsigned bits = 0x3fc90fdb;  // pi/2f, as captured at the call site
    std::memcpy(&halfPi, &bits, sizeof halfPi);
    CHECK(std::fabs(fsin(halfPi) - 1.0f) < 1e-6f);
    CHECK(std::fabs(fsin(0.0f)) < 1e-7f);

    // Float ABI, not double: passing float bits must give the float
    // interpretation (a double reading of 0x3fc90fdb is denormal junk).
    const unsigned piBits = 0x40490fdb;  // pif
    float pi;
    std::memcpy(&pi, &piBits, sizeof pi);
    CHECK(std::fabs(fsin(pi)) < 1e-5f);  // sin(pi) ~ 0
}

TEST(libc_math_family_registers_and_computes) {
    fl::nids::Registry reg;
    fl::hle::InstallLibcInternalMath(&reg);
    using FLogFn = float(FL_SYSV_ABI*)(float);
    using FSinhFn = float(FL_SYSV_ABI*)(float);
    using SinFn = double(FL_SYSV_ABI*)(double);
    using LogFn = double(FL_SYSV_ABI*)(double);
    auto flog = As<FLogFn>(reg.Resolve({"libc", "libc", fl::nids::NidValue("_FLog")}));
    auto fsinh = As<FSinhFn>(reg.Resolve({"libc", "libc", fl::nids::NidValue("_FSinh")}));
    auto sin = As<SinFn>(reg.Resolve({"libc", "libc", fl::nids::NidValue("_Sin")}));
    auto log = As<LogFn>(reg.Resolve({"libc", "libc", fl::nids::NidValue("_Log")}));
    CHECK(flog != nullptr && fsinh != nullptr && sin != nullptr && log != nullptr);

    CHECK(std::fabs(flog(1.0f)) < 1e-7f);
    CHECK(std::fabs(fsinh(0.0f)) < 1e-7f);
    CHECK(std::fabs(sin(0.0)) < 1e-12);
    CHECK(std::fabs(log(1.0)) < 1e-12);
    CHECK(std::fabs(sin(1.5707963267948966) - 1.0) < 1e-9);
    CHECK(std::fabs(log(2.718281828459045) - 1.0) < 1e-9);

    // Domain edges keep the standard semantics (the guest may probe them).
    CHECK(std::isinf(log(0.0f)));
    CHECK(std::isnan(flog(-1.0f)));
}
