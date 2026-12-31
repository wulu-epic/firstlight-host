#pragma once

#include <optional>

#include "gpu/draw_executor.h"

namespace fl::gpu {

inline constexpr uint32_t kTitleStencilPage = 0xebb000;

inline std::optional<uint8_t> TitleGBufferStencilReplacement(const DrawPlan& plan) {
    if (plan.stencilReadPage != kTitleStencilPage || plan.stencilWritePage != kTitleStencilPage ||
        plan.depthControl != 0x767 || plan.stencilControl != 0x40) return {};
    // The title's G-buffer starts from zero. Its depth-pass replacement can
    // set only these seven bits before lighting consumes the stencil image.
    constexpr uint32_t writeMask = 0xbf;
    if (((plan.stencilReferenceMask >> 16) & 0xffu) != writeMask) return {};
    const auto operationValue = plan.stencilReferenceMask >> 24;
    return static_cast<uint8_t>(operationValue & writeMask);
}

}  // namespace fl::gpu
