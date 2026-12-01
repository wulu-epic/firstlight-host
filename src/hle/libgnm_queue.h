// libSceGnmDriver queue-kick stub - the "instant GPU" seam (INVESTIGATION
// 4, PROGRESS.md E66).  Anatomy (probe-verified, session 31): the engine
// commits work by emitting PM4 FENCE packets through its queue writer and
// then calling sceGnmDingDong as the doorbell.  On real hardware the GPU
// command processor executes the fence packet when it reaches it:
//
//   *(uint32_t*)(addr) = value        ("write this value when done")
//
// and the engine's frame loop polls those counters in a spin-wait
// (guest 0x18de50: `table[slot] >= target`, table pointer at guest
// 0xF2E0B0).  With no GPU, the counters never advanced and the loop
// spun forever.  This stub executes the recorded fence packets at the
// kick - the honest instant-completion model for a CPU-only Phase 2.
//
// Packet layout (decoded from the engine's own writer, guest 0x71f110,
// byte-verified against a live ring dump, E67):
//   d0 = 0xC0054902  header (type-3 PM4, EVENT_WRITE-style)
//   d1 = flags (0x500/0x600 selector | 6-bit type)   d2 = control
//   d3 = addr[31:0]  d4 = addr[63:32]
//   d5 = value[31:0] d6 = value[63:32]
// Seven dwords total.  The command processor writes the u32 value to
// the counter address when it reaches the packet.  After execution the
// header is stamped to the PM4 IT_NOP placeholder (0xC0001000) so
// rescans are idempotent - the stream keeps a valid 7-dword packet,
// only "consumed".  Sibling WAIT_REG_MEM packets (0xC0053C00, same
// counter) pass trivially once the writes run in stream order.
#ifndef FL_HLE_LIBGNM_QUEUE_H_
#define FL_HLE_LIBGNM_QUEUE_H_

#include <cstdint>

#include "nids/import_registry.h"

namespace fl::hle {

// The engine's queue writer lives inside its static queue object at
// guest VA 0x7F9A3A0 (probe-pinned, E66: the wait passes rdi=obj, and
// the caller's `lea rdi,[rip+disp]` resolves to this VA).  The writer
// is at obj+0x10 with {begin@+0, end@+8, cursor@+0x10}.
constexpr uint64_t kGnmQueueObjectGuestVa = 0x7F9A3A0;

// PM4 signatures.
constexpr uint32_t kPm4FenceHeader = 0xC0054902;
constexpr uint32_t kPm4NopHeader = 0xC0001000;

// Scans dwords [begin, end) for fence packets and executes each as
// `*addr = value`, stamping its header to kPm4NopHeader.  Packets whose
// address is not dword-aligned or not committed host memory are
// skipped (logged).  Returns the number of fences executed.
int ExecuteFencePackets(uint32_t* begin, uint32_t* end);

// Points the kick at the engine's queue writer (runtime address =
// guest VA + load bias; flboot wires this after bring-up).
void SetGnmQueueWriterRuntime(uint64_t writerRuntimeAddr);

// int fn(int queueId, int ringUsedDwords, int mainUsedDwords, ...):
// contract pinned from the commit fn's call site (guest 0x18dd0e via
// the tail-jump trampoline at 0x71d670).  The return is not consumed
// at the call site; 0 (kicked) is the honest answer.
uint64_t FL_SYSV_ABI GnmDingDong(int64_t queueId, int64_t ringUsedDwords,
                                 int64_t mainUsedDwords, int64_t unused1,
                                 int64_t unused2, int64_t unused3);

void InstallLibgnmQueue(nids::Registry* reg);

}  // namespace fl::hle

#endif  // FL_HLE_LIBGNM_QUEUE_H_
