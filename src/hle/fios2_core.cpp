#include "hle/fios2_core.h"

#include <chrono>

#include "hle/fios2_handles.h"

namespace fl::hle {
namespace {

bool g_initialized = false;
Fios2Mount g_mount;

}  // namespace

uint64_t Fios2TimeGetCurrent() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

uint64_t Fios2TimeIntervalFromNs(uint64_t ns) {
    return ns;  // ns identity — see the header comment for why this is valid.
}

bool Fios2IsInitialized() { return g_initialized; }

int32_t Fios2Init(const void* /*params*/) {
    if (g_initialized) return kFiosErrorEinval;  // double init rejected
    g_initialized = true;
    return 0;
}

void Fios2Terminate() { g_initialized = false; }

void Fios2SetMount(const Fios2Mount& mount) { g_mount = mount; }

const Fios2Mount& Fios2GetMount() { return g_mount; }

void Fios2ResetForTest() {
    g_initialized = false;
    g_mount = Fios2Mount();
    Fios2HandlesReset();
}

}  // namespace fl::hle
