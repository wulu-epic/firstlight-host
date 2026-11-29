// flinspect — dump/fixture inspection CLI.
//   flinspect <path>            container sniff + full report
//   flinspect <path> --imports  also dump .flimports records (fixture contract)
// Exit codes: 0 ok, 1 unparseable/missing file.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "base/version.h"
#include "elf/container_id.h"
#include "elf/elf_image.h"
#include "elf/self_image.h"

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
        std::printf("usage: flinspect <path> [--imports]\n");
        return 1;
    }
    const std::string path = argv[1];
    const bool showImports = argc > 2 && std::strcmp(argv[2], "--imports") == 0;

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
        Report(img, showImports);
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
