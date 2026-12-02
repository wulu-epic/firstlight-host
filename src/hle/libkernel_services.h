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
// sceUserServiceGetEvent(event{u32 type; u32 userId}) - call-site
// pinned at guest 0x181c49: return 0 = event filled (low dword type, 1
// seen at the cmp-1 login branch), nonzero = no event. The first poll
// delivers the boot-time LOGIN for kDefaultUserId (the PS4's login
// happens before the frontend advances); later polls answer
// kErrorEagain. ResetUserServiceEventForTest rewinds the one-shot.
int32_t FL_SYSV_ABI SceUserServiceGetEvent(int32_t* eventOut);
void ResetUserServiceEventForTest();
// sceSystemServiceGetStatus(status) - call-site pinned at 0x181d65:
// status+0 = eventNum (count of pending system events; <= 0 skips the
// receive loop), return 0 = answered. Deterministic answer: 0 pending.
int32_t FL_SYSV_ABI SceSystemServiceGetStatus(int32_t* statusOut);
int32_t FL_SYSV_ABI SceSystemServiceParamGetString(int32_t paramId, char* buf,
                                                   uint32_t bufSize);
int32_t FL_SYSV_ABI SceSystemServiceGetDisplaySafeAreaInfo(void* out);

void InstallSmallServices(fl::nids::Registry* reg);

}  // namespace fl::hle
