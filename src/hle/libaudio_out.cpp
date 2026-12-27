#include "libaudio_out.h"

#include <algorithm>
#include <cstdlib>
#include <array>
#include <chrono>
#include <map>
#include <mutex>
#include <thread>

#include "../base/fl_timer.h"
#include "../base/log.h"
#include "kernel_errors.h"
#include "nids/nid_derive.h"  // NidValueFrom11

namespace fl::hle {
namespace {
bool g_audioOutInited = false;
int g_audioOutNextHandle = 1;
using AudioClock = std::chrono::steady_clock;
struct AudioPort {
    int64_t frames;
    AudioClock::duration grain;
    AudioClock::time_point ready{};
};
std::mutex g_audioOutMutex;
std::map<int64_t, AudioPort> g_audioPorts;
}  // namespace

int64_t FL_SYSV_ABI AudioOutInit() {
    const std::lock_guard lock(g_audioOutMutex);
    if (g_audioOutInited) {
        FL_LOG("fl: sceAudioOutInit -> 0x8026000e (already init)");
        return kAudioOutErrorAlreadyInit;
    }
    g_audioOutInited = true;
    FL_LOG("fl: sceAudioOutInit -> 0");
    return 0;
}

void ResetAudioOutState() {
    const std::lock_guard lock(g_audioOutMutex);
    g_audioOutInited = false;
    g_audioOutNextHandle = 1;
    g_audioPorts.clear();
}

int AudioOutOpenCount() {
    const std::lock_guard lock(g_audioOutMutex);
    return static_cast<int>(g_audioPorts.size());
}

int64_t FL_SYSV_ABI AudioOutOpen(int64_t userId, int64_t type, int64_t index,
                                 int64_t numBuf, int64_t freq, int64_t flags) {
    if (numBuf <= 0 || numBuf > 2048 || freq <= 0 || freq > 192000) return kErrorEinval;
    const auto grain = std::chrono::duration_cast<AudioClock::duration>(
        std::chrono::duration<double>(static_cast<double>(numBuf) / static_cast<double>(freq)));
    const std::lock_guard lock(g_audioOutMutex);
    const int handle = g_audioOutNextHandle++;
    g_audioPorts.emplace(handle, AudioPort{numBuf, grain});
    FL_LOG("fl: sceAudioOutOpen user=%lld type=%lld idx=%lld numBuf=%lld freq=%lld "
           "flags=%llx -> %d",
           static_cast<long long>(userId), static_cast<long long>(type),
           static_cast<long long>(index), static_cast<long long>(numBuf),
           static_cast<long long>(freq), static_cast<unsigned long long>(flags),
           handle);
    return handle;
}

int64_t FL_SYSV_ABI AudioOutOutputs(const AudioOutOutputParam* params, uint32_t count) {
    constexpr uint32_t kMaxPorts = 25;
    if (!params || count == 0 || count > kMaxPorts) return kErrorEinval;

    AudioClock::time_point ready;
    int64_t frames = 0;
    {
        const std::lock_guard lock(g_audioOutMutex);
        ready = AudioClock::now();
        std::array<AudioPort*, kMaxPorts> ports{};
        for (uint32_t i = 0; i < count; ++i) {
            const auto port = g_audioPorts.find(params[i].handle);
            if (port == g_audioPorts.end()) return kErrorEinval;
            ports[i] = &port->second;
            if (std::find(ports.begin(), ports.begin() + i, ports[i]) != ports.begin() + i)
                return kErrorEinval;
            if (i == 0) frames = ports[i]->frames;
            if (ports[i]->frames != frames) return kErrorEinval;
            ready = (std::max)(ready, ports[i]->ready);
        }
        // Preserve the guest's buffer pacing even when the host has no PCM sink.
        // A batch submits its ports together and waits for the preceding grain.
        for (uint32_t i = 0; i < count; ++i) {
            if (params[i].samples) ports[i]->ready = ready + ports[i]->grain;
        }
    }
    // FL_AUDIO_UNPACED=1: diagnostic - skip the silent-sink pacing sleep to
    // measure how much of the frame loop's wall time is audio pacing.
    static const bool unpaced =
        std::getenv("FL_AUDIO_UNPACED") != nullptr;
    if (!unpaced) {
        fl::diag::ScopedPhase sleepTimer(fl::diag::kPhaseAudioSleep);
        std::this_thread::sleep_until(ready);
    }
    return frames;
}

int64_t FL_SYSV_ABI AudioOutOutput(int32_t handle, const void* samples) {
    const AudioOutOutputParam param{handle, samples};
    const int64_t result = AudioOutOutputs(&param, 1);
    return result > 0 && !samples ? 0 : result;
}

int64_t FL_SYSV_ABI AudioOutSetVolume(int64_t handle, int64_t mask,
                                      int64_t volumesPtr) {
    FL_LOG("fl: sceAudioOutSetVolume handle=%lld mask=%llx vols=%llx -> 0",
           static_cast<long long>(handle),
           static_cast<unsigned long long>(mask),
           static_cast<unsigned long long>(volumesPtr));
    return 0;
}

int64_t FL_SYSV_ABI AudioOutClose(int64_t handle) {
    const std::lock_guard lock(g_audioOutMutex);
    if (g_audioPorts.erase(handle) == 0) {
        FL_LOG("fl: sceAudioOutClose REJECT handle=%lld (issued range 1..%d) "
               "-> 0x80020016",
               static_cast<long long>(handle), g_audioOutNextHandle - 1);
        return kErrorEinval;
    }
    FL_LOG("fl: sceAudioOutClose handle=%lld -> 0",
           static_cast<long long>(handle));
    return 0;
}

void InstallLibaudioOut(nids::Registry* reg) {
    // nid JfEPXVxhFqA = the slot-0xe97a28 import record (sceAudioOutInit).
    // Names are inferred labels (ADR-006); the contract above is pinned
    // from the guest's compare at 0x9397af..0x9397b8.
    uint64_t nid = 0;
    if (nids::NidValueFrom11("JfEPXVxhFqA", &nid)) {
        reg->RegisterFn({"libSceAudioOut", "libSceAudioOut", nid}, &AudioOutInit);
    }
    // NIDs below are the slot-import records (flinspect --slot), not
    // derived from the inferred names (ADR-006): Open slot 0xe98150,
    // Close slot 0xe98158, SetVolume slot 0xe98170.
    if (nids::NidValueFrom11("ekNvsT22rsY", &nid)) {
        reg->RegisterFn({"libSceAudioOut", "libSceAudioOut", nid}, &AudioOutOpen);
    }
    if (nids::NidValueFrom11("b+uAV89IlxE", &nid)) {
        reg->RegisterFn({"libSceAudioOut", "libSceAudioOut", nid},
                        &AudioOutSetVolume);
    }
    if (nids::NidValueFrom11("s1--uE9mBFw", &nid)) {
        reg->RegisterFn({"libSceAudioOut", "libSceAudioOut", nid}, &AudioOutClose);
    }
    if (nids::NidValueFrom11("QOQtbeDqsT4", &nid)) {
        reg->RegisterFn({"libSceAudioOut", "libSceAudioOut", nid}, &AudioOutOutput);
    }
    if (nids::NidValueFrom11("w3PdaSTSwGE", &nid)) {
        reg->RegisterFn({"libSceAudioOut", "libSceAudioOut", nid}, &AudioOutOutputs);
    }
}

}  // namespace fl::hle
