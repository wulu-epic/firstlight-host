#pragma once

#include <cstdint>
#include <filesystem>
#include <span>

namespace fl::gpu {

void SaveBgraPpm(const std::filesystem::path& path, std::span<const uint32_t> pixels, uint32_t w, uint32_t h);

}  // namespace fl::gpu
