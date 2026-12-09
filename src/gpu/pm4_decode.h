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

// The resync acceptance test: a type-3 header with a KNOWN opcode and a
// bounded count that fits |remain| payload dwords. Shared with the
// instant-GPU counter walker (libgnm_queue) so both walks advance by
// the packet's TRUE span and never desync into executing payload dwords
// as (addr,value) writes (G7-40).
bool Pm4PlausibleHeader(uint32_t header, size_t remain);

}  // namespace fl::gpu
