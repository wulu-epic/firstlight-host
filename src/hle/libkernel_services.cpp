// P2.9 small real services: Sysmodule (modules are always "loaded" in
// HLE), UserService (one fixed local user), SystemService parameter
// queries. Signatures verified against OpenOrbis headers (GPL-3.0).
#include <cstring>

#include "base/sysv.h"
#include "hle/service_error_stubs.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

// User id convention: the port exposes one local user, id 1.
constexpr int32_t kDefaultUserId = 1;

int32_t FL_SYSV_ABI SysmoduleLoad(int32_t /*moduleId*/) { return 0; }
int32_t FL_SYSV_ABI SysmoduleUnload(int32_t /*moduleId*/) { return 0; }

int32_t FL_SYSV_ABI UserServiceInitialize(void* /*params*/) { return 0; }
int32_t FL_SYSV_ABI UserServiceTerminate() { return 0; }
int32_t FL_SYSV_ABI UserServiceGetInitialUser(int32_t* out) {
    if (out == nullptr) return -1;
    *out = kDefaultUserId;
    return 0;
}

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
      &UserServiceGetInitialUser);
    r("libSceSystemService", "libSceSystemService", "sceSystemServiceParamGetInt",
      &SystemServiceParamGetInt);
    r("libSceSystemService", "libSceSystemService", "sceSystemServiceHideSplashScreen",
      &SystemServiceHideSplashScreen);
}

}  // namespace fl::hle
