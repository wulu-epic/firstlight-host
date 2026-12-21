#pragma once
#include <cstdint>
namespace fl::gpu {
inline bool UiShaderNeedsSecondVarying(uint64_t psAddress) {
  return psAddress == 0x16da85100ull;
}
}  // namespace fl::gpu
