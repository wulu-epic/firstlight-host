#pragma once
// G1: the live PM4 stream recorder entry (see libgnm_stream_record.cpp).
#include <cstdint>

namespace fl::hle {

// Decode [begin, end) into the process-global recorder; novelty-triggered
// packet logging with the bounded IB follow. Call BEFORE the counter
// executor consumes packets.
void RecordGnmStream(const uint32_t* begin, const uint32_t* end);

}  // namespace fl::hle
