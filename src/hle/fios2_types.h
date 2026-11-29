#pragma once
// libSceFios2 shared shapes and constants. Every ABI fact here is pinned
// (ADR-006): the game's call-site disassembly + public Fios2 prototypes
// (VitaShell GPL, anyps5 GPL) agree on the shapes below.
#include <cstdint>

namespace fl::hle {

// The op-attr the game passes FIRST to every call (24 bytes, laid out at
// the game's own call site: {deadline, callback, userPtr}). May be NULL.
struct Fios2OpAttr {
    uint64_t deadline = 0;
    void (*callback)() = nullptr;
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

// Fios2 errors are 0x80020000 | FreeBSD errno (same family as
// src/hle/kernel_errors.h; refined from prx constants if the game's
// error handling disagrees).
constexpr int32_t kFiosErrorEnoent = static_cast<int32_t>(0x80020002);
constexpr int32_t kFiosErrorEbadf = static_cast<int32_t>(0x80020009);
constexpr int32_t kFiosErrorEinval = static_cast<int32_t>(0x80020016);

}  // namespace fl::hle
