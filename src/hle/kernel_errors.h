#pragma once
#include <cstdint>

namespace fl::hle {

// Orbis kernel error codes: 0x80020000 | POSIX errno. Source: OpenOrbis
// orbis/_types/errors.h (GPL-3.0). Add constants as they are first used;
// this header is the single source of truth for stub error returns.
constexpr int32_t kErrorEinval = static_cast<int32_t>(0x80020016);    // EINVAL
constexpr int32_t kErrorEtimedout = static_cast<int32_t>(0x8002003C);  // ETIMEDOUT
constexpr int32_t kErrorEnomem = static_cast<int32_t>(0x8002000C);     // ENOMEM

}  // namespace fl::hle
