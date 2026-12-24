#pragma once

#include <array>
#include <optional>

#include "gpu/vulkan_loader.h"

namespace fl::gpu {

inline std::optional<VkPipelineColorBlendAttachmentState> DecodeGnmUiBlend(uint32_t control) {
  VkPipelineColorBlendAttachmentState state{};
  state.colorWriteMask = 0xf;
  if ((control & (1u << 30)) == 0) return state;
  constexpr std::array factors{VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE,
      VK_BLEND_FACTOR_SRC_COLOR, VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR,
      VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
      VK_BLEND_FACTOR_DST_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA,
      VK_BLEND_FACTOR_DST_COLOR, VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR,
      VK_BLEND_FACTOR_SRC_ALPHA_SATURATE};
  constexpr std::array operations{VK_BLEND_OP_ADD, VK_BLEND_OP_SUBTRACT,
      VK_BLEND_OP_MIN, VK_BLEND_OP_MAX, VK_BLEND_OP_REVERSE_SUBTRACT};
  const uint32_t alpha = control & (1u << 29) ? control >> 16 : control;
  const auto decode = [&](uint32_t bits, VkBlendFactor& source,
                          VkBlendFactor& dest, VkBlendOp& operation) {
    const uint32_t srcIndex = bits & 31u;
    const uint32_t destIndex = (bits >> 8) & 31u;
    const uint32_t opIndex = (bits >> 5) & 7u;
    if (srcIndex >= factors.size() || destIndex >= factors.size() || opIndex >= operations.size())
      return false;
    source = factors[srcIndex];
    dest = factors[destIndex];
    operation = operations[opIndex];
    return true;
  };
  if (!decode(control, state.srcColorBlendFactor, state.dstColorBlendFactor, state.colorBlendOp) ||
      !decode(alpha, state.srcAlphaBlendFactor, state.dstAlphaBlendFactor, state.alphaBlendOp))
    return std::nullopt;
  state.blendEnable = VK_TRUE;
  return state;
}

}  // namespace fl::gpu
