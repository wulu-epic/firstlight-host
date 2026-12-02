#include "media/yuv_to_bgra.h"

#include <algorithm>

namespace fl::media {
namespace {

inline unsigned Clamp255(int v) {
    return static_cast<unsigned>(std::min(255, std::max(0, v)));
}

}  // namespace

void I420ToBgra(const uint8_t* y, int yStride,
                const uint8_t* u, int uStride,
                const uint8_t* v, int vStride,
                int width, int height,
                uint8_t* dst, int dstStride) {
    // BT.601 limited range, 8.8 fixed point:
    //   R = 1.164*(Y-16)  + 1.596*(V-128)
    //   G = 1.164*(Y-16)  - 0.813*(V-128) - 0.391*(U-128)
    //   B = 1.164*(Y-16)  + 2.018*(U-128)
    for (int row = 0; row < height; ++row) {
        const uint8_t* yRow = y + static_cast<size_t>(row) * yStride;
        const uint8_t* uRow = u + static_cast<size_t>(row / 2) * uStride;
        const uint8_t* vRow = v + static_cast<size_t>(row / 2) * vStride;
        uint8_t* out = dst + static_cast<size_t>(row) * dstStride;
        for (int col = 0; col < width; ++col) {
            const int yy = (static_cast<int>(yRow[col]) - 16) * 298;
            const int uu = static_cast<int>(uRow[col / 2]) - 128;
            const int vv = static_cast<int>(vRow[col / 2]) - 128;
            const int r = (yy + 409 * vv + 128) >> 8;
            const int g = (yy - 100 * uu - 208 * vv + 128) >> 8;
            const int b = (yy + 516 * uu + 128) >> 8;
            out[col * 4 + 0] = static_cast<uint8_t>(Clamp255(b));
            out[col * 4 + 1] = static_cast<uint8_t>(Clamp255(g));
            out[col * 4 + 2] = static_cast<uint8_t>(Clamp255(r));
            out[col * 4 + 3] = 255;
        }
    }
}

}  // namespace fl::media
