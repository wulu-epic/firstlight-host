#pragma once

#include "gpu/draw_executor.h"
#include "gpu/ui_compute_guest.h"

namespace fl::gpu {

inline std::vector<uint32_t> ReadTitleIndices(const DrawPlan& plan, GuestComputeMemory& memory) {
    if (plan.vertexCount % 2 != 0) return {};
    std::vector<uint32_t> packed(plan.vertexCount / 2);
    if (!memory.Read(plan.indexAddress, packed)) return {};
    std::vector<uint32_t> indices(plan.vertexCount);
    for (size_t i = 0; i < indices.size(); ++i)
        indices[i] = (packed[i / 2] >> ((i % 2) * 16)) & 0xffffu;
    return indices;
}

}  // namespace fl::gpu
