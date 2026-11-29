#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace fl::elf {

// Orbis dynamic-linking tables (docs/formats.md, VERIFIED on the CUSA00575
// v1.04 eboot; structures per shadPS4 GPL src/core/loader/elf.h):
//
// - The DYNAMIC segment is {i64 tag, u64 val} pairs ending in DT_NULL.
// - DT_SCE_* table values are offsets RELATIVE TO THE START of the
//   PT_SCE_DYNLIBDATA segment blob: dynstr, dynsym (24-byte elf_symbol),
//   PLT relocations (JMPREL), regular relocations (RELA), hash.
// - An import is a relocation (type 6 GLOB_DAT / 7 JUMP_SLOT / 1) whose
//   symbol binds GLOBAL/WEAK; sym.st_name indexes the string table, whose
//   string is the symbol's NID name ("<nid>#<libChar>#<modChar>").
// - DT_SCE_IMPORT_LIB / DT_SCE_NEEDED_MODULE values pack
//   (id << 48) | (attr << 32) | dynstr_name_offset: `id` is the library
//   index (0-based) resp. module index (1-based) referenced by the
//   entry-name characters.

struct DynamicInfo {
    // Table offsets relative to the SCE_DYNLIBDATA blob start.
    uint64_t strtab = 0, strsz = 0;
    uint64_t symtab = 0, symtabsz = 0, syment = 24;
    uint64_t rela = 0, relasz = 0, relaent = 24;
    uint64_t jmprel = 0, pltrelsz = 0, pltrel = 0;
    uint64_t moduleInfo = 0;      // DT_SCE_MODULE_INFO (packed val)

    struct NamedEntry {
        uint8_t id = 0;        // library id (0-based) / module id (1-based)
        uint64_t nameOff = 0;  // dynstr-relative name offset
    };
    std::vector<NamedEntry> neededModules;  // DT_SCE_NEEDED_MODULE
    std::vector<NamedEntry> importLibs;     // DT_SCE_IMPORT_LIB
    std::vector<uint64_t> importLibAttrs;   // DT_SCE_IMPORT_LIB_ATTR vals
    size_t tagCount = 0;
};

struct ImportRecord {
    uint64_t relOffset = 0;  // relocation target (GOT slot, module-relative)
    uint32_t relocType = 0;  // 1 = R_X86_64_64, 6 = GLOB_DAT, 7 = JUMP_SLOT
    std::string name;        // as stored in dynstr (NID string + suffix)
    uint8_t bind = 0;        // 1 = GLOBAL, 2 = WEAK
    uint8_t symType = 0;     // 1 = OBJECT, 2 = FUN
};

// Walks a DYNAMIC segment to DT_NULL. Unknown tags are ignored; false +
// *err on truncation or absurd tag counts.
bool ParseDynamic(std::span<const uint8_t> dynBytes, DynamicInfo* out, std::string* err);

// Collects imports from the JMPREL + RELA tables of the dynlibdata blob
// (GLOBAL/WEAK symbols via 64/GLOB_DAT/JUMP_SLOT relocations). Symbol and
// string indices are bounds-checked; false + *err on corruption.
bool CollectImports(const DynamicInfo& info, std::span<const uint8_t> dynlibData,
                    std::vector<ImportRecord>* out, std::string* err);

// First import whose relocation target (GOT slot, module-relative) equals
// relOffset, or nullptr. The lookup behind `flinspect --slot` (call-site
// evidence: thunk -> slot -> NID).
const ImportRecord* FindImportBySlot(const std::vector<ImportRecord>& recs,
                                     uint64_t relOffset);

}  // namespace fl::elf
