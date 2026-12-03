#include "base/log.h"
#include "hle/libkernel_equeue.h"

#include "base/sysv.h"
#include "hle/equeue.h"
#include "hle/kernel_errors.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

// The guest's kevent view: byte-compatible with GuestEvent (static_assert).
uint32_t FL_SYSV_ABI KernelCreateEqueue(uint64_t* out, const char* name) {
    if (out == nullptr || name == nullptr) return kErrorEinval;
    Equeue* eq = nullptr;
    *out = EqueueCreate(&eq);
    FL_LOG("fl: evq create handle=%llx name=%s",
           static_cast<unsigned long long>(*out), name);
    return 0;
}

uint32_t FL_SYSV_ABI KernelDeleteEqueue(uint64_t handle) {
    return EqueueDestroy(handle) ? 0 : kErrorEinval;
}

uint32_t FL_SYSV_ABI KernelAddUserEvent(uint64_t handle, int id) {
    Equeue* eq = EqueueLookup(handle);
    if (eq == nullptr) return kErrorEinval;
    FL_LOG("fl: evq add handle=%llx id=%d",
           static_cast<unsigned long long>(handle), id);
    return eq->AddUserEvent(id, /*edge=*/false);
}

uint32_t FL_SYSV_ABI KernelDeleteUserEvent(uint64_t handle, int id) {
    Equeue* eq = EqueueLookup(handle);
    if (eq == nullptr) return kErrorEinval;
    return eq->DeleteUserEvent(id);
}

uint32_t FL_SYSV_ABI KernelTriggerUserEvent(uint64_t handle, int32_t id, void* udata) {
    Equeue* eq = EqueueLookup(handle);
    if (eq == nullptr) return kErrorEinval;
    FL_LOG("fl: evq trigger handle=%llx id=%d",
           static_cast<unsigned long long>(handle), id);
    return eq->TriggerUserEvent(id, udata);
}

uint32_t FL_SYSV_ABI KernelWaitEqueue(uint64_t handle, GuestEvent* out, int32_t maxOut,
                                      int32_t* numOut, const uint32_t* timeoutUs) {
    Equeue* eq = EqueueLookup(handle);
    if (eq == nullptr) return kErrorEinval;
    return eq->Wait(out, maxOut, numOut, timeoutUs);
}

}  // namespace

void InstallLibkernelEqueue(fl::nids::Registry* reg) {
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelCreateEqueue")}, &KernelCreateEqueue);
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelDeleteEqueue")}, &KernelDeleteEqueue);
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelAddUserEvent")}, &KernelAddUserEvent);
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelDeleteUserEvent")}, &KernelDeleteUserEvent);
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelTriggerUserEvent")}, &KernelTriggerUserEvent);
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelWaitEqueue")}, &KernelWaitEqueue);
}

}  // namespace fl::hle
