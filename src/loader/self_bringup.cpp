#include "loader/self_bringup.h"

#include "elf/dynlib_import.h"
#include "elf/elf_image.h"
#include "elf/self_image.h"
#include "nids/nid_derive.h"

namespace fl::loader {
namespace {

constexpr uint64_t kMinMappable = 0x10000;  // platform minimum user address
constexpr uint32_t kPtLoad = 1;
constexpr uint32_t kPtDynamic = 2;
constexpr uint32_t kPtSceDynlibdata = 0x61000000;

std::string NameAt(std::span<const uint8_t> blob, const fl::elf::DynamicInfo& info,
                   uint64_t strOff) {
    if (info.strtab + strOff >= blob.size()) return "?";
    const uint8_t* p = blob.data() + info.strtab + strOff;
    size_t len = 0;
    while (info.strtab + strOff + len < blob.size() && p[len]) ++len;
    return std::string(reinterpret_cast<const char*>(p), len);
}

std::string NameById(std::span<const uint8_t> blob, const fl::elf::DynamicInfo& info,
                     const std::vector<fl::elf::DynamicInfo::NamedEntry>& vec, int id) {
    for (const auto& e : vec) {
        if (e.id == id) return NameAt(blob, info, e.nameOff);
    }
    return "?";
}

const fl::elf::SelfSegment* FindSegment(const fl::elf::SelfImage& self, uint32_t phdrIndex) {
    for (const auto& s : self.segments) {
        if (s.id() == phdrIndex) return &s;
    }
    return nullptr;
}

}  // namespace

bool PatchSceImports(const fl::elf::DynamicInfo& info, std::span<const uint8_t> blob,
                     uint64_t moduleBase, fl::mem::AddressSpace& as,
                     const fl::nids::Registry& reg, fl::nids::Worklist& wl,
                     std::vector<fl::nids::ImportKey>* unresolved, std::string* err) {
    std::vector<fl::elf::ImportRecord> recs;
    if (!fl::elf::CollectImports(info, blob, &recs, err)) return false;
    for (const auto& rec : recs) {
        fl::nids::NidEntryName e;
        if (!fl::nids::ParseNidEntryName(rec.name, &e)) {
            *err = "SCE import name malformed: " + rec.name;
            return false;
        }
        uint64_t nid = 0;
        if (!fl::nids::NidValueFrom11(e.nid, &nid)) {
            *err = "SCE import NID malformed: " + e.nid;
            return false;
        }
        // ID packing (docs/formats.md): library id == entry lib char index;
        // module id == entry module char index + 1 (module ids are 1-based).
        const fl::nids::ImportKey key{
            NameById(blob, info, info.neededModules, e.moduleIndex + 1),
            NameById(blob, info, info.importLibs, e.libIndex), nid};
        auto fn = reg.Resolve(key);
        if (fn == nullptr) {
            wl.Record(key, 0);
            unresolved->push_back(key);
            continue;  // slot stays zero = loud crash if called (ADR-006)
        }
        const uint64_t addr = reinterpret_cast<uint64_t>(fn);
        if (!as.WriteBytes(moduleBase + rec.relOffset, {reinterpret_cast<const uint8_t*>(&addr), 8})) {
            *err = "import slot write failed";
            return false;
        }
    }
    return true;
}

bool BringUpSelf(std::span<const uint8_t> selfBytes, fl::mem::AddressSpace& as,
                 const fl::nids::Registry& reg, fl::nids::Worklist& wl,
                 SelfBringUpResult* out) {
    *out = SelfBringUpResult{};
    fl::elf::SelfImage self;
    if (!fl::elf::ParseSelf(selfBytes, &self, &out->error)) return false;
    fl::elf::Image img;
    if (!fl::elf::ParseElf64(selfBytes.subspan(self.elfOffset), &img, &out->error)) return false;

    // 1. LOAD segments at exact guest vaddrs, data via the segment chain.
    for (const auto& phdr : img.phdrs) {
        if (phdr.type != kPtLoad) continue;
        const fl::elf::SelfSegment* entry = FindSegment(self, phdr.index);
        if (entry == nullptr) {
            out->error = "no SELF segment for LOAD PHDR " + std::to_string(phdr.index);
            return false;
        }
        if (entry->fileOffset + entry->fileSize > selfBytes.size() ||
            phdr.vaddr + phdr.memSize < phdr.vaddr) {
            out->error = "LOAD segment range out of bounds";
            return false;
        }
        uint64_t mapStart = phdr.vaddr < kMinMappable ? kMinMappable : phdr.vaddr;
        const uint64_t mapEnd = phdr.vaddr + phdr.memSize;
        if (mapEnd > mapStart) {
            const auto prot = (phdr.index == 0)
                                  ? fl::mem::Prot::ReadWriteExecute
                                  : fl::mem::Prot::ReadWrite;
            if (!as.Commit(mapStart, mapEnd - mapStart, prot)) {
                char buf[96];
                std::snprintf(buf, sizeof buf,
                              "cannot map LOAD segment [0x%llx, 0x%llx) at guest vaddr",
                              static_cast<unsigned long long>(mapStart),
                              static_cast<unsigned long long>(mapEnd));
                out->error = buf;
                return false;
            }
        }
        if (mapStart > phdr.vaddr) out->holes.push_back({phdr.vaddr, mapStart});
        // File bytes: the SELF entry holds the segment content 1:1.
        const uint64_t fileBytes = std::min<uint64_t>(entry->fileSize, phdr.fileSize);
        const uint64_t skip = std::min<uint64_t>(mapStart - phdr.vaddr, fileBytes);
        if (fileBytes > skip) {
            const auto data = selfBytes.subspan(entry->fileOffset + skip,
                                                static_cast<size_t>(fileBytes - skip));
            if (!as.WriteBytes(mapStart, data)) {
                out->error = "LOAD data write failed";
                return false;
            }
        }
    }

    // 2. SCE imports from the SCE_DYNLIBDATA blob (DYNAMIC nests inside it).
    const fl::elf::Phdr* pDyn = nullptr;
    const fl::elf::Phdr* pDl = nullptr;
    for (const auto& p : img.phdrs) {
        if (p.type == kPtDynamic) pDyn = &p;
        if (p.type == kPtSceDynlibdata) pDl = &p;
    }
    if (pDyn != nullptr && pDl != nullptr) {
        const fl::elf::SelfSegment* entry = FindSegment(self, pDl->index);
        const bool nested = pDyn->offset >= pDl->offset &&
                            pDyn->offset + pDyn->fileSize <= pDl->offset + pDl->fileSize;
        if (entry == nullptr || !nested || entry->fileOffset + entry->fileSize > selfBytes.size()) {
            out->error = "cannot map DYNAMIC through the segment table";
            return false;
        }
        const auto blob = selfBytes.subspan(entry->fileOffset,
                                            static_cast<size_t>(entry->fileSize));
        fl::elf::DynamicInfo info;
        const size_t dynAt = static_cast<size_t>(pDyn->offset - pDl->offset);
        if (!fl::elf::ParseDynamic(blob.subspan(dynAt, static_cast<size_t>(pDyn->fileSize)),
                                   &info, &out->error)) {
            return false;
        }
        uint64_t moduleBase = 0;
        for (const auto& phdr : img.phdrs) {
            if (phdr.type == kPtLoad) {
                moduleBase = phdr.vaddr;
                break;
            }
        }
        if (!PatchSceImports(info, blob, moduleBase, as, reg, wl, &out->unresolved,
                             &out->error)) {
            return false;
        }
    }

    out->entry = img.entry;
    out->ok = out->unresolved.empty();
    return true;
}

}  // namespace fl::loader
