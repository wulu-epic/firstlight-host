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

uint32_t ExpandFloat16(uint32_t bits);
uint16_t RoundFloat16(uint32_t bits);

struct ImageTexelCoord {
    uint32_t x;
    uint32_t y;
    uint32_t layer;
    uint32_t lod;
};

struct ImageSampleCoord {
    float u;
    float v;
    float layer;
    float lod;
};

class ComputeMemory {
public:
    virtual ~ComputeMemory() = default;
    virtual bool Read(uint64_t address, std::span<uint32_t> words) = 0;
    virtual bool Commit(std::span<const ComputeWrite> writes) = 0;
    virtual bool ReadImageTexel(std::span<const uint32_t, 8>, ImageTexelCoord,
                                std::span<uint32_t, 4>) { return false; }
    virtual bool WriteImageTexel(std::span<const uint32_t, 8>, uint32_t, uint32_t,
                                 uint32_t, std::span<const uint32_t, 4>) { return false; }
    virtual bool SampleImageTexel(std::span<const uint32_t, 8>, std::span<const uint32_t, 4>,
                                  ImageSampleCoord, std::span<uint32_t, 4>) { return false; }
};

struct ComputeResult {
    const char* failure = nullptr;
    uint32_t dword = 0;
    GcnInst instruction{};
    size_t writes = 0;
};

struct VertexExports {
    std::array<uint32_t, 4> position{};
    std::array<std::array<uint32_t, 4>, 9> parameters{};
    uint16_t written = 0;
};

// Executes wave64 lanes in workgroup order and commits only a completed dispatch.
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
