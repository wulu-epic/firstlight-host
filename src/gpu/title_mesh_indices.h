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

inline void RemapTitleActorExports(std::span<shaders::VertexExports> vertices,
                                  std::span<const uint32_t, 8> sources) {
    for (auto& vertex : vertices) {
        const auto parameters = vertex.parameters;
        const uint16_t original = vertex.written;
        vertex.written &= 1;
        for (size_t attr = 0; attr < sources.size(); ++attr) {
            const auto source = sources[attr];
            vertex.parameters[attr] = parameters[source];
            if (original & (1u << (source + 1))) vertex.written |= 1u << (attr + 1);
        }
    }
}

}  // namespace fl::gpu
