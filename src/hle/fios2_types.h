#pragma once
// libSceFios2 shared shapes and constants. Every ABI fact here is pinned
// (ADR-006): the game's call-site disassembly + public Fios2 prototypes
// (VitaShell GPL, anyps5 GPL) agree on the shapes below.
#include <cstdint>

#include "base/sysv.h"

namespace fl::hle {

// Completion callback, pinned from the game's own trampoline (file-vaddr
// 0x202ea0): called as cb(userPtr, opHandle, event, code) with event == 1
// at completion and a negative Fios2 error in code on failure. ARG2 IS
// THE FIOS2 OP HANDLE, not a status (session 28: the end consumer feeds
// it to sceFiosOpGetActualCount and sceFiosOpDelete - thunks 0xa69100 /
// 0xa690f0). The deferred queue carries the handle (session 28b fix;
// tests: fios2_callback_arg2_is_the_op_handle_even_on_error).
// The 4th argument is an INVISIBLE passthrough - the trampoline forwards
// rcx untouched to its handler (guest 0x202ec0), which uses it as the
// RESULT CODE: 0 = success, anything else is written to op->+0x7c and
// read back as the error (session 21: host garbage in rcx aborted the
// shader workload). Every fact is call-site evidence (ADR-006): arg1 is
// dereferenced exactly like the game's job object ([x+0x18] -> lock inc
// [+0x10], matching the dispatcher at 0x202d33), i.e. arg1 is the
// attr's userPtr.
using Fios2Callback = int32_t (FL_SYSV_ABI *)(void* userPtr, int32_t status,
                                              int32_t event, int32_t code);

// The op-attr the game passes FIRST to every call (24 bytes, laid out at
// the game's own call site: {deadline, callback, userPtr}). May be NULL.
struct Fios2OpAttr {
    uint64_t deadline = 0;
    Fios2Callback callback = nullptr;
    void* userPtr = nullptr;
};
static_assert(sizeof(Fios2OpAttr) == 24, "op attr overlay size");

// The file-handle slot width is 32-bit (pinned: the game's FHReadSync call
// site loads the handle with `mov esi, dword ptr [...]`). Handles are
// never written wider than 4 guest bytes (stack-canary stomp regression,
// tests/libkernel_pthread_test.cpp).
using Fios2Fh = uint32_t;

// Op handles are small positive integers (SceFiosOp, 32-bit result regs).
using Fios2Op = int32_t;

// SceFiosOpenParams: the game passes a pointer to its request object's
// field; openFlags lives at offset 0 (public SceFiosOpenParams layout).
// Flag bits follow the public SCE_FIOS_O_* constants.
constexpr uint32_t kFiosOpenRead = 0x00000001;
constexpr uint32_t kFiosOpenWrite = 0x00000002;
struct Fios2OpenParams {
    uint32_t openFlags = kFiosOpenRead;
    uint32_t pad = 0;
};

// The shipped libSceFios2's Stat submits 0x50 bytes (0x54d0). Its
// StatSync conversion (0xb030) also pins field offsets and Unix ns.
struct Fios2Stat {
    uint64_t size = 0;
    int64_t accessedNs = 0;
    int64_t modifiedNs = 0;
    int64_t createdNs = 0;
    uint32_t flags = 0;
    uint32_t reserved[9]{};
    uint64_t mode = 0;
};
static_assert(sizeof(Fios2Stat) == 0x50);

// Fios2 errors are 0x80020000 | FreeBSD errno (same family as
// src/hle/kernel_errors.h; refined from prx constants if the game's
// error handling disagrees).
constexpr int32_t kFiosErrorEnoent = static_cast<int32_t>(0x80020002);
constexpr int32_t kFiosErrorEbadf = static_cast<int32_t>(0x80020009);
constexpr int32_t kFiosErrorEinval = static_cast<int32_t>(0x80020016);

}  // namespace fl::hle
