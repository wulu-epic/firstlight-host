#pragma once
// SysV variadic support for HLE stubs (P2.6). The guest is SysV-ABI; on
// clang-cl we cannot va_start in sysv_abi functions, so variadic stubs
// capture the register args as named parameters (VA_ARGS) and build a
// SysV va_list (third_party/shad_printf, derived from shadPS4 GPL-2.0+).
// The v* family receives the guest's own SysV va_list pointer directly.
#include <cstddef>

#include "va_ctx.h"

namespace fl::hle {

using SysvVaList = Common::VaList;
using SysvVaCtx = Common::VaCtx;

// Formats into buf (NUL-terminated when n > 0). Returns the would-be
// length like vsnprintf. buf may be nullptr when n == 0.
int SysvFormat(char* buf, size_t n, const char* fmt, SysvVaList* va);

}  // namespace fl::hle
