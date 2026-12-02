#pragma once
// I420 -> BGRA conversion (BT.601 limited range, the video-default matrix).
// Pure and deterministic so the splash path is testable without any decoder.
#include <cstdint>

namespace fl::media {

// Converts w x h pixels from I420 planes (strides in bytes) to BGRA rows
// (dstStride in bytes).  Values are clamped to 0..255; alpha is 255.
void I420ToBgra(const uint8_t* y, int yStride,
                const uint8_t* u, int uStride,
                const uint8_t* v, int vStride,
                int width, int height,
                uint8_t* dst, int dstStride);

}  // namespace fl::media
