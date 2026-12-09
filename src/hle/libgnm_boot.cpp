// Boot-advance GNM stubs - contracts pinned from the target's own
// queue-setup wrapper (see libgnm_boot.h). These are NOT the GNM driver;
// they let the boot proceed past queue setup to reveal the next surface.
#include "hle/libgnm_boot.h"

#include "nids/import_registry.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

int32_t FL_SYSV_ABI GnmDispatchDirect(uint32_t* buffer, uint32_t size,
                                     uint32_t x, uint32_t y, uint32_t z,
                                     uint32_t flags) {
    constexpr uint32_t kDispatchDwords = 9;
    if (buffer == nullptr || size != kDispatchDwords ||
        ((x | y | z) & 0x80000000u) != 0) return -1;

    // Type 3 DISPATCH_DIRECT: four payload words on the compute lane.
    constexpr uint32_t kDispatchCompute = 0xc0031502u;
    buffer[0] = kDispatchCompute | (flags & 1u);
    buffer[1] = x;
    buffer[2] = y;
    buffer[3] = z;
    buffer[4] = (flags & 0x18u) | 1u;
    // The firmware's trailing NOP consumes the remaining four words.
    buffer[5] = 0xc0021000u;
    buffer[6] = 0;
    return 0;
}

}  // namespace

int32_t FL_SYSV_ABI SceGnmMapComputeQueue(uint32_t /*pipeId*/, uint32_t /*queueId*/,
                              void* /*ringBase*/, uint32_t /*ringSize*/,
                              void* /*outSlot*/) {
    // >= 0 = mapped queue handle (0 = queue 0); the caller zeroes its out
    // slot itself, so the stub writes nothing.
    return 0;
}

uint32_t FL_SYSV_ABI SceGnmDispatchInitDefaultHardwareState(void* /*buffer*/,
                                                uint32_t /*capacityInDwords*/) {
    // Dwords written: 0 - no hardware-state packets yet (Phase 3); the
    // caller's buffer pointer simply does not advance.
    return 0;
}

// ADR-015 boot-advance no-op (session 28e): sceGnmSubmitDone is reached
// only through the engine's indirect method dispatch (no static call
// site exists to decode - thunk 0xa6a8c0 has E8/rel32/imm/abs xrefs),
// with the observed shape (0, workload obj, stack ctx). The trap's
// 0xFFFFFFFF read as "failure"; 0 is the honest no-op answer. Left on
// the call-site-unverified triage list (PROGRESS) until a consumer pins
// the real contract.
int32_t FL_SYSV_ABI SceGnmSubmitDone(uint64_t /*handle*/, void* /*obj*/,
                                    void* /*ctx*/) {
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
    r("sceGnmDispatchDirect", reinterpret_cast<void*>(&GnmDispatchDirect));
    r("sceGnmSubmitDone", reinterpret_cast<void*>(&SceGnmSubmitDone));
}

}  // namespace fl::hle
