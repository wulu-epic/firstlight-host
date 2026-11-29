#include "hle/libkernel_sync.h"

#include "base/sysv.h"
#include "hle/kernel_errors.h"
#include "hle/sync_objects.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

uint32_t FL_SYSV_ABI KernelCreateSema(Sema** out, const char* name, uint32_t /*attr*/,
                                      int32_t initCount, int32_t maxCount,
                                      const void* /*opt*/) {
    if (out == nullptr || name == nullptr || initCount < 0 || maxCount <= 0 ||
        initCount > maxCount) {
        return kErrorEinval;
    }
    *out = new Sema(name, initCount, maxCount);
    return 0;
}

uint32_t FL_SYSV_ABI KernelDeleteSema(Sema* sema) {
    if (sema == nullptr) return kErrorEinval;
    delete sema;
    return 0;
}

uint32_t FL_SYSV_ABI KernelSignalSema(Sema* sema, int32_t count) {
    if (sema == nullptr) return kErrorEinval;
    return sema->Signal(count);
}

uint32_t FL_SYSV_ABI KernelWaitSema(Sema* sema, int32_t need, const uint32_t* timeoutUs) {
    if (sema == nullptr) return kErrorEinval;
    return sema->Wait(need, timeoutUs);
}

uint32_t FL_SYSV_ABI KernelCreateEventFlag(EventFlag** out, const char* name,
                                           uint32_t /*attr*/, uint64_t initPattern,
                                           const void* /*opt*/) {
    if (out == nullptr || name == nullptr) return kErrorEinval;
    *out = new EventFlag(name, initPattern);
    return 0;
}

uint32_t FL_SYSV_ABI KernelDeleteEventFlag(EventFlag* flag) {
    if (flag == nullptr) return kErrorEinval;
    delete flag;
    return 0;
}

uint32_t FL_SYSV_ABI KernelSetEventFlag(EventFlag* flag, uint64_t bits) {
    if (flag == nullptr) return kErrorEinval;
    return flag->Set(bits);
}

uint32_t FL_SYSV_ABI KernelWaitEventFlag(EventFlag* flag, uint64_t pattern, uint32_t mode,
                                         uint64_t* result, const uint32_t* timeoutUs) {
    if (flag == nullptr) return kErrorEinval;
    return flag->Wait(pattern, mode, result, timeoutUs);
}

}  // namespace

void InstallLibkernelSync(fl::nids::Registry* reg) {
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelCreateSema")}, &KernelCreateSema);
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelDeleteSema")}, &KernelDeleteSema);
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelSignalSema")}, &KernelSignalSema);
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelWaitSema")}, &KernelWaitSema);
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelCreateEventFlag")}, &KernelCreateEventFlag);
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelDeleteEventFlag")}, &KernelDeleteEventFlag);
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelSetEventFlag")}, &KernelSetEventFlag);
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelWaitEventFlag")}, &KernelWaitEventFlag);
}

}  // namespace fl::hle
