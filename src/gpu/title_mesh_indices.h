#pragma once

#include "gpu/draw_executor.h"
#include "gpu/ui_compute_guest.h"

namespace fl::gpu {

inline std::vector<uint32_t> ReadTitleIndices(const DrawPlan& plan, GuestComputeMemory& memory) {
    if (plan.vertexCount == 0 || (plan.indexAddress & 1u) != 0) return {};
    const auto firstHalf = (plan.indexAddress & 2u) / 2;
    std::vector<uint32_t> packed((size_t{plan.vertexCount} + firstHalf + 1) / 2);
    if (!memory.Read(plan.indexAddress & ~uint64_t{3}, packed)) return {};
    std::vector<uint32_t> indices(plan.vertexCount);
    for (size_t i = 0; i < indices.size(); ++i)
        indices[i] = (packed[(i + firstHalf) / 2] >> (((i + firstHalf) % 2) * 16)) & 0xffffu;
    return indices;
}

}  // namespace fl::gpu
