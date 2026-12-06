#pragma once
// P2.5 direct-memory surface (7 worklist imports): allocation over the
// direct-memory pool, mapping into the guest address space, protection
// queries. Typed registrations only (ADR-006).
#include "mem/address_space.h"
#include "mem/direct_memory.h"
#include "nids/import_registry.h"

namespace fl::hle {

// L140: the port's direct-memory window. Maps land at kDirectMapBase +
// pool offset; the span = the DMS budget (mem::DirectMemory::kPoolBytes).
// The base sits BELOW 4 GiB because the engine stores buffer addresses
// in 32-bit fields (the movie AU descriptor, g183), which is only valid
// where direct-mapped buffers live below 4 GiB as they do on PS4. It
// sits at 2 GiB because Windows reserves the low-4GB KUSER_SHARED_DATA
// zone ending at 0x80000000 (a 1.125 GiB CRT mspace at 0x40000000
// crosses 0x7ffe0000, winerr=487, g184). Live-run heuristics that
// recognize engine op/block objects must key on this window, not on the
// historical 4 GiB floor.
inline constexpr uint64_t kDirectMapBase = 0x80000000ull;
inline constexpr uint64_t kDirectMapEnd =
    kDirectMapBase + fl::mem::DirectMemory::kPoolBytes;

// The process-wide guest address space shared with the loader (one space
// per process: code segments and direct-memory mappings coexist).
mem::AddressSpace& HleAddressSpace();

void InstallLibkernelMemory(fl::nids::Registry* reg);

}  // namespace fl::hle
