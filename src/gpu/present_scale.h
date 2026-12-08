#pragma once

#include <cstdint>

namespace fl::gpu {

// Fit tightly packed BGRA pixels to the output while preserving aspect ratio.
// Source and destination must be distinct and have positive dimensions.
void ScaleBgraToFit(const void* source, uint32_t width, uint32_t height,
                    void* output, uint32_t outWidth, uint32_t outHeight);

}  // namespace fl::gpu
