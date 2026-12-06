#pragma once
#include <cstdint>

namespace fl::hle {

// Orbis kernel error codes: 0x80020000 | POSIX errno. Source: OpenOrbis
// orbis/_types/errors.h (GPL-3.0). Add constants as they are first used;
// this header is the single source of truth for stub error returns.
constexpr int32_t kErrorEinval = static_cast<int32_t>(0x80020016);    // EINVAL
constexpr int32_t kErrorEtimedout = static_cast<int32_t>(0x8002003C);  // ETIMEDOUT
constexpr int32_t kErrorEnomem = static_cast<int32_t>(0x8002000C);     // ENOMEM
// EAGAIN=35: same BSD errno family as the two anchors above
// (EINVAL=22, ETIMEDOUT=60), used for "no event pending" poll answers.
constexpr int32_t kErrorEagain = static_cast<int32_t>(0x80020023);  // EAGAIN
// EBUSY=16: the trylock "already held" answer (POSIX errno 16, same family).
constexpr int32_t kErrorEbusy = static_cast<int32_t>(0x80020010);    // EBUSY

}  // namespace fl::hle
