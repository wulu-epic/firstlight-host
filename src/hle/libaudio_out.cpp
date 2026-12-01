#include "libaudio_out.h"

#include "../base/log.h"
#include "kernel_errors.h"
#include "nids/nid_derive.h"  // NidValueFrom11

namespace fl::hle {
namespace {
bool g_audioOutInited = false;
int g_audioOutNextHandle = 1;
int g_audioOutOpenCount = 0;
}  // namespace

int64_t FL_SYSV_ABI AudioOutInit() {
    if (g_audioOutInited) {
        FL_LOG("fl: sceAudioOutInit -> 0x8026000e (already init)");
        return kAudioOutErrorAlreadyInit;
    }
    g_audioOutInited = true;
    FL_LOG("fl: sceAudioOutInit -> 0");
    return 0;
}

void ResetAudioOutState() {
    g_audioOutInited = false;
    g_audioOutNextHandle = 1;
    g_audioOutOpenCount = 0;
}

int AudioOutOpenCount() { return g_audioOutOpenCount; }

int64_t FL_SYSV_ABI AudioOutOpen(int64_t userId, int64_t type, int64_t index,
                                 int64_t numBuf, int64_t freq, int64_t flags) {
    const int handle = g_audioOutNextHandle++;
    ++g_audioOutOpenCount;
    FL_LOG("fl: sceAudioOutOpen user=%lld type=%lld idx=%lld numBuf=%lld freq=%lld "
           "flags=%llx -> %d",
           static_cast<long long>(userId), static_cast<long long>(type),
           static_cast<long long>(index), static_cast<long long>(numBuf),
           static_cast<long long>(freq), static_cast<unsigned long long>(flags),
           handle);
    return handle;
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
    if (handle < 1 || handle >= g_audioOutNextHandle) {
        FL_LOG("fl: sceAudioOutClose REJECT handle=%lld (issued range 1..%d) "
               "-> 0x80020016",
               static_cast<long long>(handle), g_audioOutNextHandle - 1);
        return kErrorEinval;
    }
    --g_audioOutOpenCount;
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
}

}  // namespace fl::hle
