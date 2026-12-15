// flinspect — dump/fixture inspection CLI.
//   flinspect <path>            container sniff + full report
//   flinspect <path> --imports  fixture records; on SELF, decode real
//                              SCE_DYNLIBDATA imports (docs/formats.md)
// Exit codes: 0 ok, 1 unparseable/missing file.
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "base/version.h"
#include "elf/container_id.h"
#include "elf/elf_image.h"
#include "elf/dynlib_import.h"
#include "elf/self_image.h"
#include "nids/nid_db.h"
#include "nids/nid_derive.h"
#include "nids/worklist.h"

namespace {

// Inspection is header-deep: packages run to tens of GB. Read at most this
// much; full extraction tools work on file ranges instead.
constexpr int64_t kMaxInspectBytes = 64 * 1024 * 1024;

#ifdef _WIN32
using SeekFn = int (*)(std::FILE*, __int64, int);
using TellFn = __int64 (*)(std::FILE*);
// const (not constexpr): the Win CRT declares these with dllimport/
// deprecation attributes, which clang-cl rejects as constant expressions.
const SeekFn kSeek = _fseeki64;
const TellFn kTell = _ftelli64;
#else
constexpr auto kSeek = fseeko;
constexpr auto kTell = ftello;
#endif

std::vector<uint8_t> ReadFile(const std::string& path, int64_t* totalSize, std::string* err) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (f == nullptr) {
        *err = "cannot open file";
        return {};
    }
    kSeek(f, 0, SEEK_END);
    int64_t size = kTell(f);
    kSeek(f, 0, SEEK_SET);
    *totalSize = size;
    const int64_t want = size > 0 && size < kMaxInspectBytes ? size : kMaxInspectBytes;
    std::vector<uint8_t> data(want > 0 ? static_cast<size_t>(want) : 0);
    if (!data.empty() && std::fread(data.data(), 1, data.size(), f) != data.size()) {
        *err = "read error";
        data.clear();
    }
    std::fclose(f);
    return data;
}

void Identify(const std::vector<uint8_t>& d) {
    auto info = fl::elf::IdentifyContainer(d);
    std::printf("container: %s", info.name);
    if (info.guidance.empty()) {
        std::printf("\n");
    } else {
        std::printf("\nnext:   %s\n", info.guidance.c_str());
    }
    if (info.kind == fl::elf::ContainerKind::kUnknown) {
        std::printf("first bytes:");
        for (size_t i = 0; i < d.size() && i < 16; ++i) std::printf(" %02x", d[i]);
        std::printf("\n");
    }
}

void PrintImports(const fl::elf::Image& img) {
    auto bytes = img.SectionBytes(".flimports");
    if (bytes.empty()) {
        std::printf("imports:  none found (real Orbis import decoding lands Phase 2)\n");
        return;
    }
    constexpr size_t kRecSize = 40;  // {u64 nid; char module[16]; char library[16]}
    const size_t count = bytes.size() / kRecSize;
    std::printf("imports:  %zu (fixture contract records)\n", count);
    for (size_t i = 0; i < count; ++i) {
        const uint8_t* rec = bytes.data() + i * kRecSize;
        uint64_t nid = 0;
        for (int b = 7; b >= 0; --b) nid = (nid << 8) | rec[b];
        auto fixed = [](const uint8_t* p) {
            size_t n = 0;
            while (n < 16 && p[n] != 0) ++n;
            return std::string(reinterpret_cast<const char*>(p), n);
        };
        std::printf("  [%zu] %-16s %-16s nid=0x%016llx\n", i, fixed(rec + 8).c_str(),
                    fixed(rec + 24).c_str(), static_cast<unsigned long long>(nid));
    }
}

void ReportSelf(const fl::elf::SelfImage& self) {
    std::printf("SELF:     version=%u mode=%u endian=%u attributes=0x%02x\n", self.version,
                self.mode, self.endian, self.attributes);
    std::printf("          fileSize=0x%08x headerSize=0x%x metaSize=0x%x segments=%u\n",
                self.fileSize, self.headerSize, self.metaSize, self.segmentCount);
    std::printf("          embedded ELF at 0x%llx (PHDR p_offsets are the original\n"
                "          logical layout; physical data = segment table offsets)\n",
                static_cast<unsigned long long>(self.elfOffset));
    std::printf("seg table:\n");
    for (size_t i = 0; i < self.segments.size(); ++i) {
        const auto& s = self.segments[i];
        std::printf(
            "  [%zu] flags=0x%09llx id=%-4u file=0x%llx..+0x%llx mem=0x%llx %c%c%c%c%c\n",
            i, static_cast<unsigned long long>(s.flags), s.id(),
            static_cast<unsigned long long>(s.fileOffset),
            static_cast<unsigned long long>(s.fileSize),
            static_cast<unsigned long long>(s.memorySize), s.ordered() ? 'o' : '-',
            s.encrypted() ? 'e' : '-', s.signedSeg() ? 's' : '-', s.compressed() ? 'c' : '-',
            s.blocked() ? 'b' : '-');
    }
}

// SELF imports: the DYNAMIC segment nests inside the PT_SCE_DYNLIBDATA
// blob, which the segment table stores 1:1 at its own file offset
// (docs/formats.md). Map logical -> physical through the entry whose id
// equals the owning PHDR index.
void ReportSelfImports(const fl::elf::Image& img, const std::vector<uint8_t>& data,
                       const fl::elf::SelfImage& self, const std::string& worklistPath,
                       uint64_t slotFilter, const std::string& findNid11) {
    const fl::elf::Phdr* pDyn = nullptr;
    const fl::elf::Phdr* pDl = nullptr;
    for (const auto& p : img.phdrs) {
        if (p.type == 2) pDyn = &p;
        if (p.type == 0x61000000) pDl = &p;
    }
    const fl::elf::SelfSegment* entry = nullptr;
    if (pDl) {
        for (size_t i = 0; i < self.segments.size(); ++i) {
            if (self.segments[i].id() == pDl->index) entry = &self.segments[i];
        }
    }
    const bool nested =
        pDyn && pDl && pDyn->offset >= pDl->offset &&
        pDyn->offset + pDyn->fileSize <= pDl->offset + pDl->fileSize;
    if (!entry || !nested || entry->fileOffset + entry->fileSize > data.size()) {
        std::printf("imports:  cannot map DYNAMIC through the segment table\n");
        return;
    }
    const uint8_t* blob = data.data() + entry->fileOffset;
    const size_t blobSize = static_cast<size_t>(entry->fileSize);
    const size_t dynAt = static_cast<size_t>(pDyn->offset - pDl->offset);
    fl::elf::DynamicInfo info;
    std::string err;
    if (!fl::elf::ParseDynamic({blob + dynAt, static_cast<size_t>(pDyn->fileSize)}, &info,
                               &err)) {
        std::printf("imports:  DYNAMIC parse failed: %s\n", err.c_str());
        return;
    }
    const auto nameAt = [&](uint64_t strOff) -> std::string {
        if (info.strtab + strOff >= blobSize) return "?";
        const uint8_t* p = blob + info.strtab + strOff;
        size_t len = 0;
        while (info.strtab + strOff + len < blobSize && p[len]) ++len;
        return std::string(reinterpret_cast<const char*>(p), len);
    };
    std::printf(
        "DYNAMIC:  %zu tags (strtab=0x%llx strsz=0x%llx symtab=0x%llx symtabsz=0x%llx)\n",
        info.tagCount, static_cast<unsigned long long>(info.strtab),
        static_cast<unsigned long long>(info.strsz), static_cast<unsigned long long>(info.symtab),
        static_cast<unsigned long long>(info.symtabsz));
    std::printf("modules:  %zu needed, %zu import libs\n", info.neededModules.size(),
                info.importLibs.size());
    for (size_t i = 0; i < info.neededModules.size(); ++i) {
        std::printf("  need [%u] %s\n", info.neededModules[i].id,
                    nameAt(info.neededModules[i].nameOff).c_str());
    }
    for (size_t i = 0; i < info.importLibs.size() && i < 10; ++i) {
        std::printf("  lib  [%u] %s\n", info.importLibs[i].id,
                    nameAt(info.importLibs[i].nameOff).c_str());
    }
    std::vector<fl::elf::ImportRecord> recs;
    if (!fl::elf::CollectImports(info, {blob, blobSize}, &recs, &err)) {
        std::printf("imports:  collection failed: %s\n", err.c_str());
        return;
    }
    std::printf("imports:  %zu records\n", recs.size());
    size_t named = 0, uniqueNamed = 0;
    std::vector<std::string> seen;
    for (const auto& r : recs) {
        fl::nids::NidEntryName e;
        const bool ok = fl::nids::ParseNidEntryName(r.name, &e);
        const char* name = ok ? fl::nids::NidDb::FindName(e.nid) : nullptr;
        if (name) ++named;
        if (ok && std::find(seen.begin(), seen.end(), e.nid) == seen.end()) {
            seen.push_back(e.nid);
            if (name) ++uniqueNamed;
        }
        (void)name;
    }
    std::printf("named:    %zu records, %zu unique NIDs named (nid_db)\n", named, uniqueNamed);
    const auto nameById = [&](const std::vector<fl::elf::DynamicInfo::NamedEntry>& vec,
                              int id) -> std::string {
        for (const auto& e : vec) {
            if (e.id == id) return nameAt(e.nameOff);
        }
        return "?";
    };
    if (!findNid11.empty()) {
        size_t hits = 0;
        for (const auto& r : recs) {
            fl::nids::NidEntryName e;
            if (!fl::nids::ParseNidEntryName(r.name, &e) || e.nid != findNid11) continue;
            ++hits;
            std::printf("nid %s: slot 0x%04llx  %s  lib=%s mod=%s bind=%u\n", e.nid.c_str(),
                        static_cast<unsigned long long>(r.relOffset), r.name.c_str(),
                        nameById(info.importLibs, e.libIndex).c_str(),
                        nameById(info.neededModules, e.moduleIndex).c_str(),
                        static_cast<unsigned>(r.bind));
        }
        if (hits == 0) std::printf("nid %s: no import record\n", findNid11.c_str());
        return;
    }
    if (slotFilter != 0) {
        const fl::elf::ImportRecord* r = fl::elf::FindImportBySlot(recs, slotFilter);
        if (r == nullptr) {
            std::printf("slot 0x%04llx: no import record\n",
                        static_cast<unsigned long long>(slotFilter));
            return;
        }
        fl::nids::NidEntryName e;
        const bool ok = fl::nids::ParseNidEntryName(r->name, &e);
        const char* name = ok ? fl::nids::NidDb::FindName(e.nid) : nullptr;
        std::printf("slot 0x%04llx: %s  nid=%s  name=%s  %s  lib=%s mod=%s bind=%u\n",
                    static_cast<unsigned long long>(r->relOffset), r->name.c_str(),
                    ok ? e.nid.c_str() : "?", name ? name : "(unnamed)",
                    r->symType == 2 ? "fun" : r->symType == 1 ? "obj" : "?",
                    ok ? nameById(info.importLibs, e.libIndex).c_str() : "?",
                    ok ? nameById(info.neededModules, e.moduleIndex).c_str() : "?",
                    static_cast<unsigned>(r->bind));
        return;
    }
    for (size_t i = 0; i < recs.size() && i < 1200; ++i) {
        const auto& r = recs[i];
        fl::nids::NidEntryName e;
        const bool ok = fl::nids::ParseNidEntryName(r.name, &e);
        const char* name = ok ? fl::nids::NidDb::FindName(e.nid) : nullptr;
        const auto libName = ok ? nameById(info.importLibs, e.libIndex) : std::string("?");
        const auto modName = ok ? nameById(info.neededModules, e.moduleIndex) : std::string("?");
        std::printf("  [%zu] slot=0x%04llx %-32s %s (%s) lib=%s mod=%s\n", i,
                    static_cast<unsigned long long>(r.relOffset),
                    name ? name : r.name.c_str(),
                    r.symType == 2 ? "fun" : r.symType == 1 ? "obj" : "?",
                    ok ? e.nid.c_str() : "?", libName.c_str(), modName.c_str());
    }
    if (!worklistPath.empty()) {
        std::map<std::tuple<std::string, std::string, uint64_t>, fl::nids::StaticImport> uniq;
        for (const auto& r : recs) {
            fl::nids::NidEntryName e;
            if (!fl::nids::ParseNidEntryName(r.name, &e)) continue;
            uint64_t v = 0;
            if (!fl::nids::NidValueFrom11(e.nid, &v)) continue;
            const char* name = fl::nids::NidDb::FindName(e.nid);
            fl::nids::StaticImport si;
            si.module = nameById(info.neededModules, e.moduleIndex);
            si.library = nameById(info.importLibs, e.libIndex);
            si.name = name ? name : "";
            si.nid = v;
            uniq.emplace(std::make_tuple(si.module, si.library, v), std::move(si));
        }
        std::vector<fl::nids::StaticImport> entries;
        entries.reserve(uniq.size());
        for (auto& [k, si] : uniq) entries.push_back(std::move(si));
        if (!fl::nids::WriteStaticWorklistJson(worklistPath, entries)) {
            std::fprintf(stderr, "error: cannot write worklist %s\n", worklistPath.c_str());
        } else {
            std::printf("worklist: %zu unique entries -> %s\n", entries.size(),
                        worklistPath.c_str());
        }
    }
}

void Report(const fl::elf::Image& img, bool showImports) {
    std::printf("format:   ELF64 type=%u machine=0x%04x\n", img.type, img.machine);
    std::printf("entry=0x%llx\n", static_cast<unsigned long long>(img.entry));
    std::printf("segments: %zu\n", img.segments.size());
    for (size_t i = 0; i < img.segments.size(); ++i) {
        const auto& s = img.segments[i];
        std::printf("  [%zu] vaddr=0x%08llx file=0x%llx..+0x%llx mem=0x%llx flags=%c%c%c\n", i,
                    static_cast<unsigned long long>(s.vaddr),
                    static_cast<unsigned long long>(s.fileOff),
                    static_cast<unsigned long long>(s.fileSize),
                    static_cast<unsigned long long>(s.memSize),
                    (s.flags & 4) ? 'r' : '-', (s.flags & 2) ? 'w' : '-',
                    (s.flags & 1) ? 'x' : '-');
    }
    std::printf("sections: %zu\n", img.sections.size());
    for (const auto& s : img.sections) {
        std::printf("  %-16s addr=0x%08llx off=0x%llx size=0x%llx\n", s.name.c_str(),
                    static_cast<unsigned long long>(s.addr),
                    static_cast<unsigned long long>(s.offset),
                    static_cast<unsigned long long>(s.size));
    }
    if (showImports) PrintImports(img);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("flinspect %s — First Light Host inspection tool\n", fl::version());
        std::printf("usage: flinspect <path> [--imports] [--slot <hex>] [--find <nid11>] "
                    "[--worklist <out.json>]\n");
        return 1;
    }
    std::string path;
    bool showImports = false;
    std::string worklistPath;
    uint64_t slotFilter = 0;
    std::string findNid11;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--imports") {
            showImports = true;
        } else if (a == "--slot" && i + 1 < argc) {
            // Usage says <hex>: parse bare hex too (base 0 silently yields 0
            // for strings like "e97468", which fell through to the listing).
            slotFilter = std::strtoull(argv[++i], nullptr, 16);
            showImports = true;
        } else if (a == "--find" && i + 1 < argc) {
            findNid11 = argv[++i];
            showImports = true;
        } else if (a == "--worklist" && i + 1 < argc) {
            worklistPath = argv[++i];
        } else {
            path = a;
        }
    }
    if (path.empty()) {
        std::fprintf(stderr, "error: no input file\n");
        return 1;
    }

    std::string err;
    int64_t totalSize = 0;
    std::vector<uint8_t> data = ReadFile(path, &totalSize, &err);
    if (data.empty()) {
        std::fprintf(stderr, "error: %s: %s\n", path.c_str(), err.c_str());
        return 1;
    }

    std::printf("file:     %s (%lld bytes)\n", path.c_str(),
                static_cast<long long>(totalSize));
    if (totalSize > kMaxInspectBytes) {
        std::printf("note:     inspection window is the first %lld MB only\n",
                    static_cast<long long>(kMaxInspectBytes / (1024 * 1024)));
    }
    Identify(data);

    const auto kind = fl::elf::IdentifyContainer(data).kind;
    if (kind == fl::elf::ContainerKind::kSelf) {
        fl::elf::SelfImage self;
        std::string perr;
        if (!fl::elf::ParseSelf(data, &self, &perr)) {
            std::fprintf(stderr, "error: SELF parse failed: %s\n", perr.c_str());
            return 1;
        }
        ReportSelf(self);
        fl::elf::Image img;
        const std::vector<uint8_t> slice(data.begin() + self.elfOffset, data.end());
        if (!fl::elf::ParseElf64(slice, &img, &perr)) {
            std::fprintf(stderr, "error: embedded ELF parse failed: %s\n", perr.c_str());
            return 1;
        }
        Report(img, false);
        if (showImports || !worklistPath.empty())
            ReportSelfImports(img, data, self, worklistPath, slotFilter, findNid11);
        return 0;
    }

    if (kind == fl::elf::ContainerKind::kElf64) {
        fl::elf::Image img;
        std::string perr;
        if (!fl::elf::ParseElf64(data, &img, &perr)) {
            std::fprintf(stderr, "error: ELF parse failed: %s\n", perr.c_str());
            return 1;
        }
        Report(img, showImports);
    }
    return 0;
}
