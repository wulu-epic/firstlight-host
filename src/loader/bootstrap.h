#pragma once
#include <cstdint>
#include <span>
#include <string>

#include "base/sysv.h"
#include "mem/address_space.h"

namespace fl::loader {

// Kernel-style entry parameter block. Layout mirrors shadPS4 GPL
// src/core/linker.h `EntryParams` (the contract validated against real
// games). At process entry the kernel pushes the block's first two qwords
// onto the stack and jumps to the entry point with rdi = &EntryParams and
// rsi = the exit function.
struct EntryParams {
    int32_t argc;
    uint32_t padding;
    const char* argv[33];
    uint64_t entryAddr;
};
static_assert(sizeof(EntryParams) == 280);
static_assert(offsetof(EntryParams, entryAddr) == 272);

// Guest thread control block (FreeBSD-derived). Layout mirrors shadPS4
// GPL src/core/tls.h `Tcb`: self-pointer at offset 0 — guest code reads
// fs:[0x0] for it (verified on the target eboot, docs/formats.md).
struct Tcb {
    Tcb* self;
    void* dtv;
    void* thread;
    void* spare0;
    void* spare1;
    uint64_t canary;
    void* fiber;
};
static_assert(sizeof(Tcb) == 0x38);

struct TlsBlock {
    uint64_t tpVaddr = 0;  // guest vaddr of the Tcb = thread pointer
    Tcb* tcbHost = nullptr;
};

// Builds a Variant II TLS block in [blockVaddr, blockVaddr+blockSize):
//   [template filesz][zero-fill to memSize][pad to align][Tcb]
// TLS data sits at tp - roundUp(memSize, align) + offset; the Tcb is
// 16-byte aligned with self pointing at its own HOST address. Documented
// in docs/formats.md (layout EXPECTED — real-eboot smoke verifies).
// False + *err on size/alignment/overflow/hostile inputs.
bool BuildTlsBlock(mem::AddressSpace& as, uint64_t blockVaddr, uint64_t blockSize,
                   std::span<const uint8_t> templateBytes, uint64_t memSize, uint64_t align,
                   TlsBlock* out, std::string* err);

// True when this host/toolchain can perform the kernel-style transfer
// (inline x86-64 asm — clang-cl/gcc; ADR-003: MSVC builds are bring-up
// only and cannot invoke guest code).
bool SupportsEntryInvocation();

// Transfers control to guest code per the kernel-style contract
// (shadPS4 GPL `RunMainEntry` trampoline): rsp % 16 == 8 at entry,
// [rsp] = params' first qword (argc/pad), [rsp+8] = params' second qword
// (argv[0]), rdi = params, rsi = exitFn. The entry is JMPped to (kernel
// behavior); the fixture returns via `add rsp, 16; ret`, real CRTs exit
// through exitFn and never return. True when the entry returned.
// Requires clang-cl/gcc (SysV + inline asm; ADR-003).
bool InvokeEntry(uint64_t entryHost, EntryParams* params, void (FL_SYSV_ABI* exitFn)());

}  // namespace fl::loader
