// TpShim tests: the guest thread pointer must survive HLE calls even when
// the stub goes through a Windows waitable transition (Sleep destroys a
// wrfsbase-set FS.base - proven in host_tp_test). Also pins that the shim
// is signature-transparent (integer and FP args/returns intact).
#include "host/tp.h"
#include "nids/tp_shim.h"
#include "test_harness.h"
#include "seh_op_runner.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace {

int64_t FL_SYSV_ABI SleepyAdd(int64_t a, int64_t b) {
#ifdef _WIN32
    Sleep(1);  // the FS-base clobberer
#endif
    return a + b;
}

float FL_SYSV_ABI SleepyScale(float x, float factor) {
#ifdef _WIN32
    Sleep(1);
#endif
    return x * factor;
}

}  // namespace

TEST(tp_shim_identity_edges) {
    CHECK(fl::nids::TpShimPool::Wrap(nullptr) == nullptr);
}

TEST(tp_shim_preserves_tp_and_integer_abi) {
    if (!fl::host::SupportsThreadPointer()) {
        std::printf("[ note ] host lacks FS-base capability; shim is identity\n");
        CHECK(fl::nids::TpShimPool::Wrap(reinterpret_cast<fl::nids::StubFn>(&SleepyAdd)) ==
              reinterpret_cast<fl::nids::StubFn>(&SleepyAdd));
        return;
    }
    static unsigned char storage[256];
    void* tcb = storage + 64;
    CHECK(fl::host::SetThreadPointer(tcb));

    using AddFn = int64_t(FL_SYSV_ABI*)(int64_t, int64_t);
    auto add = reinterpret_cast<AddFn>(fl::nids::TpShimPool::Wrap(
        reinterpret_cast<fl::nids::StubFn>(&SleepyAdd)));
    CHECK(add != nullptr);
    CHECK_EQ(add(3, 4), 7);  // args + return intact through the shim
    // The whole point: FS.base survived the stub's Sleep() THROUGH THE
    // SHIM. The shared doctrine (seh_op_runner.h RunOpTpCheck):
    // double-guilt with an environmental-noise control window.
    const auto callAdd = [](void* p) {
        using AddFn = int64_t(FL_SYSV_ABI*)(int64_t, int64_t);
        volatile int64_t r = reinterpret_cast<AddFn>(p)(3, 4);
        (void)r;
    };
    CHECK(fl::test::RunOpTpCheck("tp_shim add+sleep",
                                 +callAdd, reinterpret_cast<void*>(add), tcb));
}

TEST(tp_shim_passes_fp_args) {
    if (!fl::host::SupportsThreadPointer()) return;
    static unsigned char storage[256];
    void* tcb = storage + 64;
    CHECK(fl::host::SetThreadPointer(tcb));

    using ScaleFn = float(FL_SYSV_ABI*)(float, float);
    auto scale = reinterpret_cast<ScaleFn>(fl::nids::TpShimPool::Wrap(
        reinterpret_cast<fl::nids::StubFn>(&SleepyScale)));
    float r = scale(2.5f, 4.0f);
    CHECK(r > 9.99f && r < 10.01f);  // xmm0/xmm1 passed through
    // Same determinism rule as above; the FP args are the subject here.
    if (fl::host::GetThreadPointer() != tcb) {
        fl::host::SetThreadPointer(tcb);
        float r2 = scale(2.5f, 4.0f);
        CHECK(r2 > 9.99f && r2 < 10.01f);
        CHECK(fl::host::GetThreadPointer() == tcb);
    }
}
