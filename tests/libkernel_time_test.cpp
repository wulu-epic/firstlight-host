// Tests for hle/libkernel_time.h — host-side behavior + registration
// against the pinned worklist keys (synthetic/host calls only; the NID
// values are hashes from docs/worklists/CUSA00575-v1.04.json, which the
// project tracks as identifiers, not game data — Hard Rule 1).
#include <chrono>
#include <cstdint>
#include <ctime>
#include <string>

#include "hle/kernel_errors.h"
#include "hle/libkernel_time.h"
#include "nids/nid_derive.h"
#include "test_harness.h"

namespace {

// Derivation <-> worklist cross-check: these values pin the exact import
// keys the loader must resolve (docs/worklists/CUSA00575-v1.04.json).
TEST(libkernel_time_nid_keys_match_worklist) {
    CHECK_EQ(fl::nids::NidValue("sceKernelUsleep"), 0xc78a73152dd737d6ull);
    CHECK_EQ(fl::nids::NidValue("sceKernelGettimeofday"), 0xad3650a371a4377aull);
    CHECK_EQ(fl::nids::NidValue("sceKernelGetTscFrequency"), 0x6e4ded7fded23dd6ull);
    CHECK_EQ(fl::nids::NidValue("sceKernelIsNeoMode"), 0x627050512b5cc95aull);
}

TEST(libkernel_usleep_sleeps) {
    const auto t0 = std::chrono::steady_clock::now();
    CHECK_EQ(fl::hle::sceKernelUsleep(2000), 0);
    const auto elapsed = std::chrono::steady_clock::now() - t0;
    CHECK(elapsed >= std::chrono::microseconds(1500));  // scheduling slack
}

TEST(libkernel_gettimeofday_fills_fields) {
    fl::hle::SceKernelTimeval tv{0, 0};
    CHECK_EQ(fl::hle::sceKernelGettimeofday(&tv), 0);
    CHECK(tv.tvUsec >= 0 && tv.tvUsec < 1000000);
    const auto now = static_cast<int64_t>(std::time(nullptr));
    CHECK(tv.tvSec >= now - 5 && tv.tvSec <= now + 5);
}

TEST(libkernel_gettimeofday_rejects_null) {
    CHECK_EQ(fl::hle::sceKernelGettimeofday(nullptr), fl::hle::kErrorEinval);
}

TEST(libkernel_tsc_frequency_nonzero_and_stable) {
    const uint64_t f = fl::hle::sceKernelGetTscFrequency();
    CHECK(f > 0);
    CHECK_EQ(f, fl::hle::sceKernelGetTscFrequency());
}

TEST(libkernel_is_neo_mode_is_base_console) {
    CHECK_EQ(fl::hle::sceKernelIsNeoMode(), 0);
}

TEST(libkernel_time_registers_resolvable_stubs) {
    fl::nids::Registry reg;
    fl::hle::registerLibkernelTime(reg);
    CHECK_EQ(reg.Count(), 4u);
    const fl::nids::ImportKey key{"libkernel", "libkernel",
                                  fl::nids::NidValue("sceKernelUsleep")};
    auto fn = reg.Resolve(key);
    CHECK(fn != nullptr);
    // Call through the resolved pointer with the true signature.
    using UsleepFn = int32_t(FL_SYSV_ABI*)(uint32_t);
    CHECK_EQ(reinterpret_cast<UsleepFn>(fn)(100), 0);
    // Unregistered keys stay unresolved (ADR-006).
    CHECK(reg.Resolve({"libkernel", "libkernel", fl::nids::NidValue("sceKernelNope")}) ==
          nullptr);
}

}  // namespace
