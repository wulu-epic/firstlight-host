// P2.9 small real services: Sysmodule (modules are always "loaded" in
// HLE), UserService (one fixed local user), SystemService parameter
// queries. Signatures verified against OpenOrbis headers (GPL-3.0).
#include <cstring>

#include "base/sysv.h"
#include "hle/kernel_errors.h"
#include "hle/libkernel_services.h"
#include "hle/service_error_stubs.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

int32_t FL_SYSV_ABI SysmoduleLoad(int32_t /*moduleId*/) { return 0; }
int32_t FL_SYSV_ABI SysmoduleUnload(int32_t /*moduleId*/) { return 0; }

int32_t FL_SYSV_ABI UserServiceInitialize(void* /*params*/) { return 0; }
int32_t FL_SYSV_ABI UserServiceTerminate() { return 0; }

int32_t FL_SYSV_ABI SystemServiceParamGetInt(int32_t paramId, int32_t* value) {
    if (value == nullptr) return -1;
    switch (paramId) {
        case 1:  // language: English
            *value = 1;
            break;
        default:  // everything else: neutral default, query answered
            *value = 0;
            break;
    }
    return 0;
}

int32_t FL_SYSV_ABI SystemServiceHideSplashScreen() { return 0; }

}  // namespace

int32_t FL_SYSV_ABI SceUserServiceGetInitialUser(int32_t* out) {
    if (out == nullptr) return -1;
    *out = kDefaultUserId;
    return 0;
}

int32_t FL_SYSV_ABI SceUserServiceGetLoginUserIdList(int32_t* userIds) {
    if (userIds == nullptr) return -1;
    // Single local user first; the game treats -1 as "no user". Extent:
    // exactly 4 entries (frame-pinned at the call site).
    userIds[0] = kDefaultUserId;
    userIds[1] = -1;
    userIds[2] = -1;
    userIds[3] = -1;
    return 0;
}

int32_t FL_SYSV_ABI SceSystemServiceParamGetString(int32_t paramId, char* buf,
                                                   uint32_t bufSize) {
    if (buf == nullptr || bufSize == 0) return -1;
    // paramId 6: the string the target's config loader copies verbatim
    // (call-site pinned; value SUPPORTED — language tag, refined by use).
    const char* value = nullptr;
    if (paramId == 6) value = "en-US";
    if (value == nullptr) return kErrorEinval;
    const size_t n = std::strlen(value);
    if (n + 1 > bufSize) return kErrorEinval;
    std::memcpy(buf, value, n + 1);
    return 0;
}

int32_t FL_SYSV_ABI SceSystemServiceGetDisplaySafeAreaInfo(void* out) {
    if (out == nullptr) return -1;
    // Full-screen safe area: ratio 1.0 at +0 (the field both call sites
    // read and clamp), no insets through 16 bytes.
    auto* words = static_cast<uint32_t*>(out);
    words[0] = 0x3F800000;  // 1.0f
    words[1] = 0;
    words[2] = 0;
    words[3] = 0;
    return 0;
}

void InstallSmallServices(fl::nids::Registry* reg) {
    auto r = [reg](const char* mod, const char* lib, const char* name, void* fn) {
        reg->RegisterFn({mod, lib, nids::NidValue(name)},
                        reinterpret_cast<nids::StubFn>(fn));
    };
    r("libSceSysmodule", "libSceSysmodule", "sceSysmoduleLoadModule", &SysmoduleLoad);
    r("libSceSysmodule", "libSceSysmodule", "sceSysmoduleUnloadModule", &SysmoduleUnload);
    r("libSceUserService", "libSceUserService", "sceUserServiceInitialize",
      &UserServiceInitialize);
    r("libSceUserService", "libSceUserService", "sceUserServiceTerminate",
      &UserServiceTerminate);
    r("libSceUserService", "libSceUserService", "sceUserServiceGetInitialUser",
      reinterpret_cast<void*>(&SceUserServiceGetInitialUser));
    r("libSceUserService", "libSceUserService", "sceUserServiceGetLoginUserIdList",
      reinterpret_cast<void*>(&SceUserServiceGetLoginUserIdList));
    r("libSceSystemService", "libSceSystemService", "sceSystemServiceParamGetInt",
      &SystemServiceParamGetInt);
    r("libSceSystemService", "libSceSystemService", "sceSystemServiceParamGetString",
      reinterpret_cast<void*>(&SceSystemServiceParamGetString));
    r("libSceSystemService", "libSceSystemService",
      "sceSystemServiceGetDisplaySafeAreaInfo",
      reinterpret_cast<void*>(&SceSystemServiceGetDisplaySafeAreaInfo));
    r("libSceSystemService", "libSceSystemService", "sceSystemServiceHideSplashScreen",
      &SystemServiceHideSplashScreen);
}

}  // namespace fl::hle
