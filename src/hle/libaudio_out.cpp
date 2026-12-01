#include "libaudio_out.h"

#include "../base/log.h"
#include "nids/nid_derive.h"  // NidValueFrom11

namespace fl::hle {
namespace {
bool g_audioOutInited = false;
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

void ResetAudioOutState() { g_audioOutInited = false; }

void InstallLibaudioOut(nids::Registry* reg) {
    // nid JfEPXVxhFqA = the slot-0xe97a28 import record (sceAudioOutInit).
    // Names are inferred labels (ADR-006); the contract above is pinned
    // from the guest's compare at 0x9397af..0x9397b8.
    uint64_t nid = 0;
    if (nids::NidValueFrom11("JfEPXVxhFqA", &nid)) {
        reg->RegisterFn({"libSceAudioOut", "libSceAudioOut", nid}, &AudioOutInit);
    }
}

}  // namespace fl::hle
