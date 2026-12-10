#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace fl::gpu {

struct GnmImageDescriptor {
    uint64_t baseAddress;
    uint32_t width;
    uint32_t height;
    uint32_t depth;
    uint32_t pitch;
    uint32_t dataFormat;
    uint32_t numberFormat;
    uint32_t type;
    uint32_t tileMode;
    uint32_t baseLevel;
    uint32_t lastLevel;
    std::array<uint32_t, 4> destinationSelect;
};

std::optional<GnmImageDescriptor> DecodeGnmImageDescriptor(
    std::span<const uint32_t, 8> words);

struct GnmBufferDescriptor {
    uint64_t baseAddress;
    uint32_t stride;
    uint32_t records;

    uint64_t ByteSize() const;
};

std::optional<GnmBufferDescriptor> DecodeGnmBufferDescriptor(
    std::span<const uint32_t, 4> words);

}  // namespace fl::gpu
