#pragma once
// G1: the PM4 stream decoder - turns a command buffer's dwords into
// typed Pm4Packet deliveries on an ICommandSink. Alignment law measured
// live (E67/L133/L138, validated packet set): a type-3 packet's PAYLOAD
// is count+1 dwords (the header's count field = payload-1); a type-0
// packet's payload is count+1 dwords (the count field = payload-1).
// Unaligned/trailing noise (0xffffffff dwords between packets) is
// skipped as NOP-class filler, never decoded as a packet (ADR-006:
// unknown families are recorded, not silenced).
#include <cstddef>
#include <cstdint>

#include "gpu/command_sink.h"

namespace fl::gpu {

// Decode one command buffer. Returns the number of packets delivered.
int Pm4DecodeBuffer(const uint32_t* words, size_t nWords, ICommandSink& sink);

// The census-backed opcode name ("unknown-0xNN" beyond the table).
const char* Pm4OpcodeName(uint32_t opcode);

}  // namespace fl::gpu
