#pragma once

#include "gpu/draw_executor.h"

namespace fl::gpu { class VulkanDrawRenderer; }

namespace fl::hle {
void TraceTitleHalfResImage(gpu::VulkanDrawRenderer& renderer, const char* stage,
                            uint64_t page, uint32_t width, uint32_t height,
                            unsigned channels, unsigned draw);
void TraceTitleScenePlans(const std::vector<gpu::DrawPlan>& plans);
}  // namespace fl::hle
