#include "loader/process_image.h"

#include <cstring>

#include "elf/elf_image.h"

namespace fl::loader {
namespace {

constexpr size_t kImportRecSize = 40;  // {u64 nid; char module[16]; char library[16]}
constexpr uint32_t kPfX = 1;           // ELF p_flags: executable

uint64_t ReadU64(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 7; i >= 0; --i) v = (v << 8) | p[i];
    return v;
}

std::string FixedString(const uint8_t* p, size_t maxLen) {
    size_t n = 0;
    while (n < maxLen && p[n] != 0) ++n;
    return std::string(reinterpret_cast<const char*>(p), n);
}

bool Fail(BringUpResult* r, std::string msg) {
    r->ok = false;
    r->error = std::move(msg);
    return false;
}

}  // namespace

BringUpResult BringUp(std::span<const uint8_t> elfBytes, fl::mem::AddressSpace& as,
                      const fl::nids::Registry& reg, fl::nids::Worklist& wl) {
    BringUpResult r;
    fl::elf::Image img;
    std::string err;
    if (!fl::elf::ParseElf64(elfBytes, &img, &err)) {
        Fail(&r, "ELF parse failed: " + err);
        return r;
    }

    // Map segments: fresh host pages are zeroed, so memSize > fileSize
    // zero-fill tails are implicit.
    for (const auto& seg : img.segments) {
        if (seg.memSize == 0) continue;
        const auto prot = (seg.flags & kPfX) != 0 ? fl::mem::Prot::ReadWriteExecute
                                                  : fl::mem::Prot::ReadWrite;
        if (!as.Commit(seg.vaddr, seg.memSize, prot)) {
            Fail(&r, "segment commit failed (overlap?) at vaddr " + std::to_string(seg.vaddr));
            return r;
        }
        if (seg.fileSize > 0) {
            auto bytes = img.FileSlice(seg.fileOff, seg.fileSize);
            if (!as.WriteBytes(seg.vaddr, bytes)) {
                Fail(&r, "segment file copy failed at vaddr " + std::to_string(seg.vaddr));
                return r;
            }
        }
    }

    // Resolve imports and patch GOT slots (fixture contract, docs/formats.md).
    auto imports = img.SectionBytes(".flimports");
    auto got = img.SectionBytes(".flgot");
    const fl::elf::Section* gotSec = img.FindSection(".flgot");
    if (!imports.empty()) {
        if (imports.size() % kImportRecSize != 0) {
            Fail(&r, ".flimports size not a multiple of record size");
            return r;
        }
        const size_t count = imports.size() / kImportRecSize;
        if (gotSec == nullptr || got.size() < count * sizeof(uint64_t)) {
            Fail(&r, ".flgot missing or too small for import count");
            return r;
        }
        for (size_t i = 0; i < count; ++i) {
            const uint8_t* rec = imports.data() + i * kImportRecSize;
            fl::nids::ImportKey key{FixedString(rec + 8, 16), FixedString(rec + 24, 16),
                                    ReadU64(rec)};
            fl::nids::StubFn fn = reg.Resolve(key);
            if (fn == nullptr) {
                wl.Record(key, 0);
                r.unresolved.push_back(key);
                continue;
            }
            const uint8_t* fnBytes = reinterpret_cast<const uint8_t*>(&fn);
            if (!as.WriteBytes(gotSec->addr + i * sizeof(uint64_t),
                               {fnBytes, sizeof(fn)})) {
                Fail(&r, "GOT patch failed at slot " + std::to_string(i));
                return r;
            }
        }
        if (!r.unresolved.empty()) {
            Fail(&r, "unresolved imports: " + std::to_string(r.unresolved.size()) +
                         " (see worklist; implement as HLE stubs)");
            r.entry = img.entry;  // still report where it would have started
            return r;
        }
    }

    r.entry = img.entry;
    r.ok = true;
    return r;
}

}  // namespace fl::loader
