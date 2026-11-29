#include "elf/dynlib_import.h"

namespace fl::elf {
namespace {

constexpr uint64_t kDtNull = 0;
constexpr uint64_t kDtSceModuleInfo = 0x6100000d;
constexpr uint64_t kDtSceNeededModule = 0x6100000f;
constexpr uint64_t kDtSceImportLib = 0x61000015;
constexpr uint64_t kDtSceImportLibAttr = 0x61000019;
constexpr uint64_t kDtSceRela = 0x6100002f;
constexpr uint64_t kDtSceRelasz = 0x61000031;
constexpr uint64_t kDtSceRelaent = 0x61000033;
constexpr uint64_t kDtSceStrtab = 0x61000035;
constexpr uint64_t kDtSceStrsz = 0x61000037;
constexpr uint64_t kDtSceSymtab = 0x61000039;
constexpr uint64_t kDtSceSyment = 0x6100003b;
constexpr uint64_t kDtSceSymtabsz = 0x6100003f;
constexpr uint64_t kDtSceJmprel = 0x61000029;
constexpr uint64_t kDtScePltrelsz = 0x6100002d;
constexpr uint64_t kDtScePltrel = 0x6100002b;

constexpr size_t kMaxTags = 512;
constexpr uint64_t kRel64 = 1, kRelGlobDat = 6, kRelJumpSlot = 7;
constexpr uint8_t kBindGlobal = 1, kBindWeak = 2;

uint64_t Rd64(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 7; i >= 0; --i) v = (v << 8) | p[i];
    return v;
}
uint32_t Rd32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

}  // namespace

bool ParseDynamic(std::span<const uint8_t> dynBytes, DynamicInfo* out, std::string* err) {
    if (dynBytes.size() % 16 != 0) {
        *err = "DYNAMIC segment misaligned";
        return false;
    }
    const size_t n = dynBytes.size() / 16;
    bool terminated = false;
    for (size_t i = 0; i < n && i < kMaxTags; ++i) {
        const uint64_t tag = Rd64(dynBytes.data() + i * 16);
        const uint64_t val = Rd64(dynBytes.data() + i * 16 + 8);
        if (tag == kDtNull) {
            terminated = true;
            break;
        }
        switch (tag) {
            case kDtSceStrtab: out->strtab = val; break;
            case kDtSceStrsz: out->strsz = val; break;
            case kDtSceSymtab: out->symtab = val; break;
            case kDtSceSyment: out->syment = val; break;
            case kDtSceSymtabsz: out->symtabsz = val; break;
            case kDtSceRela: out->rela = val; break;
            case kDtSceRelasz: out->relasz = val; break;
            case kDtSceRelaent: out->relaent = val; break;
            case kDtSceJmprel: out->jmprel = val; break;
            case kDtScePltrelsz: out->pltrelsz = val; break;
            case kDtScePltrel: out->pltrel = val; break;
            case kDtSceModuleInfo: out->moduleInfo = val; break;
            case kDtSceNeededModule:
                out->neededModules.push_back(
                    {static_cast<uint8_t>((val >> 48) & 0xFF), val & 0xFFFFFFFFu});
                break;
            case kDtSceImportLib:
                out->importLibs.push_back(
                    {static_cast<uint8_t>((val >> 48) & 0xFF), val & 0xFFFFFFFFu});
                break;
            case kDtSceImportLibAttr: out->importLibAttrs.push_back(val); break;
            default: break;
        }
        ++out->tagCount;
    }
    if (!terminated) {
        *err = "DYNAMIC segment has no DT_NULL terminator";
        return false;
    }
    return true;
}

bool CollectImports(const DynamicInfo& info, std::span<const uint8_t> dynlibData,
                    std::vector<ImportRecord>* out, std::string* err) {
    out->clear();
    if (info.syment < 24 || info.relaent < 24) {
        *err = "invalid symbol/relocation entry size";
        return false;
    }
    const uint64_t symCount = info.symtabsz / info.syment;
    const auto readName = [&](uint64_t nameOff, std::string* name) -> bool {
        if (info.strtab > dynlibData.size() || info.strsz > dynlibData.size() - info.strtab) {
            *err = "string table out of dynlibdata";
            return false;
        }
        if (nameOff >= info.strsz) {
            *err = "symbol name offset out of string table";
            return false;
        }
        const uint8_t* base = dynlibData.data() + info.strtab + nameOff;
        const size_t avail = static_cast<size_t>(info.strsz - nameOff);
        size_t len = 0;
        while (len < avail && base[len] != 0) ++len;
        if (len == avail) {
            *err = "unterminated symbol name";
            return false;
        }
        name->assign(reinterpret_cast<const char*>(base), len);
        return true;
    };
    const auto collectTable = [&](uint64_t off, uint64_t bytes, const char* what) -> bool {
        if (off > dynlibData.size() || bytes > dynlibData.size() - off) {
            *err = std::string(what) + " table out of dynlibdata";
            return false;
        }
        const size_t n = static_cast<size_t>(bytes / info.relaent);
        for (size_t i = 0; i < n; ++i) {
            const uint8_t* r = dynlibData.data() + off + i * info.relaent;
            const uint64_t relOffset = Rd64(r);
            const uint64_t relInfo = Rd64(r + 8);
            const uint32_t symIdx = static_cast<uint32_t>(relInfo >> 32);
            const uint32_t type = static_cast<uint32_t>(relInfo & 0xFFFFFFFFu);
            if (type != kRel64 && type != kRelGlobDat && type != kRelJumpSlot) continue;
            if (symIdx >= symCount) {
                *err = "relocation symbol index out of symbol table";
                return false;
            }
            const uint8_t* s = dynlibData.data() + info.symtab + symIdx * info.syment;
            if (info.symtab + (symIdx + 1) * info.syment > dynlibData.size()) {
                *err = "symbol table out of dynlibdata";
                return false;
            }
            const uint8_t stInfo = s[4];
            const uint8_t bind = static_cast<uint8_t>(stInfo >> 4);
            const uint8_t symType = static_cast<uint8_t>(stInfo & 0xF);
            if (bind != kBindGlobal && bind != kBindWeak) continue;  // LOCAL = internal
            ImportRecord rec;
            rec.relOffset = relOffset;
            rec.relocType = type;
            rec.bind = bind;
            rec.symType = symType;
            if (!readName(Rd32(s), &rec.name)) return false;
            out->push_back(std::move(rec));
        }
        return true;
    };
    if (!collectTable(info.jmprel, info.pltrelsz, "PLT reloc")) return false;
    if (!collectTable(info.rela, info.relasz, "RELA")) return false;
    return true;
}

const ImportRecord* FindImportBySlot(const std::vector<ImportRecord>& recs,
                                     uint64_t relOffset) {
    for (const auto& r : recs) {
        if (r.relOffset == relOffset) return &r;
    }
    return nullptr;
}

}  // namespace fl::elf
