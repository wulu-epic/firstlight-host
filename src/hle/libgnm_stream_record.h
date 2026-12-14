#pragma once
// G1: the live PM4 stream recorder entry (see libgnm_stream_record.cpp).
#include <cstdint>
#include <vector>

namespace fl::hle {

struct GnmIndirectBufferSnapshot {
    uint64_t address = 0;
    uint32_t dwords = 0;
    std::vector<uint32_t> words;
};

// Decode [begin, end) into the process-global recorder; novelty-triggered
// packet logging with the bounded IB follow. Optional snapshots copy each
// 68-dword IB target before the counter executor consumes the parent stream.
void RecordGnmStream(
    const uint32_t* begin, const uint32_t* end,
    std::vector<GnmIndirectBufferSnapshot>* indirectSnapshots = nullptr);

}  // namespace fl::hle
