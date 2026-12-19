#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace fl::gpu {
// Check large zero-filled staging buffers using the CRT's vectorized compare,
// then identify the exact first byte only in the first differing block.
inline bool FirstNonZero(const void* bytes, size_t count, size_t* outOffset) {
    static constexpr std::array<uint8_t, 4096> zeros{};
    const auto* p = static_cast<const uint8_t*>(bytes);
    for (size_t base = 0; base < count;) {
        const size_t size = (std::min)(zeros.size(), count - base);
        if (std::memcmp(p + base, zeros.data(), size) != 0) {
            for (size_t i = 0; i < size; ++i) {
                if (p[base + i] != 0) {
                    *outOffset = base + i;
                    return true;
                }
            }
        }
        base += size;
    }
    return false;
}
}  // namespace fl::gpu
