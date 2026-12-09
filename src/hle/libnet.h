// libSceNet boot stubs - contracts pinned from the eboot's call sites
// (ADR-006).  The socket-error path at guest 0x6df9f3..0x6dfa04 does:
//
//   0x6df9f3: call 0xa6a1e0        ; sceNetErrnoLoc  -> must be int*
//   0x6df9f8: mov edi, dword ptr [rax]   ; read *errnoLoc  (FAULT if the
//                                        ; stub returns -1: crash at
//                                        ; guest 0x6df9f8, session 30)
//   0x6df9fa: mov esi, 0xd3
//   0x6df9ff: call 0x6e1300        ; the engine's error report
//
// so sceNetErrnoLoc must return a POINTER to a persistent errno int
// (the libc __error contract).  sceNetSocket (slot 0xe97cc8) failing is
// legitimate and the engine handles it gracefully once the errno loc
// works; it returns -1 with the errno set (honest "no networking yet").
#ifndef FL_HLE_LIBNET_H_
#define FL_HLE_LIBNET_H_

#include <cstdint>

#include "nids/import_registry.h"

namespace fl::hle {

// int* sceNetErrnoLoc(void): stable pointer to this thread's net errno.
int64_t FL_SYSV_ABI NetErrnoLoc();

// int sceNetSocket(const char* name, int domain, int type, int proto):
// honest "not supported" (-1) with the net errno set to ENOSYS.
int64_t FL_SYSV_ABI NetSocket(int64_t namePtr, int64_t domain, int64_t type,
                              int64_t proto);

// G7-52: teardown and address formatting (the fatal "-1 cascade" fix).
int64_t FL_SYSV_ABI NetTerm();
int64_t FL_SYSV_ABI NetInetNtop(int64_t af, int64_t srcPtr, int64_t dstPtr,
                                int64_t size);

void InstallLibnet(nids::Registry* reg);

}  // namespace fl::hle

#endif  // FL_HLE_LIBNET_H_
