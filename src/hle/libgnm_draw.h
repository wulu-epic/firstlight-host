// libSceGnmDriver draw-init stubs - contracts pinned from the eboot's
// call sites (ADR-006).  The command-stream writer at guest 0x703e80
// calls the thunk at guest 0xa6a4a0 (slot 0xe97da8, nid yb2cRhagD1I)
// with (cursor, availableDwords) and consumes the return as a DWORD
// COUNT:
//
//   0x703ec4: call 0xa6a4a0     ; sceGnmDrawInitDefaultHardwareState350
//   0x703ec9: mov eax, eax      ; zero-extend the count
//   0x703ecb: shl rax, 2
//   0x703ecf: add [rbx + 0x10], rax   ; cursor += count * 4
//
// so the contract is: write the default-hardware-state PM4 packets at
// the cursor (bounded by the dword capacity) and return the number of
// dwords written.  The trap fallback returned garbage and the cursor
// jumped to 0x548E81FFC - the writer then faulted at guest 0x70425e
// (session 30).
//
// CONTENT NOTE (honest, ADR-006): the packet CONTENT written here is a
// minimal placeholder (PM4 IT_NOP padding) so the stream bookkeeping
// stays consistent.  The real "350" register-state blob lands with the
// GNM -> Vulkan phase (ADR-001: shadPS4-derived); until then the log
// marks every call.
#ifndef FL_HLE_LIBGNM_DRAW_H_
#define FL_HLE_LIBGNM_DRAW_H_

#include <cstdint>

#include "nids/import_registry.h"

namespace fl::hle {

// The placeholder emits this many PM4 IT_NOP dwords (one NOP packet
// header + payload pairs), capped by the caller's capacity.
constexpr uint32_t kGnmPlaceholderStateDwords = 8;

// uint32_t fn(uint32_t* cmdBuffer, uint32_t cmdSizeInDwords): writes
// the (placeholder) default state at cmdBuffer and returns the number
// of dwords written; 0 when the capacity is too small.
uint64_t FL_SYSV_ABI GnmDrawInitDefaultHardwareState350(int64_t cmdBuffer,
                                                        int64_t sizeInDwords);

void InstallLibgnmDraw(nids::Registry* reg);

}  // namespace fl::hle

#endif  // FL_HLE_LIBGNM_DRAW_H_
