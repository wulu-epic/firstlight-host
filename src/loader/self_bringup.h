#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "elf/dynlib_import.h"
#include "elf/elf_image.h"
#include "elf/self_image.h"
#include "mem/address_space.h"
#include "nids/import_registry.h"
#include "nids/worklist.h"

namespace fl::loader {

struct SelfBringUpResult {
    bool ok = false;
    std::string error;
    uint64_t entry = 0;
    std::vector<fl::nids::ImportKey> unresolved;
    std::vector<std::pair<uint64_t, uint64_t>> holes;  // guest ranges left unmapped
};

// Maps a real Orbis SELF (FSELF) into the address space and resolves its
// SCE imports (docs/formats.md):
//   - LOAD segments come from the SELF segment table (entry id == PHDR
//     index; PHDR p_offsets are the logical layout) at EXACT guest vaddrs
//     (the guest is non-PIE). Unmappable low addresses (< the platform
//     minimum) become recorded holes, never silent relocations.
//   - Imports come from the SCE_DYNLIBDATA relocation tables; each import
//     slot at (moduleBase + rel_offset) is patched with the resolved stub.
// Strict (ADR-006): unresolved imports land in the worklist and keep ok
// false. Callers may re-run after registering more stubs.
//
// loadBias: the image maps at (loadBias + vaddr). The guest is PIE-less
// but its pointers are relocatable (97810 R_X86_64_RELATIVE entries,
// VERIFIED): a bias >= 0x10000 makes the first 64KB mappable on Windows
// (it carries real code — the CRT init walker lives at vaddr 0x20) and
// the SCE relocations rebias every stored pointer. Entry = bias + entry.
bool BringUpSelf(std::span<const uint8_t> selfBytes, fl::mem::AddressSpace& as,
                 const fl::nids::Registry& reg, fl::nids::Worklist& wl,
                 SelfBringUpResult* out, uint64_t loadBias = 0);

// Returns the SELF chain piece carrying this PHDR's data (verified:
// shared chain ids resolve by exact fileSize match, else the largest
// fitting piece). nullptr when no piece fits.
const fl::elf::SelfSegment* FindSegmentFor(const fl::elf::SelfImage& self,
                                           const fl::elf::Phdr& phdr);

// Patches import slots from decoded SCE import records (unit-testable
// without a SELF). `blob` is the SCE_DYNLIBDATA segment bytes; slot
// vaddrs are moduleBase + rel_offset. Returns false only on write
// failures; unresolved keys are collected, not errors here.
bool PatchSceImports(const fl::elf::DynamicInfo& info, std::span<const uint8_t> blob,
                     uint64_t moduleBase, fl::mem::AddressSpace& as,
                     const fl::nids::Registry& reg, fl::nids::Worklist& wl,
                     std::vector<fl::nids::ImportKey>* unresolved, std::string* err);

}  // namespace fl::loader
