#include "gpu/present_scale.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <vector>

namespace fl::gpu {

void ScaleBgraToFit(const void* source, uint32_t width, uint32_t height,
                    void* output, uint32_t outWidth, uint32_t outHeight) {
    constexpr size_t kPixelBytes = 4;
    const size_t outBytes = size_t{outWidth} * outHeight * kPixelBytes;
    if (width == outWidth && height == outHeight) {
        std::memcpy(output, source, outBytes);
        return;
    }

    const auto fitWidth = static_cast<uint32_t>(std::clamp(
        uint64_t{width} * outHeight / height, uint64_t{1}, uint64_t{outWidth}));
    const auto fitHeight = static_cast<uint32_t>(std::clamp(
        uint64_t{height} * outWidth / width, uint64_t{1}, uint64_t{outHeight}));
    if (fitWidth != outWidth || fitHeight != outHeight) {
        std::memset(output, 0, outBytes);
    }
    const auto* src = static_cast<const uint8_t*>(source);
    auto* dst = static_cast<uint8_t*>(output);
    const uint32_t left = (outWidth - fitWidth) / 2;
    const uint32_t top = (outHeight - fitHeight) / 2;

    // Sample the source pixel nearest each destination pixel center.
    std::vector<size_t> offsets(fitWidth);
    for (uint32_t x = 0; x < fitWidth; ++x) {
        offsets[x] = ((uint64_t{x} * width + width / 2) / fitWidth) * kPixelBytes;
    }
    for (uint32_t y = 0; y < fitHeight; ++y) {
        const size_t srcY = (uint64_t{y} * height + height / 2) / fitHeight;
        const uint8_t* srcRow = src + srcY * width * kPixelBytes;
        uint8_t* dstRow = dst + (size_t{top + y} * outWidth + left) * kPixelBytes;
        for (uint32_t x = 0; x < fitWidth; ++x) {
            std::memcpy(dstRow + x * kPixelBytes, srcRow + offsets[x], kPixelBytes);
        }
    }
}

}  // namespace fl::gpu
