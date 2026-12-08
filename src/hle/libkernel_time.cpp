#include "hle/libkernel_time.h"

#include <chrono>
#include <thread>

#include "hle/kernel_errors.h"
#include "hle/fios2_completion.h"
#include "nids/nid_derive.h"

namespace fl::hle {

int32_t FL_SYSV_ABI sceKernelUsleep(uint32_t usec) {
    // G6-20: the back-off entry is a delivery pump point - the engine's
    // frame loop parks on these sleeps while waiting for an archive
    // completion, and the parked thread must keep the op-delivery
    // trigger alive. Completions deliberately not pumped (session-28).
    GuestPumpTick();
    std::this_thread::sleep_for(std::chrono::microseconds(usec));
    return 0;
}

int32_t FL_SYSV_ABI sceKernelGettimeofday(SceKernelTimeval* tv) {
    if (tv == nullptr) return kErrorEinval;
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    const auto sec = std::chrono::duration_cast<std::chrono::seconds>(now);
    const auto usec = std::chrono::duration_cast<std::chrono::microseconds>(now - sec);
    tv->tvSec = static_cast<int64_t>(sec.count());
    tv->tvUsec = static_cast<int64_t>(usec.count());
    return 0;
}

uint64_t FL_SYSV_ABI sceKernelGetTscFrequency() {
    using Period = std::chrono::steady_clock::period;
    return static_cast<uint64_t>(Period::den) / static_cast<uint64_t>(Period::num);
}

int32_t FL_SYSV_ABI sceKernelIsNeoMode() {
    // Pinned target is the base PS4 game (ADR-004); CUSA00575 v1.04
    // predates the Neo revision, so no Neo mode exists to report.
    return 0;
}

void registerLibkernelTime(nids::Registry& registry) {
    const std::string module = "libkernel";
    const std::string library = "libkernel";
    registry.RegisterFn({module, library, nids::NidValue("sceKernelUsleep")},
                        &sceKernelUsleep);
    registry.RegisterFn({module, library, nids::NidValue("sceKernelGettimeofday")},
                        &sceKernelGettimeofday);
    registry.RegisterFn({module, library, nids::NidValue("sceKernelGetTscFrequency")},
                        &sceKernelGetTscFrequency);
    registry.RegisterFn({module, library, nids::NidValue("sceKernelIsNeoMode")},
                        &sceKernelIsNeoMode);
}

}  // namespace fl::hle
