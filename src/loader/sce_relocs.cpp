#include "loader/sce_relocs.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace fl::loader {
namespace {

constexpr uint32_t kRR_X86_64_64 = 1;       // symbol absolute (import slots)
constexpr uint32_t kRR_X86_64_GLOB_DAT = 6;
constexpr uint32_t kRR_X86_64_JUMP_SLOT = 7;
constexpr uint32_t kRR_X86_64_RELATIVE = 8;
constexpr uint32_t kRR_X86_64_DTPMOD64 = 16;

}  // namespace

bool ApplySceRelocs(const fl::elf::DynamicInfo& info,
                    std::span<const uint8_t> dynlibData, fl::mem::AddressSpace& as,
                    uint64_t loadBias, std::string* err) {
    if (info.rela == 0 || info.relasz == 0) return true;  // nothing to apply
    if (info.relaent != 24 || info.rela + info.relasz > dynlibData.size()) {
        if (err != nullptr) *err = "SCE RELA table out of bounds";
        return false;
    }
    const size_t count = static_cast<size_t>(info.relasz / info.relaent);
    for (size_t i = 0; i < count; ++i) {
        const uint8_t* e = dynlibData.data() + info.rela + i * 24;
        uint64_t off = 0, infoBits = 0;
        int64_t addend = 0;
        std::memcpy(&off, e, 8);
        std::memcpy(&infoBits, e + 8, 8);
        std::memcpy(&addend, e + 16, 8);
        const uint32_t type = static_cast<uint32_t>(infoBits & 0xFFFFFFFFu);
        uint64_t value = 0;
        switch (type) {
            case kRR_X86_64_RELATIVE:
                value = loadBias + static_cast<uint64_t>(addend);
                break;
            case kRR_X86_64_DTPMOD64:
                value = 1;  // single-module process (shadPS4: tls.modid)
                break;
            case kRR_X86_64_64:
            case kRR_X86_64_GLOB_DAT:
            case kRR_X86_64_JUMP_SLOT:
                continue;  // import slots: PatchSceImports applies these
            default:
                if (err != nullptr) {
                    char buf[96];
                    std::snprintf(buf, sizeof buf,
                                  "unhandled SCE reloc type %u at index %zu (off=0x%llx)",
                                  type, i, static_cast<unsigned long long>(off));
                    *err = buf;
                }
                return false;
        }
        if (loadBias + off < loadBias) {  // overflow
            if (err != nullptr) *err = "SCE reloc target overflow";
            return false;
        }
        if (!as.WriteBytes(loadBias + off,
                           {reinterpret_cast<const uint8_t*>(&value), 8})) {
            if (err != nullptr) {
                char buf[96];
                std::snprintf(buf, sizeof buf,
                              "SCE reloc write failed: index=%zu target=0x%llx",
                              i, static_cast<unsigned long long>(loadBias + off));
                *err = buf;
            }
            return false;
        }
    }
    return true;
}

}  // namespace fl::loader
