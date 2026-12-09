// libSceNetCtl boot stubs - contracts pinned from the eboot's call sites
// (ADR-006: the names below are inferred labels; the CONTRACTS are
// call-site-verified. See PROGRESS.md E53c/E54).
//
//   guest 0x6cf9a8:  int fn(int* state)   - engine tests `ret == 0 &&
//                     *state == 3` (0x6cf9ad..0x6cf9bc), so state 3 is the
//                     engine's own "connected" compare (SCE_NET_CTL_STATE_
//                     IPObtained).  NID uBPlr0lbuiI (libSceNetCtl).
//   guest 0x6cf9d4:  int fn(handler, arg, int* id) - callback registration
//                     (handler is a code pointer at guest 0x6cfb60, the id
//                     is stored at arg+0x18 by the caller). NID UJ+Z7Q+4ck0.
//
// The previous trap fallback returned a generic failure, the engine's
// `sete al` saw non-zero and left its net-state manager pool unassigned
// (pool index -1) - pool_alloc(-1) then faulted (guest 0x8b215b).
#ifndef FL_HLE_LIBNETCTL_H_
#define FL_HLE_LIBNETCTL_H_

#include <cstdint>
#include <vector>

#include "nids/import_registry.h"

namespace fl::hle {

struct NetctlCallback {
    uint64_t handler = 0;
    uint64_t arg = 0;
    int id = 0;
};

struct NetctlState {
    std::vector<NetctlCallback> callbacks;
    int nextId = 1;
};

NetctlState& NetctlStateInstance();
void ResetNetctlState();

// int (int* state): writes 3 (IPObtained) and returns 0; rejects bad
// pointers with kErrorEinval (honest, logged).
int64_t FL_SYSV_ABI NetctlGetState(int64_t statePtr);
// int (handler, arg, int* id): assigns id, records the registration,
// returns 0; rejects a bad id pointer with kErrorEinval.
int64_t FL_SYSV_ABI NetctlRegisterCallback(int64_t handler, int64_t arg,
                                           int64_t idPtr);

// G7-52: info query and teardown (the fatal "-1 cascade" fix).
int64_t FL_SYSV_ABI NetctlGetInfo(int64_t code, int64_t infoPtr);
int64_t FL_SYSV_ABI NetctlTerm();

void InstallLibnetctl(nids::Registry* reg);

}  // namespace fl::hle

#endif  // FL_HLE_LIBNETCTL_H_
