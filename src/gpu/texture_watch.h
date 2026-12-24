#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>

namespace fl::gpu {
struct TextureWatchSample {
    uint64_t head = 0;
    uint64_t mid = 0;
    bool zero = true;
};

template <typename IsReadable>
std::optional<TextureWatchSample> ReadTextureWatch(uintptr_t base, size_t midOffset,
                                                  IsReadable readable) {
    constexpr size_t windowBytes = 16 * sizeof(uint32_t);
    if (base > (std::numeric_limits<uintptr_t>::max)() - windowBytes ||
        midOffset > (std::numeric_limits<uintptr_t>::max)() - base - windowBytes ||
        !readable(base, windowBytes) || !readable(base + midOffset, windowBytes))
        return std::nullopt;

    TextureWatchSample sample;
    const auto hashWindow = [&](uintptr_t address) {
        uint32_t words[16];
        std::memcpy(words, reinterpret_cast<const void*>(address), sizeof(words));
        uint64_t hash = 0;
        for (const auto word : words) {
            hash = hash * 31 + word;
            sample.zero = sample.zero && word == 0;
        }
        return hash;
    };
    sample.head = hashWindow(base);
    sample.mid = hashWindow(base + midOffset);
    return sample;
}
}  // namespace fl::gpu
