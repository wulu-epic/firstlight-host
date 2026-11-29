// flpkg — PS4 PKG inspection/extraction (layout verified against CUSA00575,
// docs/formats.md). Range-based: handles 10 GB packages without slurping.
//   flpkg list <pkg>              print header + file entries
//   flpkg sfo <pkg>               print param.sfo key/values
//   flpkg extract <pkg> <outdir>  extract unencrypted entries (PFS/encrypted
//                                 content lands with the Phase 2 decryptor)
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "base/version.h"
#include "cmd_pfs.h"
#include "pkg/param_sfo.h"
#include "pkg/pkg_file.h"

namespace {

int CmdList(const fl::pkg::BlobSource& src) {
    fl::pkg::Header h;
    std::vector<fl::pkg::Entry> entries;
    std::string err;
    if (!fl::pkg::ParsePkg(src, &h, &entries, &err)) {
        std::fprintf(stderr, "error: %s\n", err.c_str());
        return 1;
    }
    std::printf("content_id: %s\n", h.contentId.c_str());
    std::printf("type:       0x%08x (%s)\n", h.type,
                (h.type & 0x80000000u) ? "retail" : "fake pkg");
    std::printf("entries:    %u  table@0x%x  body@0x%llx+0x%llx\n", h.entryCount,
                h.tableOffset, static_cast<unsigned long long>(h.bodyOffset),
                static_cast<unsigned long long>(h.bodySize));
    std::printf("%-6s %-28s %-10s %-10s %-6s %s\n", "id", "name", "offset", "size", "key", "enc");
    for (const auto& e : entries) {
        std::printf("0x%04x %-28s 0x%08x 0x%08x %-6d %s\n", e.id,
                    e.name.empty() ? "(unnamed)" : e.name.c_str(), e.offset, e.size,
                    e.keyIndex(), e.encrypted() ? "yes" : "no");
    }
    return 0;
}

int CmdSfo(const fl::pkg::BlobSource& src) {
    fl::pkg::Header h;
    std::vector<fl::pkg::Entry> entries;
    std::string err;
    if (!fl::pkg::ParsePkg(src, &h, &entries, &err)) {
        std::fprintf(stderr, "error: %s\n", err.c_str());
        return 1;
    }
    for (const auto& e : entries) {
        if (e.id != fl::pkg::kEntryIdParamSfo) continue;
        std::vector<uint8_t> blob;
        if (!fl::pkg::ReadEntry(src, e, &blob, &err)) {
            std::fprintf(stderr, "error: %s\n", err.c_str());
            return 1;
        }
        fl::pkg::Sfo sfo;
        if (!fl::pkg::ParseSfo(blob, &sfo, &err)) {
            std::fprintf(stderr, "error: %s\n", err.c_str());
            return 1;
        }
        for (const auto& kv : sfo.entries) {
            std::printf("%-14s = %s\n", kv.key.c_str(),
                        kv.fmt == 0x0404 ? std::to_string(kv.AsU32()).c_str()
                                         : kv.AsString().c_str());
        }
        return 0;
    }
    std::fprintf(stderr, "error: no param.sfo entry (id 0x1000) in package\n");
    return 1;
}

int CmdExtract(const fl::pkg::BlobSource& src, const std::string& outdir) {
    fl::pkg::Header h;
    std::vector<fl::pkg::Entry> entries;
    std::string err;
    if (!fl::pkg::ParsePkg(src, &h, &entries, &err)) {
        std::fprintf(stderr, "error: %s\n", err.c_str());
        return 1;
    }
    int done = 0, skipped = 0;
    for (const auto& e : entries) {
        if (e.id == fl::pkg::kEntryIdNameTable || e.id == fl::pkg::kEntryIdMetaTable) continue;
        const std::string name =
            e.name.empty() ? ("entry_0x" + std::to_string(e.id) + ".bin") : e.name;
        if (e.encrypted()) {
            std::printf("skip (encrypted, key %d): %s\n", e.keyIndex(), name.c_str());
            ++skipped;
            continue;
        }
        std::vector<uint8_t> blob;
        if (!fl::pkg::ReadEntry(src, e, &blob, &err)) {
            std::fprintf(stderr, "error: %s: %s\n", name.c_str(), err.c_str());
            return 1;
        }
        const std::string outPath = outdir + "/" + name;
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(outPath).parent_path(), ec);
        std::FILE* f = std::fopen(outPath.c_str(), "wb");
        if (f == nullptr) {
            std::fprintf(stderr, "error: cannot write %s (missing directory?)\n", outPath.c_str());
            return 1;
        }
        std::fwrite(blob.data(), 1, blob.size(), f);
        std::fclose(f);
        std::printf("wrote %-32s (%zu bytes)\n", name.c_str(), blob.size());
        ++done;
    }
    std::printf("extracted %d, skipped %d encrypted\n", done, skipped);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::printf("flpkg %s — PS4 PKG tool (First Light Host)\n", fl::version());
        std::printf("usage: flpkg list <pkg> | flpkg sfo <pkg> | flpkg extract <pkg> <outdir>\n");
        std::printf("       flpkg pfs probe <pkg> | flpkg pfs decrypt <pkg> <out>\n");
        return 1;
    }
    if (std::string(argv[1]) == "pfs") {
        return fl::tool::CmdPfs(argc - 1, argv + 1);
    }
    std::string err;
    auto src = fl::pkg::FileBlobSource::Open(argv[2], &err);
    if (src == nullptr) {
        std::fprintf(stderr, "error: %s: %s\n", argv[2], err.c_str());
        return 1;
    }
    const std::string cmd = argv[1];
    if (cmd == "list") return CmdList(*src);
    if (cmd == "sfo") return CmdSfo(*src);
    if (cmd == "extract" && argc >= 4) return CmdExtract(*src, argv[3]);
    std::fprintf(stderr, "error: unknown command\n");
    return 1;
}
