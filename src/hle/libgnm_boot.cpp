// Boot-advance GNM stubs — contracts pinned from the target's own
// queue-setup wrapper (see libgnm_boot.h). These are NOT the GNM driver;
// they let the boot proceed past queue setup to reveal the next surface.
#include "hle/libgnm_boot.h"

#include "nids/import_registry.h"
#include "nids/nid_derive.h"

namespace fl::hle {

int32_t FL_SYSV_ABI SceGnmMapComputeQueue(uint32_t /*pipeId*/, uint32_t /*queueId*/,
                              void* /*ringBase*/, uint32_t /*ringSize*/,
                              void* /*outSlot*/) {
    // >= 0 = mapped queue handle (0 = queue 0); the caller zeroes its out
    // slot itself, so the stub writes nothing.
    return 0;
}

uint32_t FL_SYSV_ABI SceGnmDispatchInitDefaultHardwareState(void* /*buffer*/,
                                                uint32_t /*capacityInDwords*/) {
    // Dwords written: 0 — no hardware-state packets yet (Phase 3); the
    // caller's buffer pointer simply does not advance.
    return 0;
}

void InstallLibGnmBoot(fl::nids::Registry* reg) {
    const char* mod = "libSceGnmDriver";
    auto r = [reg, mod](const char* name, void* fn) {
        reg->RegisterFn({mod, mod, nids::NidValue(name)},
                        reinterpret_cast<nids::StubFn>(fn));
    };
    r("sceGnmMapComputeQueue", reinterpret_cast<void*>(&SceGnmMapComputeQueue));
    r("sceGnmDispatchInitDefaultHardwareState",
      reinterpret_cast<void*>(&SceGnmDispatchInitDefaultHardwareState));
}

}  // namespace fl::hle
