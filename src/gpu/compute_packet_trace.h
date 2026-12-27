#pragma once

#include <cstddef>

#include "gpu/compute_dispatch.h"

namespace fl::gpu {

// Diagnostic state for the dispatches that precede the UI producer.
struct ComputePacketTrace {
    void Packet(const Pm4Packet& packet, bool queueKick = false);

private:
    ComputeRegisterState state_;
};

struct ComputeQueueCursor {
    size_t Update(const uint32_t* words, size_t count);

private:
    const uint32_t* base_ = nullptr;
    size_t previousCount_ = 0;
};

void TraceUiComputeQueue(const uint32_t* words, size_t count, bool management = false);
void TraceMenuEntryPackets(const uint32_t* words, size_t count);

}  // namespace fl::gpu
