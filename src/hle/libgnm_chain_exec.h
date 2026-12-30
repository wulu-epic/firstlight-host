// The title-chain execution half (investigation 11): the bounded
// title-pass probe (testing.md's G7 probe surface) and the composite
// chain executor that renders the engine's own pass sequence
// offscreen and copies the last display pass into the flip buffer.
#pragma once

#include <vector>

#include "gpu/vulkan_draw.h"

namespace fl::hle {

void ProbeTitlePasses(fl::gpu::VulkanDrawRenderer& renderer,
                      const fl::gpu::FrameExecutor& exec);
void ExecuteChainPasses(fl::gpu::VulkanDrawRenderer& renderer,
                        const std::vector<fl::gpu::DrawPlan>& plans,
                        std::span<const fl::gpu::OrderedLightingDispatch> lightingDispatches,
                        void* flipBuf);

}  // namespace fl::hle
