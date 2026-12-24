#pragma once
#include <cstdint>
namespace fl::gpu {
inline uint32_t UiShaderAdditionalParams(uint64_t psAddress) {
  switch (psAddress) {
    case 0x16da85100ull: return 0x02;  // PARAM1
    case 0x16daac500ull: return 0x06;  // PARAM1..2
    case 0x16da8ae00ull: return 0x0e;  // PARAM1..3
    case 0x16da8de00ull: return 0x7e;  // PARAM1..6
    default: return 0;
  }
}
}  // namespace fl::gpu
