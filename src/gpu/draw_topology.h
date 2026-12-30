// G7 topology selection shared with its synthetic contract tests.
#pragma once

#include <cstdint>
#include <optional>

#include "../base/log.h"
#include "gpu/vulkan_loader.h"

namespace fl::gpu {

enum class DrawTopologyPath { Movie, Title };

// The movie path historically renders the decoded fullscreen quad as a
// triangle strip. Title draws use the topology captured from GNM state.
inline std::optional<VkPrimitiveTopology> ResolveDrawTopology(
    uint32_t guestPrimitiveType, bool moviePath) noexcept {
  if (moviePath) {
    return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
  }
  switch (guestPrimitiveType) {
    case 4:
      return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    case 6:
      return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    default:
      FL_LOG("[g7-draw] unsupported title primitive type=%u",
             guestPrimitiveType);
      return std::nullopt;
  }
}

struct DrawPipelineIdentity {
  uint64_t vsAddr = 0;
  uint64_t psAddr = 0;
  uint64_t kind = 0;
  VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  uint32_t colorExportTarget = 0;
  uint32_t blendControl = 0;
  uint64_t shaderVariant = 0;
  uint32_t passFormat = 0;  // G12-451: VkFormat the pipeline was built for
  VkColorComponentFlags colorWriteMask = 0xf;
  uint32_t rasterFacing = 0;
  bool operator==(const DrawPipelineIdentity&) const = default;
};

inline DrawPipelineIdentity DrawPipelineKey(uint64_t vsAddr, uint64_t psAddr,
                                            uint64_t kind,
                                            VkPrimitiveTopology topology,
                                            uint32_t colorExportTarget = 0,
                                            uint32_t blendControl = 0,
                                            uint64_t shaderVariant = 0,
                                            uint32_t passFormat = 0,
                                            VkColorComponentFlags colorWriteMask = 0xf,
                                            uint32_t rasterFacing = 0) noexcept {
  return {vsAddr, psAddr, kind, topology, colorExportTarget, blendControl,
          shaderVariant, passFormat, colorWriteMask, rasterFacing};
}

}  // namespace fl::gpu
