#pragma once
// SCE data-relocation application (docs/formats.md). The DT_SCE_RELA
// table carries the layout fixups for the RELRO/GOT and RW data: without
// them the game crashes on raw addends (VERIFIED: the first flboot smoke
// jumped to 0x20 through an unrelocated pointer).
//
// Split from self_bringup: one responsibility (relocation math), unit-
// testable without a SELF.
#include <cstdint>
#include <span>
#include <string>

#include "elf/dynlib_import.h"
#include "mem/address_space.h"

namespace fl::loader {

// Applies the DT_SCE_RELA entries to the mapped image:
//   R_X86_64_RELATIVE (8): *(bias + off) = bias + addend
//   R_X86_64_DTPMOD64 (16): *(bias + off) = 1 (single-module process)
// Symbol relocations (1/6/7) are skipped here: their targets are import
// slots, applied by PatchSceImports from the decoded import records.
// Unknown types fail honestly (the error carries the observed type).
// False + *err on corruption or out-of-range targets.
bool ApplySceRelocs(const fl::elf::DynamicInfo& info,
                    std::span<const uint8_t> dynlibData, fl::mem::AddressSpace& as,
                    uint64_t loadBias, std::string* err);

}  // namespace fl::loader
