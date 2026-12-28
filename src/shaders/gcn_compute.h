#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "gpu/compute_dispatch.h"
#include "shaders/gcn_inst.h"

namespace fl::shaders {

struct ComputeWrite {
    uint64_t address;
    uint32_t value;
};

class ComputeMemory {
public:
    virtual ~ComputeMemory() = default;
    virtual bool Read(uint64_t address, std::span<uint32_t> words) = 0;
    virtual bool Commit(std::span<const ComputeWrite> writes) = 0;
};

struct ComputeResult {
    const char* failure = nullptr;
    uint32_t dword = 0;
    GcnInst instruction{};
    size_t writes = 0;
};

struct VertexExports {
    std::array<uint32_t, 4> position{};
    std::array<std::array<uint32_t, 4>, 8> parameters{};
    uint16_t written = 0;
};

// Executes one wave64 workgroup at a time and commits only a completed dispatch.
ComputeResult ExecuteGcnCompute(std::span<const uint32_t> code,
                                const gpu::ComputeDispatchPlan& plan, ComputeMemory& memory,
                                std::span<std::optional<uint32_t>> gds = {});
ComputeResult ExecuteGcnVertex(std::span<const uint32_t> code,
                               std::span<const uint32_t, 16> userData,
                               uint32_t firstVertex, std::span<VertexExports> vertices,
                               ComputeMemory& memory);
using VertexTexel = std::array<uint32_t, 4>;
std::vector<VertexTexel> ExpandQuadExports(std::span<const VertexExports> vertices);
std::vector<VertexTexel> PackIndexedExports(std::span<const VertexExports> vertices,
                                          std::span<const uint32_t> indices, uint16_t requiredOutputs,
                                          unsigned parameterCount = 5);

}  // namespace fl::shaders
