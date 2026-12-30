#pragma once

#include "shaders/gcn_compute.h"

#include <cstdint>
#include <vector>

namespace fl::gpu {

struct GuestReadRecord;

class GuestComputeMemory final : public shaders::ComputeMemory {
public:
    bool Read(uint64_t address, std::span<uint32_t> words) override;
    bool Commit(std::span<const shaders::ComputeWrite> writes) override;
    uint64_t rejectedAddress = 0;
    // Vertex-memo instrumentation (vertex_memo.h): when non-null, every
    // successful Read appends (or extends, when contiguous) a record of
    // the address and the bytes exactly as read. Owned by the replay
    // call site during a memo-miss run only.
    std::vector<GuestReadRecord>* readRecord = nullptr;
};

std::span<const uint32_t> GuestShader(uint64_t address);
std::vector<uint32_t> InlineUiVertexFetch(std::span<const uint32_t> program,
                                          uint64_t fetchAddress, GuestComputeMemory& memory,
                                          bool extendedFetch = false);

}  // namespace fl::gpu
