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

// The GPU completion-counter TABLE POINTER cell at guest VA 0xF2E0B0
// (L133: the fence-wait fn FUN_002388c0 spins while
// `*(long*)(table + slot*8) < *(long*)(obj+0x130)` with
// table = *(void**)0xF2E0B0, slot = *(int*)(obj+0x124)).
constexpr uint64_t kGnmFenceTableCellGuestVa = 0xF2E0B0;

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

// Points the completion-counter guarantee at the engine's table-pointer
// cell (runtime address = kLoadBias + kGnmFenceTableCellGuestVa; flboot
// wires this after bring-up, L133).
void SetGnmFenceTableCellRuntime(uint64_t tableCellRuntimeAddr);

// int fn(int queueId, int ringUsedDwords, int mainUsedDwords, ...):
// contract pinned from the commit fn's call site (guest 0x18dd0e via
// the tail-jump trampoline at 0x71d670).  The return is not consumed
// at the call site; 0 (kicked) is the honest answer.
uint64_t FL_SYSV_ABI GnmDingDong(int64_t queueId, int64_t ringUsedDwords,
                                 int64_t mainUsedDwords, int64_t unused1,
                                 int64_t unused2, int64_t unused3);

void InstallLibgnmQueue(nids::Registry* reg);

// Process pending fence packets in the queue ring now (idempotent;
// safe to call from any context that owns the guest-thread contract).
void GnmQueueProcessPending();

// Guard used by the command-buffer scan: true when [addr, addr+bytes)
// is committed, readable host memory.
bool ReadableRange(uint64_t addr, uint64_t bytes);

// Execute the counter-writing PM4 packet families in [begin, end):
//   0xC0054902 fence      (7d): addr=d3:d4, value=d5:d6 (E67 byte-pinned)
//   0xC0044700 event-write (6d): addr=d2|(d3&0xffff)<<32, value=d4:d5
//   0xC0055000 EOP-write   (7d): addr=d2:d3, value=d4:d5 (5000-emitter
//     stores decoded at guest 0x7053a5: d2=r8lo d3=r8hi d4=vlo d5=vhi)
// Every executed packet is NOP-stamped (idempotent rescans).  0xc0055800
// packets are NOT executed (field layout unverified; observed instances
// carry sentinel addresses and would write nothing).
int ExecuteCounterPackets(uint32_t* begin, uint32_t* end);

// Execute the counter packets of `count` submitted command buffers
// (the sceGnmSubmitAndFlipCommandBuffers cbPtrs/cbSizes arrays).  Sizes
// are in BYTES (verified against the live frame buffer: the writer
// cursor span was 2104 bytes for the same cbSizes value).  Returns the
// number of counters executed.
int GnmExecuteCommandBuffers(const uint64_t* cbPtrs, const uint32_t* cbSizes,
                             int count);

// Install the trap-dispatch hook: every libSceGnmDriver trap processes
// the ring's pending fence packets first (ADR-019).  The engine emits
// fences between kicks and waits on them before the next kick, so
// kick-time-only execution deadlocks the frame loop (observed: frame #2
// stalled at the fence wait after its mid-build kick).  The executor is
// idempotent (NOP-stamped packets), so continuous rescans are safe.
void GnmQueueInstallTrapHook();

}  // namespace fl::hle

#endif  // FL_HLE_LIBGNM_QUEUE_H_
