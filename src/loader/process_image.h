#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "mem/address_space.h"
#include "nids/import_registry.h"
#include "nids/worklist.h"

namespace fl::loader {

// Bring-up: parse the ELF, map its segments into the address space, resolve
// its import records against the registry, patch stub addresses into the GOT
// slots, and report the entry point. After a successful BringUp the caller
// runs the entry via as.Translate(entry) — game code executes natively.
//
// Unresolved imports are never silently stubbed (ADR-006): they land in the
// worklist and BringUp fails loudly with the list.

struct BringUpResult {
    bool ok = false;
    std::string error;
    uint64_t entry = 0;
    std::vector<fl::nids::ImportKey> unresolved;
};

// Fixture contract (docs/formats.md): imports live in section ".flimports"
// (records of {u64 nid; char module[16]; char library[16]}), GOT slots in
// ".flgot" (8 bytes each, same order). The real Orbis import mechanism is
// plugged in here when the first real eboot.bin is inspected (Phase 2).
BringUpResult BringUp(std::span<const uint8_t> elfBytes, fl::mem::AddressSpace& as,
                      const fl::nids::Registry& reg, fl::nids::Worklist& wl);

}  // namespace fl::loader
