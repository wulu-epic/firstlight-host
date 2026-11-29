#pragma once
// libkernel services (small real services: Sysmodule, UserService,
// SystemService). Service shapes are call-site-verified where marked.
#include <cstdint>

#include "base/sysv.h"

namespace fl::nids {
class Registry;
}

namespace fl::hle {

// The port's single local user; shared by all UserService entry points.
constexpr int32_t kDefaultUserId = 1;

int32_t FL_SYSV_ABI SceUserServiceGetLoginUserIdList(int32_t* userIds);
int32_t FL_SYSV_ABI SceUserServiceGetInitialUser(int32_t* out);
int32_t FL_SYSV_ABI SceSystemServiceParamGetString(int32_t paramId, char* buf,
                                                   uint32_t bufSize);
int32_t FL_SYSV_ABI SceSystemServiceGetDisplaySafeAreaInfo(void* out);

void InstallSmallServices(fl::nids::Registry* reg);

}  // namespace fl::hle
