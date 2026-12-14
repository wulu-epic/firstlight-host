#pragma once

#include <algorithm>
#include <array>
#include <optional>
#include <span>

#include "gpu/draw_executor.h"
#include "gpu/gnm_image_descriptor.h"
#include "shaders/gcn_spirv.h"

namespace fl::gpu {

// G12-157/159: sites and image versions derived from the decoded shader.
inline constexpr std::array<fl::shaders::PsResourceBinding, 5> kMenu11Images{{
    {16, 6, 0}, {0, 0, 0}, {0, 6, 6}, {0, 6, 7}, {20, 7, 0}}};
inline constexpr std::array<fl::shaders::PsResourceBinding, 2> kMenu11Samplers{{
    {8, 1}, {16, 9}}};
inline constexpr std::array<fl::shaders::PsResourceBinding, 9> kMenu11Scalars{{
    {12, 3}, {16, 11, 0, false, 30}, {0, 10, 0, false, 62},
    {4, 8, 0, false, 67}, {0, 8, 0, false, 136},
    {20, 11, 0, false, 251}, {20, 11, 0, false, 252},
    {0, 11, 0, false, 277}, {0, 11, 0, false, 278}}};

struct Menu11Resources {
    GnmImageDescriptor imageEntry;
    GnmImageDescriptor imagePrior;
    GnmImageDescriptor imageHistory;
    GnmBufferDescriptor scalar50;
    GnmBufferDescriptor scalar60;
    GnmBufferDescriptor scalar70;
    std::array<uint32_t, 4> samplerPoint;
    std::array<uint32_t, 4> samplerLinear;
};

// Mode 14 uses the source-derived 128x64 padded candidate extent (G12-43).
// This guard does not establish a detile map or compression metadata semantics.
inline size_t Menu11GuestStorageBytes(const GnmImageDescriptor& d) {
    if (d.dataFormat != 12 || d.width == 0 || d.height == 0 || d.pitch < d.width)
        return 0;
    if (d.tileMode == 8 || d.tileMode == 31) return size_t{d.pitch} * d.height * 8;
    if (d.tileMode == 14) {
        const size_t pitch = (size_t{d.pitch} + 127) / 128 * 128;
        const size_t height = (size_t{d.height} + 63) / 64 * 64;
        return pitch * height * 8;
    }
    return 0;
}

inline bool Menu11GuestImageIsUsable(const GnmImageDescriptor& d,
                                      std::span<const uint8_t> bytes) {
    const size_t expected = Menu11GuestStorageBytes(d);
    if (!expected || bytes.size() != expected) return false;
    if (d.tileMode == 8 || d.tileMode == 31) return true;
    return std::ranges::all_of(bytes, [](uint8_t byte) { return byte == 0; });
}

// The table's records come from the shader's static reaching definitions.
// This routine validates descriptors only; it does not read guest payloads.
inline std::optional<Menu11Resources> DecodeMenu11Resources(
    const DrawPlan& plan, std::span<const uint32_t, 32> table) {
    const auto entry = DecodeGnmImageDescriptor(std::span(plan.userDataPs).first<8>());
    const auto prior = DecodeGnmImageDescriptor(table.subspan<0, 8>());
    const auto history = DecodeGnmImageDescriptor(table.subspan<8, 8>());
    const auto b50 = DecodeGnmBufferDescriptor(table.subspan<20, 4>());
    const auto b60 = DecodeGnmBufferDescriptor(table.subspan<24, 4>());
    const auto b70 = DecodeGnmBufferDescriptor(table.subspan<28, 4>());
    const auto imageOk = [](const GnmImageDescriptor& d, uint32_t numberFormat) {
        return d.type == 9 && d.depth == 1 && d.dataFormat == 12 &&
               d.numberFormat == numberFormat && d.baseLevel == 0 && d.lastLevel == 0 &&
               d.width > 0 && d.width <= 1920 && d.height > 0 && d.height <= 1920 &&
               d.pitch >= d.width && d.destinationSelect == std::array<uint32_t, 4>{6, 5, 4, 7};
    };
    const auto bufferOk = [](const GnmBufferDescriptor& b, size_t minimum) {
        const auto bytes = b.ByteSize();
        return b.baseAddress >= 0x1000000ull && bytes >= minimum &&
               bytes <= 65536 && (bytes % 4) == 0;
    };
    if (!entry || !prior || !history || !b50 || !b60 || !b70 ||
        !imageOk(*entry, 0) || !imageOk(*prior, 7) || !imageOk(*history, 7) ||
        !bufferOk(*b50, 144) || !bufferOk(*b60, 128) || !bufferOk(*b70, 88))
        return std::nullopt;
    Menu11Resources result{*entry, *prior, *history, *b50, *b60, *b70, {}, {}};
    std::copy_n(plan.userDataPs + 8, 4, result.samplerPoint.begin());
    std::copy_n(table.begin() + 16, 4, result.samplerLinear.begin());
    // G12-70: accept only the captured clamp-to-edge point / linear pair.
    // Additional sampler states need their own Vulkan decoding.
    constexpr std::array<uint32_t, 4> point{0x892, 0xfff000, 0x05000000, 0};
    constexpr std::array<uint32_t, 4> linear{0x892, 0xfff000, 0x06500000, 0};
    if (result.samplerPoint != point || result.samplerLinear != linear)
        return std::nullopt;
    return result;
}

}  // namespace fl::gpu
