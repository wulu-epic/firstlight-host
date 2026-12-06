#pragma once
// G1 (Phase 3 goal ladder): the PM4 command-stream seam. One decoded PM4
// packet, family-classified, delivered to a sink. The instant-GPU's
// counter executor and the future Vulkan executor both consume this
// stream - the recorder backend is the test-visible one.
#include <cstdint>

namespace fl::gpu {

struct Pm4Packet {
    uint32_t header;         // the raw type-3 (or type-0) header dword
    uint32_t opcode;         // type-3: (header >> 8) & 0xFF; type-0: 0
    uint32_t type;           // 0 = type-0 reg write, 3 = type-3
    const uint32_t* dwords;  // payload dwords (NOT incl. the header)
    uint32_t count;          // payload dword count
};

class ICommandSink {
  public:
    virtual ~ICommandSink() = default;
    // One decoded packet. dwords points into the caller's command
    // buffer - the sink must copy if it outlives the call.
    virtual void Packet(const Pm4Packet& packet) = 0;
};

}  // namespace fl::gpu
