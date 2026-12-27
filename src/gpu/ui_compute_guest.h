#pragma once

#include "shaders/gcn_compute.h"

namespace fl::gpu {

class GuestComputeMemory final : public shaders::ComputeMemory {
public:
    bool Read(uint64_t address, std::span<uint32_t> words) override;
    bool Commit(std::span<const shaders::ComputeWrite> writes) override;
    uint64_t rejectedAddress = 0;
};

std::span<const uint32_t> GuestShader(uint64_t address);
std::vector<uint32_t> InlineUiVertexFetch(std::span<const uint32_t> program,
                                          uint64_t fetchAddress, GuestComputeMemory& memory,
                                          bool extendedFetch = false);

}  // namespace fl::gpu
